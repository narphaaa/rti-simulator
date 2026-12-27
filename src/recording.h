// ============================================================================
// recording.h - Measurements From Real Radios
// ============================================================================
// everything else in this project makes its own measurements. this reads ones
// taken by real hardware: ten radios around the basement of a house, with
// someone walking between marked spots on the floor.
//
// the recordings are Neal Patwari's, from the University of Utah.
// viewer/data/basement/README.md says where they came from.
// ============================================================================

#ifndef RECORDING_H
#define RECORDING_H

#include "evaluation.h"

#include <Eigen/Dense>

#include <optional>
#include <string>
#include <vector>

struct Recording {
    std::vector<Position> sensors;
    int channels = 0;            // radio frequencies used in turn
    std::vector<double> times;   // of each scan, in seconds
    // received signal strength in dBm. one column per scan, one row per
    // (channel, transmitter, receiver). stream() gives the row.
    Eigen::MatrixXd strength;

    int num_scans() const { return static_cast<int>(times.size()); }
    int stream(int channel, int transmitter, int receiver) const;
};

// sensors: one "x y" line per radio, in metres.
// scans: one line per scan. every channel, then every transmitter, then every
// other radio as receiver, then the time in milliseconds. readings above
// -10dBm mean the packet was lost, and are filled in with the last good one.
// throws std::invalid_argument if the text doesn't fit that description.
Recording parse_recording(const std::string& sensors, const std::string& scans);

// where the person really was. they walked from spot to spot in time with a
// metronome, so their position at any moment can be worked out.
struct Route {
    std::vector<Position> stops;
    double start = 56.0;            // seconds into the recording
    double seconds_per_stop = 8.0;

    // nothing before they set off or after they arrive
    std::optional<Position> at(double seconds) const;
};

// spots: one "x y" line per marked spot. order: the spots visited, by number.
Route parse_route(const std::string& spots, const std::string& order);

#endif // RECORDING_H
