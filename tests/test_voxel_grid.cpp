#include "voxel_grid.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <stdexcept>

using Catch::Matchers::WithinAbs;

TEST_CASE("the grid has the right number of voxels") {
    const VoxelGrid grid(2.0, 3.0, 2.5, 0.1);
    CHECK(grid.get_nx() == 20);
    CHECK(grid.get_ny() == 30);
    CHECK(grid.get_nz() == 25);
    CHECK(grid.get_total() == 15000);
    CHECK(grid.max_value() == 0.0);
}

TEST_CASE("rooms that divide evenly don't gain an extra voxel") {
    // 1.05 / 0.15 is 7.000000000000001 in floating point, and a plain ceil
    // makes that 8
    CHECK(VoxelGrid(1.05, 1.05, 1.05, 0.15).get_nx() == 7);

    const double size = GENERATE(0.05, 0.1, 0.15, 0.2, 0.25, 0.3);
    for (int n = 1; n < 120; ++n) {
        const double room = std::round(n * size * 100.0) / 100.0;
        CHECK(VoxelGrid(room, size, size, size).get_nx() == n);
    }
}

TEST_CASE("rooms that don't divide evenly round up to cover everything") {
    CHECK(VoxelGrid(2.15, 1.0, 1.0, 0.1).get_nx() == 22);
    CHECK(VoxelGrid(0.05, 1.0, 1.0, 0.1).get_nx() == 1);
}

TEST_CASE("flat and 3D indices are inverses") {
    const VoxelGrid grid(0.5, 0.7, 0.3, 0.1);
    for (size_t flat = 0; flat < grid.get_total(); ++flat) {
        int i, j, k;
        grid.to_3d_index(flat, i, j, k);
        REQUIRE(grid.to_flat_index(i, j, k) == flat);
    }
    // x changes fastest, then y, then z
    CHECK(grid.to_flat_index(1, 0, 0) == 1);
    CHECK(grid.to_flat_index(0, 1, 0) == 5);
    CHECK(grid.to_flat_index(0, 0, 1) == 35);
}

TEST_CASE("indices outside the grid throw") {
    VoxelGrid grid(1.0, 1.0, 1.0, 0.5);
    int i, j, k;
    CHECK_THROWS_AS(grid.get(-1, 0, 0), std::out_of_range);
    CHECK_THROWS_AS(grid.get(0, 2, 0), std::out_of_range);
    CHECK_THROWS_AS(grid.set(0, 0, 2, 1.0), std::out_of_range);
    CHECK_THROWS_AS(grid.get_flat(8), std::out_of_range);
    CHECK_THROWS_AS(grid.set_flat(8, 1.0), std::out_of_range);
    CHECK_THROWS_AS(grid.to_3d_index(8, i, j, k), std::out_of_range);
}

TEST_CASE("impossible grids are refused") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double infinity = std::numeric_limits<double>::infinity();
    CHECK_THROWS_AS(VoxelGrid(0.0, 1.0, 1.0, 0.1), std::invalid_argument);
    CHECK_THROWS_AS(VoxelGrid(1.0, -1.0, 1.0, 0.1), std::invalid_argument);
    CHECK_THROWS_AS(VoxelGrid(1.0, 1.0, nan, 0.1), std::invalid_argument);
    CHECK_THROWS_AS(VoxelGrid(1.0, 1.0, 1.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(VoxelGrid(1.0, 1.0, infinity, 0.1), std::invalid_argument);
    CHECK_THROWS_AS(VoxelGrid(1.0, 1.0, 1.0, 1e-4), std::invalid_argument);   // 10^12 voxels
    CHECK_THROWS_AS(VoxelGrid(1.0, 1.0, 1.0, 1e-12), std::invalid_argument);
}

TEST_CASE("values can be stored, found and cleared") {
    VoxelGrid grid(1.0, 1.0, 1.0, 0.25);
    grid.set(1, 2, 3, 4.5);
    CHECK(grid.get(1, 2, 3) == 4.5);
    CHECK(grid.get_flat(grid.to_flat_index(1, 2, 3)) == 4.5);
    CHECK(grid.max_value() == 4.5);
    grid.reset();
    CHECK(grid.max_value() == 0.0);
}

TEST_CASE("voxel centres are half a voxel in from the edge") {
    const VoxelGrid grid(2.0, 2.0, 2.0, 0.1);
    double x, y, z;
    grid.get_voxel_centre(0, 9, 19, x, y, z);
    CHECK_THAT(x, WithinAbs(0.05, 1e-12));
    CHECK_THAT(y, WithinAbs(0.95, 1e-12));
    CHECK_THAT(z, WithinAbs(1.95, 1e-12));
}
