// ============================================================================
// study.h - Measuring How Well It Works
// ============================================================================
// one person in one spot says very little: a method can look brilliant because
// that spot happens to suit it. these studies put people in hundreds of random
// places and report the spread. every table in the docs comes from here.
// ============================================================================

#ifndef STUDY_H
#define STUDY_H

#include "reconstructor.h"

#include <iosfwd>
#include <string>
#include <vector>

struct StudySettings {
    std::string layout = "ring24";
    Method method = Method::smooth;
    double lambda = Reconstructor::AUTO;
    double noise = 0.5;        // dB
    double voxel_size = 0.1;   // metres
    int people = 1;
    int trials = 500;
    // false: the detector may decide the room is empty, as it would in use.
    // true: somebody is known to be there, so always give a best guess. this
    // compares how well methods *locate* people, separately from whether the
    // signal is strong enough to trust.
    bool always_answer = false;
};

struct StudyResult {
    std::string study;         // which table this row belongs to
    std::string method;
    StudySettings settings;
    double median_error = 0.0; // metres, on the floor plan
    double p90_error = 0.0;    // 90% of trials were at least this good
                               // (missing someone counts as MISSED metres)
    double found = 0.0;        // % of trials where everyone was within 0.25m
    double extra = 0.0;        // average number of targets that weren't anyone
};

// how close a target has to be to count as finding someone, in metres
constexpr double FOUND_WITHIN = 0.25;

// the error recorded when there are fewer targets than people: the longest
// distance across the 2m room's floor
constexpr double MISSED = 2.8284271247461903;

// run one configuration. people are placed at random, at least 0.8m apart.
// trial n always has the same people in it, whatever the other settings are,
// so differences between rows come from the settings and not from luck.
StudyResult run_study(const std::string& name, const StudySettings& settings);

// the baseline to beat: ignore the radio and always say "middle of the room"
StudyResult guess_the_middle(int trials);

// every configuration in docs/results.md
std::vector<StudyResult> run_all_studies(int trials = 500);

// error at each spot on the floor, for the maps in the docs
struct MapPoint {
    std::string layout;
    double x, y;
    double error;  // median over the noise samples, metres
};
std::vector<MapPoint> run_error_map(const std::string& layout, int samples = 25);

void write_csv(std::ostream& out, const std::vector<StudyResult>& results);
void write_csv(std::ostream& out, const std::vector<MapPoint>& points);

#endif // STUDY_H
