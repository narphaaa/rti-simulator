// ============================================================================
// cli.cpp - Implementation of the Command Line Interface
// ============================================================================

#include "cli.h"

#include "evaluation.h"
#include "forward_model.h"
#include "reconstructor.h"
#include "scene.h"
#include "study.h"
#include "visualiser.h"
#include "walk.h"

#include <Eigen/Cholesky>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <ostream>
#include <sstream>
#include <stdexcept>

namespace {

const char* const USAGE = R"(rti-simulator: 3D radio tomographic imaging

usage: rti-simulator [command] [options]

commands:
  demo     run every built-in scene and show what was found (the default)
  run      simulate and reconstruct one scene
  walk     follow a real person around a real house, from recorded data
  study    measure accuracy over hundreds of random scenes
  bench    time the solver against the textbook formula
  help     show this message

options for demo and run:
  --scene NAME|FILE   a built-in scene or a .json file  [single_person_centre]
  --layout NAME       cube8, ring16 or ring24           [ring24]
  --method NAME       smooth, tikhonov, least-squares or back-projection  [smooth]
  --lambda VALUE      regularisation strength           [chosen from the data]
  --noise DB          measurement noise per link        [0.5]
  --voxel METRES      voxel size                        [0.1]
  --seed N            random seed                       [1]
  --out DIR           also write a 3D page and an image here (run only)

options for walk:
  --data DIR          the recordings                    [viewer/data/basement]
  --csv FILE          also write the results here

options for study:
  --trials N          scenes per configuration          [500]
  --csv FILE          write the results here instead of the terminal
  --map FILE          also write the error at each spot in the room

options for bench:
  --voxel METRES      time only this voxel size

built-in scenes: empty, single_person_centre, single_person_corner,
                 two_people, person_with_wall
)";

// a mistake in how the program was called, as opposed to something going wrong
struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// "--name value" pairs, checked against the ones a command understands
class Options {
public:
    Options(const std::vector<std::string>& arguments, const std::vector<std::string>& allowed) {
        for (size_t i = 0; i < arguments.size(); i += 2) {
            const std::string& name = arguments[i];
            bool known = false;
            for (const auto& a : allowed) known = known || a == name;
            if (!known) throw UsageError("unknown option '" + name + "'");
            if (i + 1 == arguments.size()) throw UsageError(name + " needs a value");
            values_[name] = arguments[i + 1];
        }
    }

    std::string text(const std::string& name, const std::string& fallback) const {
        const auto it = values_.find(name);
        return it == values_.end() ? fallback : it->second;
    }

    double number(const std::string& name, double fallback) const {
        const auto it = values_.find(name);
        if (it == values_.end()) return fallback;
        size_t used = 0;
        double value = 0.0;
        try {
            value = std::stod(it->second, &used);
        } catch (const std::exception&) {
            used = 0;
        }
        // stod stops at the first bad character, so "0.5x" needs catching here
        if (used == 0 || used != it->second.size() || !std::isfinite(value)) {
            throw UsageError(name + " needs a number, not '" + it->second + "'");
        }
        return value;
    }

    int whole_number(const std::string& name, int fallback, int minimum) const {
        const double value = number(name, fallback);
        if (value != std::floor(value) || value < minimum || value > 1e9) {
            throw UsageError(name + " needs a whole number of at least " + std::to_string(minimum));
        }
        return static_cast<int>(value);
    }

private:
    std::map<std::string, std::string> values_;
};

Scene find_scene(const std::string& name) {
    for (const auto& scene : Scene::all_presets()) {
        if (scene.get_name() == name) return scene;
    }
    if (name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0) {
        return Scene::load_json(name);
    }
    throw UsageError("unknown scene '" + name + "' (give a built-in name or a .json file)");
}

// one scene taken all the way through
struct Run {
    Scene scene;
    NodeNetwork network;
    VoxelGrid truth;
    VoxelGrid image;
    std::vector<Target> targets;
    int links_affected = 0;
    double lambda = 0.0;
};

struct RunSettings {
    std::string layout;
    Method method;
    double lambda, noise, voxel_size;
    int seed;
};

RunSettings read_settings(const Options& options) {
    RunSettings s;
    s.layout = options.text("--layout", "ring24");
    s.method = method_from_string(options.text("--method", "smooth"));
    s.lambda = options.number("--lambda", Reconstructor::AUTO);
    s.noise = options.number("--noise", 0.5);
    s.voxel_size = options.number("--voxel", 0.1);
    s.seed = options.whole_number("--seed", 1, 0);
    return s;
}

Run run_scene(const Scene& scene, const RunSettings& s) {
    const auto network = NodeNetwork::create_named(
        s.layout, scene.get_room_x(), scene.get_room_y(), scene.get_room_z());
    Run run{scene, network, scene.make_grid(s.voxel_size), scene.make_grid(s.voxel_size), {}, 0, 0.0};
    scene.apply_to_grid(run.truth, Scene::Include::moving_only);

    const Reconstructor reconstructor(ForwardModel(run.truth, network), run.truth);
    Random random(static_cast<std::uint64_t>(s.seed));
    const auto y = simulate_measurements(scene, network, s.noise, random);
    run.image = reconstructor.to_grid(reconstructor.reconstruct(s.method, y, s.lambda));

    if (s.method == Method::smooth || s.method == Method::tikhonov) {
        run.lambda = s.lambda == Reconstructor::AUTO
            ? reconstructor.choose_lambda(s.method, y) : s.lambda;
    }
    DetectionOptions detection;
    if (s.method == Method::back_projection) detection.min_peak = 0.0;  // not in dB/m
    run.targets = find_targets(run.image, detection);

    // count from noise-free measurements, so noise doesn't look like a person
    const auto clean = simulate_measurements(scene, network, 0.0, random);
    run.links_affected = static_cast<int>((clean.array() > 0.01).count());
    return run;
}

void print_run(std::ostream& out, const Run& run) {
    const auto people = true_positions(run.scene);
    const auto match = match_targets(people, run.targets, FOUND_WITHIN);
    out << std::fixed << std::setprecision(2);
    out << run.scene.get_name() << '\n';
    out << "  links crossing someone: " << run.links_affected << " of "
        << run.network.num_links() << '\n';
    if (run.lambda > 0.0) out << "  lambda: " << std::setprecision(4) << run.lambda << '\n';
    out << std::setprecision(2);
    for (const auto& p : people) out << "  really at   (" << p.x << ", " << p.y << ")\n";
    for (const auto& t : run.targets) {
        out << "  detected at (" << t.position.x << ", " << t.position.y << ")\n";
    }
    if (run.targets.empty()) out << "  detected nobody\n";
    out << "  found " << match.matched << " of " << people.size();
    if (match.matched > 0) out << ", " << std::setprecision(0) << match.mean_error * 100 << "cm off on average";
    if (match.spurious > 0) out << ", " << match.spurious << " false";
    out << "\n\n";
}

int demo(const Options& options, std::ostream& out) {
    const RunSettings s = read_settings(options);
    out << "2m room, " << s.layout << " layout, " << to_string(s.method) << " reconstruction, "
        << s.noise << "dB noise, " << s.voxel_size << "m voxels\n\n";
    for (const auto& scene : Scene::all_presets()) print_run(out, run_scene(scene, s));
    out << "try 'rti-simulator run --scene two_people --out results' for a 3D view,\n"
           "or 'rti-simulator help' for everything else.\n";
    return 0;
}

int run(const Options& options, std::ostream& out) {
    const Scene scene = find_scene(options.text("--scene", "single_person_centre"));
    const Run result = run_scene(scene, read_settings(options));
    print_run(out, result);

    const int layer = result.image.get_nz() / 2;
    out << "what's really there, from above:\n";
    Visualiser::print_slice_z(out, result.truth, layer);
    out << "what the radios saw:\n";
    Visualiser::print_slice_z(out, result.image, layer);

    const std::string folder = options.text("--out", "");
    if (!folder.empty()) {
        std::filesystem::create_directories(folder);
        const auto base = std::filesystem::path(folder) / scene.get_name();
        const std::string page = base.string() + ".html", image = base.string() + ".ppm";
        Visualiser::export_html(page, scene.get_name(),
            {{"ground truth", &result.truth, {}}, {"reconstruction", &result.image, result.targets}},
            result.network);
        Visualiser::export_ppm(image, {&result.truth, &result.image}, layer);
        out << "\nwrote " << page << "\nwrote " << image << '\n';
    }
    return 0;
}

template <typename Rows>
void write_csv_file(const std::string& path, const Rows& rows) {
    std::ofstream file(path);
    write_csv(file, rows);
    file.close();
    if (!file) throw std::runtime_error("could not write " + path);
}

int study(const Options& options, std::ostream& out) {
    const int trials = options.whole_number("--trials", 500, 1);
    const auto results = run_all_studies(trials);
    const std::string csv = options.text("--csv", "");
    if (csv.empty()) {
        write_csv(out, results);
    } else {
        write_csv_file(csv, results);
        out << "wrote " << csv << '\n';
    }
    const std::string map = options.text("--map", "");
    if (!map.empty()) {
        const int scans = std::min(trials, 25);  // there are 256 spots per layout
        auto points = run_error_map("cube8", scans);
        const auto more = run_error_map("ring24", scans);
        points.insert(points.end(), more.begin(), more.end());
        write_csv_file(map, points);
        out << "wrote " << map << '\n';
    }
    return 0;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    if (!file) throw std::runtime_error("could not read " + path.string());
    return text.str();
}

int walk(const Options& options, std::ostream& out) {
    const std::filesystem::path folder = options.text("--data", "viewer/data/basement");
    const std::string sensors = read_file(folder / "sensor_coords_basement_m.txt");
    const std::string spots = read_file(folder / "pivot_coords_basement_m.txt");

    out << "one person walking around a basement, seen by 10 real radios.\n"
           "the settings were chosen on walk 1, so walk 2 is the fair test.\n\n"
           "  walk   method              median error   90th percentile   within 1m\n";
    std::vector<WalkResult> results;
    for (int number : {1, 2}) {
        const std::string n = std::to_string(number);
        const auto recording = parse_recording(
            sensors, read_file(folder / ("basement_listenx_out_" + n + ".txt")));
        const auto route = parse_route(spots, read_file(folder / ("path_basement_" + n + "_f.txt")));
        for (const auto& r : study_walk(number, recording, route)) {
            out << std::fixed << std::setprecision(2) << std::setw(6) << r.walk << "   "
                << std::left << std::setw(18) << r.method << std::right
                << std::setw(13) << r.median_error << 'm' << std::setw(17) << r.p90_error << 'm'
                << std::setprecision(0) << std::setw(11) << r.within_1m << "%\n";
            results.push_back(r);
        }
    }
    const std::string csv = options.text("--csv", "");
    if (!csv.empty()) {
        write_csv_file(csv, results);
        out << "\nwrote " << csv << '\n';
    }
    return 0;
}

// ============================================================================
// bench - the same tikhonov answer computed both ways
// ============================================================================
int bench(const Options& options, std::ostream& out) {
    using Clock = std::chrono::steady_clock;
    const auto since = [](Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    const Scene scene = Scene::create_single_person_centre();
    const auto network = NodeNetwork::create_named("ring24", 2.0, 2.0, 2.0);
    Random random(1);
    const auto y = simulate_measurements(scene, network, 0.5, random);

    out << "ring24, " << network.num_links() << " links. times in milliseconds.\n\n"
        << "  voxels   setup   per image   textbook   largest difference\n";
    std::vector<double> sizes = {0.4, 0.25, 0.2, 0.125, 0.1, 0.0625};
    if (const double only = options.number("--voxel", 0.0)) sizes = {only};
    for (double voxel : sizes) {
        const VoxelGrid grid = scene.make_grid(voxel);
        auto start = Clock::now();
        const ForwardModel forward(grid, network);
        const Reconstructor reconstructor(forward, grid);
        const double setup = since(start);

        const int repeats = 20;
        start = Clock::now();
        Eigen::VectorXd image;
        for (int i = 0; i < repeats; ++i) image = reconstructor.tikhonov(y, 1.0);
        const double each = since(start) / repeats;

        out << std::fixed << std::setw(8) << grid.get_total() << std::setw(8)
            << std::setprecision(0) << setup << std::setw(12) << std::setprecision(3) << each;
        if (grid.get_total() <= 4096) {
            // (W^T W + lambda I) x = W^T y, solved the obvious way
            start = Clock::now();
            const Eigen::MatrixXd W(forward.weights());
            Eigen::MatrixXd normal = W.transpose() * W;
            normal.diagonal().array() += 1.0;
            const Eigen::VectorXd direct =
                normal.ldlt().solve(W.transpose() * y).cwiseMax(0.0);
            out << std::setw(11) << std::setprecision(0) << since(start) << std::setw(21)
                << std::scientific << std::setprecision(1) << (direct - image).cwiseAbs().maxCoeff();
        } else {
            out << "    skipped: needs a " << std::setprecision(1)
                << std::pow(static_cast<double>(grid.get_total()), 2) * 8 / 1e9 << "GB matrix";
        }
        out << '\n';
    }
    return 0;
}

} // namespace

int run_cli(const std::vector<std::string>& arguments, std::ostream& out, std::ostream& err) {
    // options with no command in front of them mean demo
    std::string command = "demo";
    std::vector<std::string> rest = arguments;
    if (!rest.empty() && (rest[0].rfind("--", 0) != 0 || rest[0] == "--help")) {
        command = rest[0];
        rest.erase(rest.begin());
    }

    try {
        const std::vector<std::string> scene_options = {
            "--layout", "--method", "--lambda", "--noise", "--voxel", "--seed"};
        if (command == "help" || command == "--help" || command == "-h") {
            out << USAGE;
            return 0;
        }
        if (command == "demo") return demo(Options(rest, scene_options), out);
        if (command == "run") {
            auto allowed = scene_options;
            allowed.insert(allowed.end(), {"--scene", "--out"});
            return run(Options(rest, allowed), out);
        }
        if (command == "study") return study(Options(rest, {"--trials", "--csv", "--map"}), out);
        if (command == "walk") return walk(Options(rest, {"--data", "--csv"}), out);
        if (command == "bench") return bench(Options(rest, {"--voxel"}), out);
        throw UsageError("unknown command '" + command + "'");
    } catch (const UsageError& e) {
        err << "error: " << e.what() << "\nrun 'rti-simulator help' to see what's available\n";
        return 2;
    } catch (const std::invalid_argument& e) {
        err << "error: " << e.what() << '\n';
        return 2;
    } catch (const std::exception& e) {
        err << "error: " << e.what() << '\n';
        return 1;
    }
}
