// ============================================================================
// bindings.cpp - The Simulator as a WebAssembly Module
// ============================================================================
// the live demo on the website runs this exact C++ in the browser. this file
// is the thin layer that JavaScript can call: plain functions, with results
// left in memory for JavaScript to read directly.
// ============================================================================

#include "evaluation.h"
#include "forward_model.h"
#include "reconstructor.h"
#include "scene.h"
#include "walk.h"

#include <emscripten/emscripten.h>

#include <limits>
#include <memory>
#include <vector>

namespace {

struct Session {
    NodeNetwork network;
    VoxelGrid grid;
    Reconstructor reconstructor;

    Session(const NodeNetwork& n, const VoxelGrid& g)
        : network(n), grid(g), reconstructor(ForwardModel(g, n), g) {}
};

std::unique_ptr<Session> session;
std::vector<double> image, measurements, targets, nodes;
double lambda_used = 0.0;

// a whole recorded walk, worked out in one go so the page can jump around in it
struct Walk {
    std::vector<double> times, truth, brightest, tracked, changes, images;
};
Walk walk;

} // namespace

extern "C" {

// build a 2m room. layout is an index into NodeNetwork::layout_names().
// returns the number of voxels.
EMSCRIPTEN_KEEPALIVE int rti_configure(int layout, double voxel_size) {
    const auto& name = NodeNetwork::layout_names().at(static_cast<size_t>(layout));
    session = std::make_unique<Session>(NodeNetwork::create_named(name, 2.0, 2.0, 2.0),
                                        VoxelGrid(2.0, 2.0, 2.0, voxel_size));
    nodes.clear();
    for (const auto& n : session->network.get_nodes()) {
        nodes.insert(nodes.end(), {n.x, n.y, n.z});
    }
    return static_cast<int>(session->grid.get_total());
}

// measure and reconstruct a room. people is count pairs of (x, y). method is
// an index into all_methods(). returns how many people were detected.
EMSCRIPTEN_KEEPALIVE int rti_solve(const double* people, int count, int method,
                                   double noise, double seed) {
    if (!session) return -1;
    Scene scene("live");
    for (int p = 0; p < count; ++p) scene.add_person("person", people[2 * p], people[2 * p + 1]);

    Random random(static_cast<std::uint64_t>(seed));
    const auto y = simulate_measurements(scene, session->network, noise, random);
    measurements.assign(y.data(), y.data() + y.size());

    const Method m = all_methods().at(static_cast<size_t>(method));
    const bool regularised = m == Method::tikhonov || m == Method::smooth;
    lambda_used = regularised ? session->reconstructor.choose_lambda(m, y) : 0.0;
    const auto x = session->reconstructor.reconstruct(
        m, y, regularised ? lambda_used : Reconstructor::AUTO);
    image.assign(x.data(), x.data() + x.size());

    DetectionOptions options;
    if (m == Method::back_projection) options.min_peak = 0.0;  // not in dB/m
    targets.clear();
    for (const auto& t : find_targets(session->reconstructor.to_grid(x), options)) {
        targets.insert(targets.end(), {t.position.x, t.position.y});
    }
    return static_cast<int>(targets.size() / 2);
}

EMSCRIPTEN_KEEPALIVE const double* rti_image() { return image.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_measurements() { return measurements.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_targets() { return targets.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_nodes() { return nodes.data(); }
EMSCRIPTEN_KEEPALIVE int rti_node_count() { return static_cast<int>(nodes.size() / 3); }
EMSCRIPTEN_KEEPALIVE int rti_link_count() {
    return session ? static_cast<int>(session->network.num_links()) : 0;
}
EMSCRIPTEN_KEEPALIVE double rti_lambda() { return lambda_used; }

// ---- the recorded walks. see src/walk.h ----

// takes the text of the four files that describe a walk and returns how many
// scans there are. everything below holds one entry per scan.
EMSCRIPTEN_KEEPALIVE int rti_walk_load(const char* sensors, const char* scans,
                                       const char* spots, const char* order) {
    const Recording recording = parse_recording(sensors, scans);
    const Route route = parse_route(spots, order);
    walk = {};
    walk.times = recording.times;
    for (double time : recording.times) {
        const double nowhere = std::numeric_limits<double>::quiet_NaN();
        const Position p = route.at(time).value_or(Position{nowhere, nowhere});
        walk.truth.insert(walk.truth.end(), {p.x, p.y});
    }
    for (const auto& step : follow(recording)) {
        walk.brightest.insert(walk.brightest.end(), {step.brightest.x, step.brightest.y});
        walk.tracked.insert(walk.tracked.end(), {step.tracked.x, step.tracked.y});
        walk.changes.insert(walk.changes.end(), step.changes.begin(), step.changes.end());
        walk.images.insert(walk.images.end(), step.image.begin(), step.image.end());
    }
    return recording.num_scans();
}

EMSCRIPTEN_KEEPALIVE const double* rti_walk_times() { return walk.times.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_walk_truth() { return walk.truth.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_walk_brightest() { return walk.brightest.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_walk_tracked() { return walk.tracked.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_walk_changes() { return walk.changes.data(); }
EMSCRIPTEN_KEEPALIVE const double* rti_walk_images() { return walk.images.data(); }
EMSCRIPTEN_KEEPALIVE int rti_walk_squares_x() { return walk_grid().get_nx(); }
EMSCRIPTEN_KEEPALIVE int rti_walk_squares_y() { return walk_grid().get_ny(); }
EMSCRIPTEN_KEEPALIVE double rti_walk_square_size() { return walk_grid().get_voxel_size(); }

} // extern "C"
