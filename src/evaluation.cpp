// ============================================================================
// evaluation.cpp - Implementation of Detection and Scoring
// ============================================================================

#include "evaluation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

double distance(const Position& a, const Position& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

std::vector<double> floor_map(const VoxelGrid& image) {
    const size_t area = static_cast<size_t>(image.get_nx()) * image.get_ny();
    std::vector<double> map(area, 0.0);
    for (size_t v = 0; v < image.get_total(); ++v) {
        map[v % area] += image.get_flat(v) * image.get_voxel_size();
    }
    return map;
}

// ============================================================================
// find_targets - peaks on the floor plan
// ============================================================================
// people stand up, so all of someone's attenuation is stacked over one spot.
// looking at the room from above merges the patches at different heights.
//
// then: take the strongest spot, rule out everything near it, and repeat until
// what's left is weak. the simpler option of cutting the map at a threshold
// and calling every connected region a person merges two people whenever
// there's a faint bridge between them, which there usually is.
// ============================================================================
std::vector<Target> find_targets(const VoxelGrid& image, const DetectionOptions& options) {
    std::vector<Target> targets;
    const double brightest = image.max_value();
    if (brightest <= 0.0 || brightest < options.min_peak) return targets;

    // node layouts are symmetric, so spots often tie exactly in theory and
    // differ in the 16th digit in practice, in a way that depends on the
    // compiler. rounding that away makes every platform break ties alike.
    std::vector<double> map = floor_map(image);
    const double grain = *std::max_element(map.begin(), map.end()) * 1e-9;
    for (double& value : map) value = std::round(value / grain) * grain;

    const int nx = image.get_nx(), ny = image.get_ny();
    const double vs = image.get_voxel_size();
    const auto cell = [nx](int i, int j) { return static_cast<size_t>(i + j * nx); };

    std::vector<double> remaining = map;
    while (true) {
        const size_t top = static_cast<size_t>(
            std::max_element(remaining.begin(), remaining.end()) - remaining.begin());
        const double strength = remaining[top];
        if (strength <= 0.0) break;
        if (!targets.empty() && strength < options.min_strength * targets.front().strength) break;
        const int ti = static_cast<int>(top) % nx, tj = static_cast<int>(top) / nx;

        // the edge of an area that's been ruled out can be the highest value
        // left without being a peak. it's only the slope of someone else.
        bool is_peak = true;
        for (int j = std::max(0, tj - 1); j <= std::min(ny - 1, tj + 1); ++j) {
            for (int i = std::max(0, ti - 1); i <= std::min(nx - 1, ti + 1); ++i) {
                is_peak = is_peak && map[cell(i, j)] <= strength;
            }
        }
        if (!is_peak) {
            remaining[top] = 0.0;
            continue;
        }

        // the brightest cell is only accurate to a voxel, and on a flat-topped
        // shape it can be off to one side. move to the centre of mass of what's
        // nearby, then look again from there, until it settles.
        Position centre{(ti + 0.5) * vs, (tj + 0.5) * vs};
        for (int step = 0; step < 20; ++step) {
            double x = 0.0, y = 0.0, total = 0.0;
            for (int j = 0; j < ny; ++j) {
                for (int i = 0; i < nx; ++i) {
                    const Position here{(i + 0.5) * vs, (j + 0.5) * vs};
                    if (distance(here, centre) > options.separation / 2) continue;
                    x += map[cell(i, j)] * here.x;
                    y += map[cell(i, j)] * here.y;
                    total += map[cell(i, j)];
                }
            }
            if (total <= 0.0) break;
            const Position next{x / total, y / total};
            const double moved = distance(next, centre);
            centre = next;
            if (moved < 1e-6) break;
        }
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const Position here{(i + 0.5) * vs, (j + 0.5) * vs};
                if (std::hypot(i - ti, j - tj) * vs <= options.separation
                    || distance(here, centre) <= options.separation) {
                    remaining[cell(i, j)] = 0.0;
                }
            }
        }
        targets.push_back({centre, strength});
    }
    return targets;
}

std::vector<Position> true_positions(const Scene& scene) {
    std::vector<Position> positions;
    for (const auto& o : scene.get_obstacles()) {
        if (!o.is_static) positions.push_back({(o.min_x + o.max_x) / 2, (o.min_y + o.max_y) / 2});
    }
    return positions;
}

// ============================================================================
// match_targets - optimal assignment
// ============================================================================
// taking the closest pair first can steal a target from someone who has no other
// option. instead, go through the targets one at a time and keep the best result
// for every possible *set* of people already matched, stored as a bitmask.
// that's exact, and with a handful of people the number of sets is tiny.
// ============================================================================
MatchResult match_targets(const std::vector<Position>& truth,
                          const std::vector<Target>& found, double max_distance) {
    if (truth.size() > 16) throw std::invalid_argument("can match at most 16 people");

    // best total distance for each set of matched people, -1 = not reachable
    std::vector<double> best(size_t{1} << truth.size(), -1.0);
    best[0] = 0.0;
    for (const auto& target : found) {
        std::vector<double> next = best;  // leaving this one unmatched is allowed
        for (size_t set = 0; set < best.size(); ++set) {
            if (best[set] < 0.0) continue;
            for (size_t p = 0; p < truth.size(); ++p) {
                const size_t bit = size_t{1} << p;
                const double d = distance(truth[p], target.position);
                if ((set & bit) || d > max_distance) continue;
                double& entry = next[set | bit];
                if (entry < 0.0 || best[set] + d < entry) entry = best[set] + d;
            }
        }
        best = std::move(next);
    }

    MatchResult result;
    double total = 0.0;
    for (size_t set = 0; set < best.size(); ++set) {
        if (best[set] < 0.0) continue;
        int size = 0;
        for (size_t bits = set; bits; bits &= bits - 1) ++size;
        if (size > result.matched || (size == result.matched && best[set] < total)) {
            result.matched = size;
            total = best[set];
        }
    }
    result.missed = static_cast<int>(truth.size()) - result.matched;
    result.spurious = static_cast<int>(found.size()) - result.matched;
    if (result.matched > 0) result.mean_error = total / result.matched;
    return result;
}

double image_correlation(const VoxelGrid& a, const VoxelGrid& b) {
    if (a.get_total() != b.get_total()) {
        throw std::invalid_argument("images have different sizes");
    }
    const double n = static_cast<double>(a.get_total());
    double mean_a = 0.0, mean_b = 0.0;
    for (size_t v = 0; v < a.get_total(); ++v) {
        mean_a += a.get_flat(v) / n;
        mean_b += b.get_flat(v) / n;
    }
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (size_t v = 0; v < a.get_total(); ++v) {
        const double da = a.get_flat(v) - mean_a, db = b.get_flat(v) - mean_b;
        ab += da * db;
        aa += da * da;
        bb += db * db;
    }
    return (aa < 1e-20 || bb < 1e-20) ? 0.0 : ab / std::sqrt(aa * bb);
}
