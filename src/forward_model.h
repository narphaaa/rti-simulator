// ============================================================================
// forward_model.h - Signal Propagation
// ============================================================================
// the forward problem: given what's in the room, what do the sensors read?
//
//   y = Wx + noise
//
//   y = signal lost on each link, in dB
//   x = attenuation of each voxel, in dB/m
//   W = weight matrix. W[link][voxel] is how many metres of that link lie
//       inside that voxel, worked out with Siddon's algorithm.
//
// two separate things live here, on purpose:
//
//   ForwardModel         the voxel model above. it's what the reconstruction
//                        believes about the world.
//   simulate_measurements  the pretend real world. it integrates through the
//                        scene's actual boxes and never touches a voxel.
//
// generating test data with the same W used to invert it is known as the
// "inverse crime": the discretisation errors cancel and the results look
// better than they should.
// ============================================================================

#ifndef FORWARD_MODEL_H
#define FORWARD_MODEL_H

#include "node.h"
#include "random.h"
#include "scene.h"
#include "voxel_grid.h"

#include <Eigen/Dense>
#include <Eigen/Sparse>

#include <utility>
#include <vector>

// row-major, because each row is one link and they're built a row at a time
using WeightMatrix = Eigen::SparseMatrix<double, Eigen::RowMajor>;

class ForwardModel {
public:
    // builds W, which depends only on geometry: the grid's shape and where the
    // nodes are. nothing about the room's contents goes in here.
    ForwardModel(const VoxelGrid& grid, const NodeNetwork& network);

    // the measurements this model predicts for a voxel image: Wx
    Eigen::VectorXd predict(const VoxelGrid& image) const;

    const WeightMatrix& weights() const { return W_; }
    int num_links() const { return static_cast<int>(W_.rows()); }
    int num_voxels() const { return static_cast<int>(W_.cols()); }

    // Siddon's algorithm: every voxel the segment from a to b passes through,
    // paired with the length inside it in metres.
    // Siddon, R.L. (1985), Medical Physics 12(2):252-255
    static std::vector<std::pair<size_t, double>> trace(
        const VoxelGrid& grid,
        double ax, double ay, double az, double bx, double by, double bz);

private:
    WeightMatrix W_;
};

// what the network reports for a scene: the extra loss on each link compared
// with the calibrated room, plus gaussian noise.
//
// noise_stddev is per link, in dB. 0 is a perfect sensor, 0.5 is good, 2 is
// bad. readings can come out negative and are left that way: clipping them at
// zero would make the noise average out to something above zero, and an empty
// room would look slightly full.
Eigen::VectorXd simulate_measurements(const Scene& scene, const NodeNetwork& network,
                                      double noise_stddev, Random& random);

#endif // FORWARD_MODEL_H
