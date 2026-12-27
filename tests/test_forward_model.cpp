#include "forward_model.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <map>
#include <stdexcept>

using Catch::Matchers::WithinAbs;

namespace {

std::map<size_t, double> trace_map(const VoxelGrid& grid, double ax, double ay, double az,
                                   double bx, double by, double bz) {
    std::map<size_t, double> result;
    for (const auto& [voxel, length] : ForwardModel::trace(grid, ax, ay, az, bx, by, bz)) {
        result[voxel] += length;
    }
    return result;
}

double total(const std::map<size_t, double>& lengths) {
    double sum = 0.0;
    for (const auto& entry : lengths) sum += entry.second;
    return sum;
}

} // namespace

TEST_CASE("tracing matches the worked example in learning/02") {
    // a diagonal from (0.5, 0.5) to (2.5, 2.5) across 1m squares
    const VoxelGrid grid(3.0, 3.0, 1.0, 1.0);
    const auto lengths = trace_map(grid, 0.5, 0.5, 0.5, 2.5, 2.5, 0.5);
    REQUIRE(lengths.size() == 3);
    CHECK_THAT(lengths.at(grid.to_flat_index(0, 0, 0)), WithinAbs(std::sqrt(0.5), 1e-12));
    CHECK_THAT(lengths.at(grid.to_flat_index(1, 1, 0)), WithinAbs(std::sqrt(2.0), 1e-12));
    CHECK_THAT(lengths.at(grid.to_flat_index(2, 2, 0)), WithinAbs(std::sqrt(0.5), 1e-12));
}

TEST_CASE("tracing agrees with walking along the ray in tiny steps") {
    // ray marching is slow and approximate, but too simple to get wrong
    Random random(GENERATE(range(1, 21)));
    const VoxelGrid grid(2.0, 1.5, 1.0, 0.25);
    const double a[3] = {random.uniform(0, 2), random.uniform(0, 1.5), random.uniform(0, 1)};
    const double b[3] = {random.uniform(0, 2), random.uniform(0, 1.5), random.uniform(0, 1)};
    const double length = std::sqrt(std::pow(b[0] - a[0], 2) + std::pow(b[1] - a[1], 2)
                                    + std::pow(b[2] - a[2], 2));
    const int steps = 20000;
    std::map<size_t, double> marched;
    for (int s = 0; s < steps; ++s) {
        const double t = (s + 0.5) / steps;
        marched[grid.to_flat_index(static_cast<int>((a[0] + t * (b[0] - a[0])) / 0.25),
                                   static_cast<int>((a[1] + t * (b[1] - a[1])) / 0.25),
                                   static_cast<int>((a[2] + t * (b[2] - a[2])) / 0.25))] += length / steps;
    }
    const auto traced = trace_map(grid, a[0], a[1], a[2], b[0], b[1], b[2]);
    CHECK_THAT(total(traced), WithinAbs(length, 1e-9));
    for (const auto& [voxel, expected] : marched) {
        const auto it = traced.find(voxel);
        CHECK_THAT(it == traced.end() ? 0.0 : it->second, WithinAbs(expected, 2.5 * length / steps));
    }
}

TEST_CASE("a ray along a grid plane is shared by the voxels on both sides") {
    const VoxelGrid grid(2.0, 2.0, 2.0, 0.5);
    // x = 1 is the boundary between voxels 1 and 2
    const auto two = trace_map(grid, 1.0, 0.0, 0.75, 1.0, 2.0, 0.75);
    CHECK(two.size() == 8);
    for (const auto& entry : two) CHECK_THAT(entry.second, WithinAbs(0.25, 1e-12));
    // on two planes at once, four voxels share it
    const auto four = trace_map(grid, 1.0, 0.0, 1.0, 1.0, 2.0, 1.0);
    CHECK(four.size() == 16);
    CHECK_THAT(total(four), WithinAbs(2.0, 1e-12));
    // on the room's own wall there's nothing on the other side to share with
    const auto wall = trace_map(grid, 0.0, 0.0, 0.75, 0.0, 2.0, 0.75);
    CHECK(wall.size() == 4);
    CHECK_THAT(total(wall), WithinAbs(2.0, 1e-12));
}

TEST_CASE("rays are clipped to the grid") {
    const VoxelGrid grid(1.0, 1.0, 1.0, 0.25);
    CHECK_THAT(total(trace_map(grid, -1, 0.4, 0.4, 3, 0.4, 0.4)), WithinAbs(1.0, 1e-12));
    CHECK(trace_map(grid, -1, 2, 0.4, 3, 2, 0.4).empty());
    CHECK(trace_map(grid, 2, 2, 2, 3, 3, 3).empty());
    CHECK(trace_map(grid, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5).empty());
}

TEST_CASE("each row of W adds up to the length of its link") {
    for (const auto& name : NodeNetwork::layout_names()) {
        const auto network = NodeNetwork::create_named(name, 2.0, 2.0, 2.0);
        const ForwardModel model(VoxelGrid(2.0, 2.0, 2.0, 0.1), network);
        REQUIRE(model.num_links() == static_cast<int>(network.num_links()));
        for (int row = 0; row < model.num_links(); ++row) {
            const auto& link = network.get_links()[static_cast<size_t>(row)];
            const Node& a = network.get_node(link.node_a);
            const Node& b = network.get_node(link.node_b);
            const double length = std::sqrt(std::pow(a.x - b.x, 2) + std::pow(a.y - b.y, 2)
                                            + std::pow(a.z - b.z, 2));
            REQUIRE_THAT(model.weights().row(row).sum(), WithinAbs(length, 1e-9));
        }
    }
}

TEST_CASE("the voxel model approaches the exact physics as voxels shrink") {
    Scene scene;
    scene.add_person("person", 0.73, 1.18);
    const auto network = NodeNetwork::create_named("ring24", 2.0, 2.0, 2.0);
    Random random(1);
    const Eigen::VectorXd exact = simulate_measurements(scene, network, 0.0, random);

    double previous = 1e9;
    for (double voxel : {0.4, 0.2, 0.1, 0.05}) {
        VoxelGrid grid = scene.make_grid(voxel);
        scene.apply_to_grid(grid);
        const double error = (ForwardModel(grid, network).predict(grid) - exact).norm() / exact.norm();
        CHECK(error < 0.75 * previous);
        previous = error;
    }
    CHECK(previous < 0.2);
}

TEST_CASE("measurements are the change from the calibrated room") {
    const auto network = NodeNetwork::create_named("ring24", 2.0, 2.0, 2.0);
    Random random(1);

    Scene just_a_wall;
    just_a_wall.add_wall("wall", 0.0, 1.0, 2.0, 1.0, 0.15, 2.0, 12.0);
    CHECK(simulate_measurements(just_a_wall, network, 0.0, random).isZero(1e-12));

    // so a person is just as visible with the wall there as without it
    Scene just_a_person;
    just_a_person.add_person("person", 1.0, 1.5);
    CHECK(simulate_measurements(Scene::create_person_with_wall(), network, 0.0, random)
              .isApprox(simulate_measurements(just_a_person, network, 0.0, random), 1e-9));
}

TEST_CASE("noise has the right spread and isn't biased") {
    // an empty room, so every reading is pure noise. clipping negative readings
    // at zero used to push the average up to 0.4 of the noise level.
    const auto network = NodeNetwork::create_named("ring24", 2.0, 2.0, 2.0);
    Random random(3);
    double sum = 0.0, squares = 0.0;
    int count = 0;
    for (int repeat = 0; repeat < 200; ++repeat) {
        const auto y = simulate_measurements(Scene::create_empty(), network, 1.5, random);
        sum += y.sum();
        squares += y.squaredNorm();
        count += static_cast<int>(y.size());
    }
    CHECK_THAT(sum / count, WithinAbs(0.0, 0.03));
    CHECK_THAT(std::sqrt(squares / count), WithinAbs(1.5, 0.03));
}

TEST_CASE("the same seed gives the same noise on every platform") {
    // fixed values, so a compiler or library that disagrees fails here
    Random random(1);
    CHECK_THAT(random.uniform(), WithinAbs(0.13387664401253274, 1e-15));
    Random a(42), b(42), c(43);
    const double value = a.normal(1.0);
    CHECK(value == b.normal(1.0));
    CHECK(value != c.normal(1.0));
}

TEST_CASE("mismatched or impossible inputs are refused") {
    const VoxelGrid grid(1.0, 1.0, 1.0, 0.25);
    CHECK_THROWS_AS(ForwardModel(grid, NodeNetwork()), std::invalid_argument);
    const auto network = NodeNetwork::create_3d_cube(1.0, 1.0, 1.0);
    const ForwardModel model(grid, network);
    CHECK_THROWS_AS(model.predict(VoxelGrid(1.0, 1.0, 1.0, 0.5)), std::invalid_argument);
    Random random(1);
    CHECK_THROWS_AS(simulate_measurements(Scene(), network, -1.0, random), std::invalid_argument);
    CHECK_THROWS_AS(simulate_measurements(Scene(), network, std::nan(""), random), std::invalid_argument);
}
