// ============================================================================
// forward_model.cpp - Implementation of Signal Propagation
// ============================================================================

#include "forward_model.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

ForwardModel::ForwardModel(const VoxelGrid& grid, const NodeNetwork& network)
    : W_(static_cast<int>(network.num_links()), static_cast<int>(grid.get_total()))
{
    if (network.num_links() == 0) {
        throw std::invalid_argument("the network has no links, call generate_links() first");
    }

    // collect (row, column, value) entries, then build the matrix in one go.
    // almost all of W is zero, since a line only touches a few voxels.
    std::vector<Eigen::Triplet<double>> entries;
    const auto& links = network.get_links();
    for (size_t row = 0; row < links.size(); ++row) {
        const Node& a = network.get_node(links[row].node_a);
        const Node& b = network.get_node(links[row].node_b);
        for (const auto& [voxel, length] : trace(grid, a.x, a.y, a.z, b.x, b.y, b.z)) {
            entries.emplace_back(static_cast<int>(row), static_cast<int>(voxel), length);
        }
    }
    W_.setFromTriplets(entries.begin(), entries.end());
}

Eigen::VectorXd ForwardModel::predict(const VoxelGrid& image) const {
    if (static_cast<int>(image.get_total()) != num_voxels()) {
        throw std::invalid_argument("image and forward model have different grid sizes");
    }
    // Eigen::Map views the grid's own memory as a vector, no copy needed
    return W_ * Eigen::Map<const Eigen::VectorXd>(image.data().data(), num_voxels());
}

// ============================================================================
// trace - Siddon's ray-voxel intersection
// ============================================================================
// a point on the ray is a + t * (b - a), with t from 0 to 1.
//   1. clip t to the part of the ray inside the grid
//   2. find every t where the ray crosses a grid plane, on all three axes
//   3. sort them
//   4. between two neighbouring crossings the ray is inside a single voxel,
//      so the midpoint says which voxel and the gap says how far
// this takes O(nx + ny + nz) crossings instead of testing nx * ny * nz voxels.
// ============================================================================
std::vector<std::pair<size_t, double>> ForwardModel::trace(
    const VoxelGrid& grid,
    double ax, double ay, double az, double bx, double by, double bz)
{
    std::vector<std::pair<size_t, double>> result;
    const double eps = 1e-10;
    const double vs = grid.get_voxel_size();
    const double start[3] = {ax, ay, az};
    const double step[3] = {bx - ax, by - ay, bz - az};
    const int count[3] = {grid.get_nx(), grid.get_ny(), grid.get_nz()};

    const double ray_length = std::sqrt(step[0] * step[0] + step[1] * step[1]
                                        + step[2] * step[2]);
    if (ray_length < eps) return result;

    // ---- 1. clip to the grid ----
    double t_min = 0.0, t_max = 1.0;
    for (int axis = 0; axis < 3; ++axis) {
        const double end = count[axis] * vs;
        if (std::abs(step[axis]) < eps) {
            // parallel to this axis's planes: always between them or never
            if (start[axis] < -eps || start[axis] > end + eps) return result;
            continue;
        }
        const double t1 = -start[axis] / step[axis];
        const double t2 = (end - start[axis]) / step[axis];
        t_min = std::max(t_min, std::min(t1, t2));
        t_max = std::min(t_max, std::max(t1, t2));
    }
    if (t_max - t_min < eps) return result;

    // ---- 2. every plane crossing ----
    std::vector<double> crossings = {t_min, t_max};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(step[axis]) < eps) continue;
        for (int plane = 0; plane <= count[axis]; ++plane) {
            const double t = (plane * vs - start[axis]) / step[axis];
            if (t > t_min && t < t_max) crossings.push_back(t);
        }
    }

    // ---- 3. sort ----
    std::sort(crossings.begin(), crossings.end());

    // ---- 4. one voxel per gap ----
    for (size_t c = 0; c + 1 < crossings.size(); ++c) {
        const double length = (crossings[c + 1] - crossings[c]) * ray_length;
        if (length < eps) continue;  // two planes crossed at the same point
        const double t_mid = (crossings[c] + crossings[c + 1]) / 2;

        // normally each axis gives one voxel index. the exception is a ray
        // running exactly along a grid plane, such as a link between two nodes
        // in the middle of opposite walls. it belongs equally to the voxels on
        // both sides, and picking one would shift the image by half a voxel.
        int low[3], high[3];
        for (int axis = 0; axis < 3; ++axis) {
            const double position = (start[axis] + t_mid * step[axis]) / vs;
            const double nearest = std::round(position);
            low[axis] = high[axis] = static_cast<int>(std::floor(position));
            if (std::abs(step[axis]) < eps && std::abs(position - nearest) < 1e-9) {
                high[axis] = static_cast<int>(nearest);
                low[axis] = high[axis] - 1;
            }
            // on an outer wall there's only one side, so both clamp to it
            low[axis] = std::clamp(low[axis], 0, count[axis] - 1);
            high[axis] = std::clamp(high[axis], 0, count[axis] - 1);
        }

        const int shares = (low[0] == high[0] ? 1 : 2) * (low[1] == high[1] ? 1 : 2)
                           * (low[2] == high[2] ? 1 : 2);
        for (int k = low[2]; k <= high[2]; ++k) {
            for (int j = low[1]; j <= high[1]; ++j) {
                for (int i = low[0]; i <= high[0]; ++i) {
                    result.emplace_back(grid.to_flat_index(i, j, k), length / shares);
                }
            }
        }
    }
    return result;
}

Eigen::VectorXd simulate_measurements(const Scene& scene, const NodeNetwork& network,
                                      double noise_stddev, Random& random) {
    if (!(noise_stddev >= 0.0) || !std::isfinite(noise_stddev)) {
        throw std::invalid_argument("noise must be zero or more dB");
    }
    const auto& links = network.get_links();
    Eigen::VectorXd y(static_cast<int>(links.size()));
    for (int i = 0; i < y.size(); ++i) {
        const Node& a = network.get_node(links[static_cast<size_t>(i)].node_a);
        const Node& b = network.get_node(links[static_cast<size_t>(i)].node_b);
        const auto loss = [&](Scene::Include what) {
            return scene.path_loss(a.x, a.y, a.z, b.x, b.y, b.z, what);
        };
        y(i) = loss(Scene::Include::everything) - loss(Scene::Include::static_only);
        if (noise_stddev > 0.0) y(i) += random.normal(noise_stddev);
    }
    return y;
}
