// ============================================================================
// voxel_grid.cpp - Implementation of the 3D Voxel Grid
// ============================================================================

#include "voxel_grid.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

// how many voxels are needed to cover a length.
//
// a plain ceil(length / voxel_size) is wrong for some perfectly ordinary
// rooms: 1.05 / 0.15 comes out as 7.000000000000001 in floating point, and
// ceil turns that into 8. the tiny tolerance absorbs rounding error like that
// while still rounding a genuinely uneven room up.
int voxels_along(double length, double voxel_size) {
    const double exact = length / voxel_size;
    const double count = std::max(1.0, std::ceil(exact - 1e-9 * std::max(1.0, exact)));
    if (count > std::numeric_limits<int>::max()) {
        throw std::invalid_argument("voxel size is too small for this room");
    }
    return static_cast<int>(count);
}

void require_positive(double value, const char* message) {
    // written as !(value > 0) so that NaN is rejected too
    if (!(value > 0.0) || !std::isfinite(value)) throw std::invalid_argument(message);
}

} // namespace

VoxelGrid::VoxelGrid(double room_x, double room_y, double room_z, double voxel_size)
    : room_x_(room_x), room_y_(room_y), room_z_(room_z), voxel_size_(voxel_size)
{
    require_positive(room_x, "room width must be a positive number of metres");
    require_positive(room_y, "room depth must be a positive number of metres");
    require_positive(room_z, "room height must be a positive number of metres");
    require_positive(voxel_size, "voxel size must be a positive number of metres");

    nx_ = voxels_along(room_x, voxel_size);
    ny_ = voxels_along(room_y, voxel_size);
    nz_ = voxels_along(room_z, voxel_size);

    // the solver indexes voxels with int, so refuse grids that wouldn't fit
    const double total = static_cast<double>(nx_) * ny_ * nz_;
    if (total > std::numeric_limits<int>::max()) {
        throw std::invalid_argument("voxel size is too small for this room");
    }
    voxels_.assign(static_cast<size_t>(total), 0.0);
}

size_t VoxelGrid::to_flat_index(int i, int j, int k) const {
    if (i < 0 || i >= nx_ || j < 0 || j >= ny_ || k < 0 || k >= nz_) {
        throw std::out_of_range("voxel index out of bounds");
    }
    return static_cast<size_t>(i) + static_cast<size_t>(j) * nx_
           + static_cast<size_t>(k) * nx_ * ny_;
}

// peel the dimensions off one at a time with division and remainder:
// first which z-layer, then which row in that layer, then which column
void VoxelGrid::to_3d_index(size_t flat, int& i, int& j, int& k) const {
    if (flat >= voxels_.size()) {
        throw std::out_of_range("flat index out of bounds");
    }
    const size_t layer = static_cast<size_t>(nx_) * ny_;
    k = static_cast<int>(flat / layer);
    j = static_cast<int>((flat % layer) / nx_);
    i = static_cast<int>((flat % layer) % nx_);
}

double VoxelGrid::get(int i, int j, int k) const { return voxels_[to_flat_index(i, j, k)]; }
void VoxelGrid::set(int i, int j, int k, double value) { voxels_[to_flat_index(i, j, k)] = value; }

// vector::at throws std::out_of_range by itself
double VoxelGrid::get_flat(size_t index) const { return voxels_.at(index); }
void VoxelGrid::set_flat(size_t index, double value) { voxels_.at(index) = value; }

void VoxelGrid::reset() { std::fill(voxels_.begin(), voxels_.end(), 0.0); }

double VoxelGrid::max_value() const {
    return std::max(0.0, *std::max_element(voxels_.begin(), voxels_.end()));
}

// voxel i spans [i, i+1] * voxel_size, so its centre is at (i + 0.5)
void VoxelGrid::get_voxel_centre(int i, int j, int k,
                                 double& cx, double& cy, double& cz) const {
    cx = (i + 0.5) * voxel_size_;
    cy = (j + 0.5) * voxel_size_;
    cz = (k + 0.5) * voxel_size_;
}
