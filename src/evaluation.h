// ============================================================================
// evaluation.h - Finding People and Scoring the Result
// ============================================================================
// a reconstruction is a grid of numbers. to say whether it's any good, first
// turn it into an answer ("two people, here and here") and then compare that
// with the truth.
// ============================================================================

#ifndef EVALUATION_H
#define EVALUATION_H

#include "scene.h"
#include "voxel_grid.h"

#include <vector>

struct Position {
    double x, y;  // on the floor plan, in metres
};

double distance(const Position& a, const Position& b);

// somebody the image says is there
struct Target {
    Position position;
    double strength;  // how much a vertical line through them would lose, in dB
};

struct DetectionOptions {
    // an image whose brightest voxel is below this (dB/m) is an empty room.
    // with 0.5dB of noise, an empty room stays under it about 99% of the time.
    double min_peak = 0.4;
    // ignore anything weaker than this fraction of the strongest target
    double min_strength = 0.5;
    // two people can't be closer together than this, in metres
    double separation = 0.5;
};

// add up each vertical column of voxels, giving a top-down map of the room.
// nx * ny values, x changing fastest, in dB.
std::vector<double> floor_map(const VoxelGrid& image);

// find the people in an image, strongest first. empty if the room looks empty.
std::vector<Target> find_targets(const VoxelGrid& image, const DetectionOptions& options = {});

// where the moving obstacles really are
std::vector<Position> true_positions(const Scene& scene);

struct MatchResult {
    int matched = 0;          // people found
    int missed = 0;           // people not found
    int spurious = 0;         // targets that aren't anyone
    double mean_error = 0.0;  // average distance over the matched pairs, metres
};

// pair targets up with people so that as many as possible are matched and, among
// those pairings, the total distance is smallest. pairs further apart than
// max_distance don't count.
MatchResult match_targets(const std::vector<Position>& truth,
                          const std::vector<Target>& found, double max_distance);

// how well two images agree, voxel by voxel: 1 is a perfect match, 0 is
// unrelated. it ignores overall scale, so back-projection (whose units aren't
// dB/m) can be compared fairly with the others. 0 if either image is flat.
double image_correlation(const VoxelGrid& a, const VoxelGrid& b);

#endif // EVALUATION_H
