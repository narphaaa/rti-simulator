// ============================================================================
// tracker.h - Following Someone From One Scan to the Next
// ============================================================================
// a single image from real radios is often wrong: reflections light up places
// where nobody is. but people can't teleport. a bright spot on the far side of
// the house half a second after someone was seen here is almost certainly not
// them.
//
// this is a Bayes filter. it keeps a probability for every square of the floor
// and repeats two steps:
//
//   1. predict: they may have walked, so blur the probabilities outwards
//   2. update:  multiply by how strongly the new image points at each square
//
// a Kalman filter does the same job, but it can only believe in one place at a
// time. here a second possibility can survive for a while and win later.
// ============================================================================

#ifndef TRACKER_H
#define TRACKER_H

#include "evaluation.h"

#include <vector>

class Tracker {
public:
    static constexpr double WALKING_SPEED = 1.0;  // metres per second
    // how much more likely the brightest square is than an empty one, as a
    // power of e. scans half a second apart share the same reflections, so
    // each one is only worth a little.
    static constexpr double TRUST = 2.0;

    // the floor is nx by ny squares, each `cell` metres wide
    Tracker(int nx, int ny, double cell, double speed = WALKING_SPEED, double trust = TRUST);

    // take in a new floor map and return the best estimate of where they are.
    // seconds: how long since the last one.
    Position update(const std::vector<double>& floor_map, double seconds);

    // the average position, weighted by probability
    Position estimate() const;

    // the probability of each square. they add up to 1.
    const std::vector<double>& belief() const { return belief_; }

private:
    void predict(double seconds);

    int nx_, ny_;
    double cell_, speed_, trust_;
    std::vector<double> belief_;
};

#endif // TRACKER_H
