// ============================================================================
// voxel_grid.h - 3D Voxel Grid Representation
// ============================================================================
// a voxel grid divides a 3D room into small cubes (voxels), each storing an
// attenuation value: how strongly that bit of space absorbs a radio signal.
// think of it as 3D pixels. voxels inside a person have high values, voxels
// full of air are zero.
//
// the values live in one flat std::vector rather than a nested 3D array:
//   1. it's cache-friendly (everything is contiguous in memory)
//   2. it *is* the column vector x in the equation y = Wx
//   3. Eigen can view it directly without copying
// ============================================================================

#ifndef VOXEL_GRID_H
#define VOXEL_GRID_H

#include <cstddef>
#include <vector>

class VoxelGrid {
public:
    // room_x/y/z: room dimensions in metres. voxel_size: cube side in metres.
    // example: a 2m x 2m x 2m room with 0.1m voxels = 20x20x20 = 8000 voxels.
    // if the room isn't a whole number of voxels wide the grid rounds up, so
    // it always covers the full room.
    // throws std::invalid_argument for sizes that aren't positive and finite.
    VoxelGrid(double room_x, double room_y, double room_z, double voxel_size);

    // ---- index conversion ----
    // index = i + (j * nx) + (k * nx * ny), so x changes fastest.
    // both directions throw std::out_of_range for anything outside the grid.
    size_t to_flat_index(int i, int j, int k) const;
    void to_3d_index(size_t flat, int& i, int& j, int& k) const;

    // ---- attenuation values, in dB/m ----
    double get(int i, int j, int k) const;
    void set(int i, int j, int k, double value);
    double get_flat(size_t index) const;
    void set_flat(size_t index, double value);

    void reset();             // back to an empty room (all zeros)
    double max_value() const; // largest value in the grid, never below zero

    // world-space centre of a voxel in metres
    void get_voxel_centre(int i, int j, int k,
                          double& cx, double& cy, double& cz) const;

    // ---- accessors ----
    int get_nx() const { return nx_; }
    int get_ny() const { return ny_; }
    int get_nz() const { return nz_; }
    size_t get_total() const { return voxels_.size(); }
    double get_voxel_size() const { return voxel_size_; }
    double get_room_x() const { return room_x_; }
    double get_room_y() const { return room_y_; }
    double get_room_z() const { return room_z_; }

    // direct access to the underlying data (for Eigen interop)
    const std::vector<double>& data() const { return voxels_; }
    std::vector<double>& data() { return voxels_; }

private:
    double room_x_, room_y_, room_z_;
    double voxel_size_;
    int nx_, ny_, nz_;
    std::vector<double> voxels_;
};

#endif // VOXEL_GRID_H
