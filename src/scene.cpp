// ============================================================================
// scene.cpp - Implementation of the Scene Builder
// ============================================================================

#include "scene.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

Obstacle::Obstacle(const std::string& name,
                   double min_x, double min_y, double min_z,
                   double max_x, double max_y, double max_z,
                   double attenuation, bool is_static)
    : name(name)
    , min_x(min_x), min_y(min_y), min_z(min_z)
    , max_x(max_x), max_y(max_y), max_z(max_z)
    , attenuation(attenuation), is_static(is_static)
{
    for (double v : {min_x, min_y, min_z, max_x, max_y, max_z, attenuation}) {
        if (!std::isfinite(v)) {
            throw std::invalid_argument("obstacle '" + name + "' has a non-finite value");
        }
    }
    if (min_x >= max_x || min_y >= max_y || min_z >= max_z) {
        throw std::invalid_argument("obstacle '" + name + "' needs min < max on every axis");
    }
    if (attenuation < 0.0) {
        throw std::invalid_argument("obstacle '" + name + "' has negative attenuation");
    }
}

Scene::Scene(const std::string& name, double room_x, double room_y, double room_z)
    : name_(name), room_x_(room_x), room_y_(room_y), room_z_(room_z)
{
    for (double v : {room_x, room_y, room_z}) {
        if (!(v > 0.0) || !std::isfinite(v)) {
            throw std::invalid_argument("room dimensions must be positive");
        }
    }
}

void Scene::add_obstacle(const Obstacle& obstacle) { obstacles_.push_back(obstacle); }

void Scene::add_person(const std::string& name, double centre_x, double centre_y) {
    const double width = 0.4, depth = 0.3, height = 1.7;  // metres
    const double attenuation = 4.0;                       // dB/m
    add_obstacle(Obstacle(name,
                          centre_x - width / 2, centre_y - depth / 2, 0.0,
                          centre_x + width / 2, centre_y + depth / 2, height,
                          attenuation));
}

void Scene::add_wall(const std::string& name,
                     double x1, double y1, double x2, double y2,
                     double thickness, double height, double attenuation) {
    // the thickness goes across the wall, not past its two ends
    const bool runs_along_x = std::abs(x2 - x1) >= std::abs(y2 - y1);
    const double pad_x = runs_along_x ? 0.0 : thickness / 2;
    const double pad_y = runs_along_x ? thickness / 2 : 0.0;
    add_obstacle(Obstacle(name,
                          std::min(x1, x2) - pad_x, std::min(y1, y2) - pad_y, 0.0,
                          std::max(x1, x2) + pad_x, std::max(y1, y2) + pad_y, height,
                          attenuation, true));
}

bool Scene::wanted(const Obstacle& obstacle, Include include) {
    if (include == Include::static_only) return obstacle.is_static;
    if (include == Include::moving_only) return !obstacle.is_static;
    return true;
}

// ============================================================================
// path_loss - the exact line integral of attenuation through the scene
// ============================================================================
// a point on the line is a + t * (b - a) with t from 0 to 1. each box covers
// one interval of t (the overlap of its x, y and z slabs). cut the line at
// every interval's ends, and within each piece the set of boxes is constant:
//
//   loss = sum over pieces of (piece length) * (densest box covering it)
// ============================================================================
double Scene::path_loss(double ax, double ay, double az,
                        double bx, double by, double bz, Include include) const {
    struct Span { double enter, leave, attenuation; };
    std::vector<Span> spans;
    std::vector<double> cuts;

    const double start[3] = {ax, ay, az};
    const double step[3] = {bx - ax, by - ay, bz - az};

    for (const auto& o : obstacles_) {
        if (!wanted(o, include)) continue;
        const double lo[3] = {o.min_x, o.min_y, o.min_z};
        const double hi[3] = {o.max_x, o.max_y, o.max_z};

        double enter = 0.0, leave = 1.0;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(step[axis]) < 1e-12) {
                // parallel to this slab: either always inside it or never
                if (start[axis] < lo[axis] || start[axis] > hi[axis]) leave = -1.0;
                continue;
            }
            const double t1 = (lo[axis] - start[axis]) / step[axis];
            const double t2 = (hi[axis] - start[axis]) / step[axis];
            enter = std::max(enter, std::min(t1, t2));
            leave = std::min(leave, std::max(t1, t2));
        }
        if (leave <= enter) continue;  // the line misses this box
        spans.push_back({enter, leave, o.attenuation});
        cuts.push_back(enter);
        cuts.push_back(leave);
    }

    std::sort(cuts.begin(), cuts.end());
    double loss = 0.0;
    for (size_t c = 0; c + 1 < cuts.size(); ++c) {
        const double middle = (cuts[c] + cuts[c + 1]) / 2;
        double densest = 0.0;
        for (const auto& s : spans) {
            if (s.enter <= middle && middle <= s.leave) {
                densest = std::max(densest, s.attenuation);
            }
        }
        loss += (cuts[c + 1] - cuts[c]) * densest;
    }
    return loss * std::sqrt(step[0] * step[0] + step[1] * step[1] + step[2] * step[2]);
}

// ============================================================================
// apply_to_grid - draw the scene onto voxels
// ============================================================================
// each voxel gets the average attenuation over its volume, computed exactly.
// the edges of any obstacles cutting through the voxel split it into smaller
// boxes, and each of those is entirely inside or outside every obstacle.
//
// just testing whether the voxel's centre is inside an obstacle isn't enough:
// a 0.15m wall fits between the centres of 0.2m voxels and disappears.
// ============================================================================
void Scene::apply_to_grid(VoxelGrid& grid, Include include) const {
    grid.reset();
    const double vs = grid.get_voxel_size();

    for (int k = 0; k < grid.get_nz(); ++k) {
        for (int j = 0; j < grid.get_ny(); ++j) {
            for (int i = 0; i < grid.get_nx(); ++i) {
                const double lo[3] = {i * vs, j * vs, k * vs};
                const double hi[3] = {lo[0] + vs, lo[1] + vs, lo[2] + vs};

                std::vector<const Obstacle*> here;
                std::vector<double> edges[3];
                for (const auto& o : obstacles_) {
                    if (!wanted(o, include)) continue;
                    const double o_lo[3] = {o.min_x, o.min_y, o.min_z};
                    const double o_hi[3] = {o.max_x, o.max_y, o.max_z};
                    bool overlaps = true;
                    for (int a = 0; a < 3; ++a) {
                        overlaps = overlaps && o_lo[a] < hi[a] && o_hi[a] > lo[a];
                    }
                    if (!overlaps) continue;
                    here.push_back(&o);
                    for (int a = 0; a < 3; ++a) {
                        edges[a].push_back(std::clamp(o_lo[a], lo[a], hi[a]));
                        edges[a].push_back(std::clamp(o_hi[a], lo[a], hi[a]));
                    }
                }
                if (here.empty()) continue;

                for (auto& e : edges) std::sort(e.begin(), e.end());
                double total = 0.0;
                for (size_t p = 0; p + 1 < edges[0].size(); ++p) {
                    for (size_t q = 0; q + 1 < edges[1].size(); ++q) {
                        for (size_t r = 0; r + 1 < edges[2].size(); ++r) {
                            const double x = (edges[0][p] + edges[0][p + 1]) / 2;
                            const double y = (edges[1][q] + edges[1][q + 1]) / 2;
                            const double z = (edges[2][r] + edges[2][r + 1]) / 2;
                            double densest = 0.0;
                            for (const auto* o : here) {
                                if (x > o->min_x && x < o->max_x && y > o->min_y &&
                                    y < o->max_y && z > o->min_z && z < o->max_z) {
                                    densest = std::max(densest, o->attenuation);
                                }
                            }
                            total += densest * (edges[0][p + 1] - edges[0][p])
                                             * (edges[1][q + 1] - edges[1][q])
                                             * (edges[2][r + 1] - edges[2][r]);
                        }
                    }
                }
                grid.set(i, j, k, total / (vs * vs * vs));
            }
        }
    }
}

VoxelGrid Scene::make_grid(double voxel_size) const {
    return VoxelGrid(room_x_, room_y_, room_z_, voxel_size);
}

// ============================================================================
// presets - each one is also saved in scenes/ as an example file
// ============================================================================

Scene Scene::create_empty() { return Scene("empty"); }

Scene Scene::create_single_person_centre() {
    Scene scene("single_person_centre");
    scene.add_person("person_1", 1.0, 1.0);
    return scene;
}

Scene Scene::create_single_person_corner() {
    Scene scene("single_person_corner");
    scene.add_person("person_1", 0.3, 0.3);
    return scene;
}

Scene Scene::create_two_people() {
    Scene scene("two_people");
    scene.add_person("person_1", 0.5, 0.5);
    scene.add_person("person_2", 1.5, 1.5);
    return scene;
}

Scene Scene::create_person_with_wall() {
    Scene scene("person_with_wall");
    scene.add_wall("wall_centre", 0.0, 1.0, 2.0, 1.0, 0.15, 2.0, 12.0);
    scene.add_person("person_1", 1.0, 1.5);
    return scene;
}

std::vector<Scene> Scene::all_presets() {
    return {create_empty(), create_single_person_centre(), create_single_person_corner(),
            create_two_people(), create_person_with_wall()};
}
