// ============================================================================
// walk.h - Following a Real Person Around a Real House
// ============================================================================
// puts the pieces together for a recording: calibrate on the empty house, turn
// each scan into an image with the same solver the simulator uses, and track
// the person from image to image.
//
// every setting here was chosen on the first walk. the second walk was only
// used to check the result.
// ============================================================================

#ifndef WALK_H
#define WALK_H

#include "recording.h"
#include "voxel_grid.h"

#include <iosfwd>
#include <string>
#include <vector>

// scans at the start, before anyone walks in, used to learn what the empty
// house looks like. about half a minute.
constexpr int CALIBRATION_SCANS = 50;

struct WalkStep {
    Eigen::VectorXd changes;  // how much each link differs from the empty house, in dB
    Eigen::VectorXd image;    // one value per square of walk_grid()
    Position brightest;       // the answer from this image alone
    Position tracked;         // the answer after taking earlier scans into account
};

// the basement floor. the radios are all at the height of a plug socket, so
// there's nothing to tell heights apart and one layer of voxels is enough.
VoxelGrid walk_grid();

// how far each link is from its average in the empty house. a link is measured
// in both directions on every channel, and the strongest half are averaged.
//
// a person usually weakens a link but can also strengthen it, when they
// disturb a reflection that was cancelling it out. either way they're nearby,
// so the size of the change is what counts.
Eigen::MatrixXd link_changes(const Recording& recording);

std::vector<WalkStep> follow(const Recording& recording);

// the example program that Patwari published with the recordings, for
// comparison: a different weight model (ellipses instead of lines), the drop
// in signal on the 3 strongest channels, and no tracking.
std::vector<Position> follow_published(const Recording& recording);

struct WalkResult {
    int walk = 0;
    std::string method;
    int scans = 0;              // taken while the person was walking
    double median_error = 0.0;  // metres
    double p90_error = 0.0;
    double within_1m = 0.0;     // % of scans
};

WalkResult score_walk(int walk, const std::string& method, const Recording& recording,
                      const Route& route, const std::vector<Position>& answers);

// score every method on one walk
std::vector<WalkResult> study_walk(int walk, const Recording& recording, const Route& route);

void write_csv(std::ostream& out, const std::vector<WalkResult>& results);

#endif // WALK_H
