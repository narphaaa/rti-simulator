// ============================================================================
// study.cpp - Implementation of the Accuracy Studies
// ============================================================================

#include "study.h"

#include "evaluation.h"
#include "forward_model.h"
#include "scene.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <ostream>

namespace {

constexpr double ROOM = 2.0;      // metres, every study uses a 2m cube
constexpr double MARGIN = 0.25;   // nobody stands inside a wall
constexpr double MIN_GAP = 0.8;   // between two people's centres

// the people in trial n
std::vector<Position> place_people(int count, int trial) {
    Random random(1000 + static_cast<std::uint64_t>(trial));
    std::vector<Position> people;
    int failures = 0;
    while (static_cast<int>(people.size()) < count) {
        const double x = random.uniform(MARGIN, ROOM - MARGIN);
        const double y = random.uniform(MARGIN, ROOM - MARGIN);
        const bool clear = std::all_of(people.begin(), people.end(), [&](const Position& p) {
            return distance(p, {x, y}) >= MIN_GAP;
        });
        if (clear) {
            people.push_back({x, y});
        } else if (++failures % 100 == 0) {
            people.clear();  // boxed in, start again
        }
    }
    return people;
}

double percentile(std::vector<double> values, double fraction) {
    std::sort(values.begin(), values.end());
    return values[static_cast<size_t>(fraction * static_cast<double>(values.size() - 1))];
}

// everything that can be built once and used for many scenes
struct Setup {
    NodeNetwork network;
    Reconstructor reconstructor;

    Setup(const std::string& layout, double voxel_size)
        : Setup(NodeNetwork::create_named(layout, ROOM, ROOM, ROOM),
                VoxelGrid(ROOM, ROOM, ROOM, voxel_size)) {}

private:
    Setup(const NodeNetwork& net, const VoxelGrid& grid)
        : network(net), reconstructor(ForwardModel(grid, net), grid) {}
};

std::vector<Target> locate(const Setup& setup, const StudySettings& s,
                           const std::vector<Position>& people, Random& random) {
    Scene scene("trial", ROOM, ROOM, ROOM);
    for (const auto& p : people) scene.add_person("person", p.x, p.y);
    const auto y = simulate_measurements(scene, setup.network, s.noise, random);
    const auto image = setup.reconstructor.reconstruct(s.method, y, s.lambda);

    DetectionOptions options;
    if (s.always_answer) options.min_peak = 0.0;
    return find_targets(setup.reconstructor.to_grid(image), options);
}

// average distance from people to the targets that best explain them. if there
// are too few targets, somebody was missed and the trial scores as such.
double location_error(const std::vector<Position>& people, std::vector<Target> targets) {
    if (targets.size() < people.size()) return MISSED;
    targets.resize(people.size());
    return match_targets(people, targets, std::numeric_limits<double>::infinity()).mean_error;
}

} // namespace

StudyResult run_study(const std::string& name, const StudySettings& settings) {
    const Setup setup(settings.layout, settings.voxel_size);
    StudyResult result;
    result.study = name;
    result.method = to_string(settings.method);
    result.settings = settings;

    std::vector<double> errors;
    int found = 0, extra = 0;
    for (int trial = 0; trial < settings.trials; ++trial) {
        const auto people = place_people(settings.people, trial);
        Random noise(900000 + static_cast<std::uint64_t>(trial));
        const auto targets = locate(setup, settings, people, noise);
        const auto match = match_targets(people, targets, FOUND_WITHIN);
        if (match.missed == 0) ++found;
        extra += match.spurious;
        if (settings.people > 0) errors.push_back(location_error(people, targets));
    }
    if (!errors.empty()) {
        result.median_error = percentile(errors, 0.5);
        result.p90_error = percentile(errors, 0.9);
    }
    result.found = 100.0 * found / settings.trials;
    result.extra = static_cast<double>(extra) / settings.trials;
    return result;
}

StudyResult guess_the_middle(int trials) {
    StudyResult result;
    result.study = "layout";
    result.method = "guess-the-middle";
    result.settings.layout = "none";
    result.settings.trials = trials;
    std::vector<double> errors;
    int found = 0;
    for (int trial = 0; trial < trials; ++trial) {
        errors.push_back(distance(place_people(1, trial)[0], {ROOM / 2, ROOM / 2}));
        if (errors.back() <= FOUND_WITHIN) ++found;
    }
    result.median_error = percentile(errors, 0.5);
    result.p90_error = percentile(errors, 0.9);
    result.found = 100.0 * found / trials;
    return result;
}

std::vector<StudyResult> run_all_studies(int trials) {
    std::vector<StudyResult> results;
    const auto run = [&](const std::string& name, StudySettings s) {
        s.trials = trials;
        results.push_back(run_study(name, s));
    };

    // 1. where the nodes go, and which method
    results.push_back(guess_the_middle(trials));
    for (const auto& layout : NodeNetwork::layout_names()) {
        for (Method method : all_methods()) {
            StudySettings s;
            s.layout = layout;
            s.method = method;
            s.always_answer = true;
            run("layout", s);
        }
    }
    // 2. how much noise it can take
    for (double noise : {0.0, 0.25, 0.5, 1.0, 1.5, 2.0, 3.0}) {
        StudySettings s;
        s.noise = noise;
        run("noise", s);
    }
    // 3. an empty room, where the right answer is nobody
    for (double noise : {0.5, 1.0, 2.0}) {
        StudySettings s;
        s.noise = noise;
        s.people = 0;
        run("empty", s);
    }
    // 4. more than one person
    for (int people : {1, 2, 3}) {
        StudySettings s;
        s.people = people;
        run("people", s);
    }
    // 5. voxel size
    for (double voxel : {0.4, 0.2, 0.1, 0.0625}) {
        StudySettings s;
        s.voxel_size = voxel;
        run("resolution", s);
    }
    return results;
}

std::vector<MapPoint> run_error_map(const std::string& layout, int samples) {
    StudySettings s;
    s.layout = layout;
    s.always_answer = true;
    const Setup setup(layout, s.voxel_size);
    std::vector<MapPoint> points;
    const int steps = 16;
    for (int j = 0; j < steps; ++j) {
        for (int i = 0; i < steps; ++i) {
            const Position person{MARGIN + (ROOM - 2 * MARGIN) * i / (steps - 1),
                                  MARGIN + (ROOM - 2 * MARGIN) * j / (steps - 1)};
            Random noise(static_cast<std::uint64_t>(i + j * steps));
            std::vector<double> errors;
            for (int n = 0; n < samples; ++n) {
                errors.push_back(location_error({person}, locate(setup, s, {person}, noise)));
            }
            points.push_back({layout, person.x, person.y, percentile(errors, 0.5)});
        }
    }
    return points;
}

void write_csv(std::ostream& out, const std::vector<StudyResult>& results) {
    out << "study,layout,method,noise_db,voxel_m,people,trials,"
           "median_error_m,p90_error_m,found_pct,extra_targets\n";
    for (const auto& r : results) {
        const auto& s = r.settings;
        out << std::defaultfloat << std::setprecision(6)
            << r.study << ',' << s.layout << ',' << r.method << ',' << s.noise << ','
            << s.voxel_size << ',' << s.people << ',' << s.trials << ','
            << std::fixed << std::setprecision(3) << r.median_error << ',' << r.p90_error << ','
            << std::setprecision(1) << r.found << ',' << std::setprecision(2) << r.extra << '\n';
    }
}

void write_csv(std::ostream& out, const std::vector<MapPoint>& points) {
    out << "layout,x_m,y_m,median_error_m\n" << std::fixed << std::setprecision(3);
    for (const auto& p : points) {
        out << p.layout << ',' << p.x << ',' << p.y << ',' << p.error << '\n';
    }
}
