#include "evaluation.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <limits>
#include <stdexcept>

using Catch::Matchers::WithinAbs;

namespace {

VoxelGrid draw(const std::vector<Position>& people, double voxel = 0.1) {
    Scene scene;
    for (const auto& p : people) scene.add_person("person", p.x, p.y);
    VoxelGrid grid = scene.make_grid(voxel);
    scene.apply_to_grid(grid);
    return grid;
}

std::vector<Target> at(const std::vector<Position>& positions) {
    std::vector<Target> targets;
    for (const auto& p : positions) targets.push_back({p, 1.0});
    return targets;
}

} // namespace

TEST_CASE("the floor map adds up each column") {
    VoxelGrid grid(1.0, 1.0, 1.0, 0.5);
    grid.set(1, 0, 0, 3.0);
    grid.set(1, 0, 1, 5.0);
    const auto map = floor_map(grid);
    REQUIRE(map.size() == 4);
    CHECK_THAT(map[1], WithinAbs((3.0 + 5.0) * 0.5, 1e-12));
    CHECK(map[0] == 0.0);
}

TEST_CASE("people in a perfect image are located exactly") {
    const std::vector<Position> people = {{0.6, 0.65}, {1.4, 1.35}, {0.5, 1.55}};
    const auto targets = find_targets(draw(people));
    REQUIRE(targets.size() == 3);
    const auto match = match_targets(people, targets, 0.05);
    CHECK(match.matched == 3);
    CHECK(match.mean_error < 0.02);
}

TEST_CASE("a faint bridge doesn't merge two people") {
    VoxelGrid grid = draw({{0.4, 1.0}, {1.6, 1.0}});
    for (int i = 0; i < grid.get_nx(); ++i) {
        for (int k = 0; k < grid.get_nz(); ++k) {
            if (grid.get(i, 10, k) == 0.0) grid.set(i, 10, k, 0.55 * grid.max_value());
        }
    }
    const auto match = match_targets({{0.4, 1.0}, {1.6, 1.0}}, find_targets(grid), 0.25);
    CHECK(match.matched == 2);
}

TEST_CASE("empty and very faint images contain nobody") {
    VoxelGrid grid(2.0, 2.0, 2.0, 0.1);
    CHECK(find_targets(grid).empty());
    grid.set(5, 5, 5, 0.3);
    CHECK(find_targets(grid).empty());
    DetectionOptions sensitive;
    sensitive.min_peak = 0.0;
    CHECK(find_targets(grid, sensitive).size() == 1);
}

TEST_CASE("weak targets are dropped and the rest are sorted") {
    VoxelGrid grid(2.0, 2.0, 2.0, 0.1);
    grid.set(2, 2, 5, 3.0);
    grid.set(17, 17, 5, 4.0);
    grid.set(2, 17, 5, 1.0);  // a quarter of the strongest
    const auto targets = find_targets(grid);
    REQUIRE(targets.size() == 2);
    CHECK(targets[0].strength > targets[1].strength);
    CHECK_THAT(targets[0].position.x, WithinAbs(1.75, 1e-9));
}

TEST_CASE("true positions leave out the furniture") {
    const auto positions = true_positions(Scene::create_person_with_wall());
    REQUIRE(positions.size() == 1);
    CHECK_THAT(positions[0].y, WithinAbs(1.5, 1e-12));
}

TEST_CASE("matching finds the best overall pairing") {
    // the target at 0.1 is nearest to the person at 0.0, but it's the only one
    // the person at 0.3 can reach. going closest first would strand them.
    const std::vector<Position> people = {{0.0, 0.0}, {0.3, 0.0}};
    const auto match = match_targets(people, at({{0.1, 0.0}, {-0.2, 0.0}}), 0.25);
    CHECK(match.matched == 2);
    CHECK_THAT(match.mean_error, WithinAbs(0.2, 1e-12));
}

TEST_CASE("matching counts misses and false alarms") {
    const auto match = match_targets({{0, 0}, {1, 1}}, at({{0.1, 0}, {5, 5}, {6, 6}}), 0.25);
    CHECK(match.matched == 1);
    CHECK(match.missed == 1);
    CHECK(match.spurious == 2);
    CHECK_THAT(match.mean_error, WithinAbs(0.1, 1e-12));

    CHECK(match_targets({}, at({{0, 0}}), 0.25).spurious == 1);
    CHECK(match_targets({{0, 0}}, {}, 0.25).missed == 1);
    CHECK(match_targets({{0, 0}}, at({{9, 9}}), std::numeric_limits<double>::infinity()).matched == 1);
    CHECK_THROWS_AS(match_targets(std::vector<Position>(17), {}, 1.0), std::invalid_argument);
}

TEST_CASE("image correlation ignores scale") {
    const VoxelGrid a = draw({{0.5, 0.5}});
    VoxelGrid b = a;
    for (double& v : b.data()) v *= 7.0;
    CHECK_THAT(image_correlation(a, b), WithinAbs(1.0, 1e-12));
    CHECK(image_correlation(a, draw({{1.5, 1.5}})) < 0.0);
    CHECK(image_correlation(a, VoxelGrid(2.0, 2.0, 2.0, 0.1)) == 0.0);
    CHECK_THROWS_AS(image_correlation(a, VoxelGrid(1.0, 1.0, 1.0, 0.5)), std::invalid_argument);
}
