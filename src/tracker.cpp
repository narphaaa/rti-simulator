// ============================================================================
// tracker.cpp - Implementation of the Bayes Filter
// ============================================================================

#include "tracker.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

Tracker::Tracker(int nx, int ny, double cell, double speed, double trust)
    : nx_(nx), ny_(ny), cell_(cell), speed_(speed), trust_(trust)
{
    if (nx < 1 || ny < 1) throw std::invalid_argument("a tracker needs a floor");
    for (double value : {cell, speed, trust}) {
        if (!(value > 0.0) || !std::isfinite(value)) {
            throw std::invalid_argument("tracker settings must be positive");
        }
    }
    // no idea where they are yet
    const size_t squares = static_cast<size_t>(nx) * static_cast<size_t>(ny);
    belief_.assign(squares, 1.0 / static_cast<double>(squares));
}

// ============================================================================
// predict - blur by a gaussian as wide as the distance they could have walked
// ============================================================================
// a 2D gaussian blur is a blur along x followed by a blur along y, which is
// much less work than doing both at once. each square shares out exactly what
// it had, including next to a wall, so the total stays at 1.
// ============================================================================
void Tracker::predict(double seconds) {
    const double spread = speed_ * seconds / cell_;  // in squares
    if (spread <= 0.0) return;

    const auto blur = [&](int length, int lines, int step, int line_step) {
        std::vector<double> weight(static_cast<size_t>(length));
        for (int d = 0; d < length; ++d) {
            weight[static_cast<size_t>(d)] = std::exp(-0.5 * d * d / (spread * spread));
        }
        std::vector<double> next(belief_.size(), 0.0);
        for (int from = 0; from < length; ++from) {
            double total = 0.0;
            for (int to = 0; to < length; ++to) total += weight[static_cast<size_t>(std::abs(to - from))];
            for (int to = 0; to < length; ++to) {
                const double share = weight[static_cast<size_t>(std::abs(to - from))] / total;
                for (int line = 0; line < lines; ++line) {
                    next[static_cast<size_t>(to * step + line * line_step)] +=
                        share * belief_[static_cast<size_t>(from * step + line * line_step)];
                }
            }
        }
        belief_ = std::move(next);
    };
    blur(nx_, ny_, 1, nx_);
    blur(ny_, nx_, nx_, 1);
}

Position Tracker::update(const std::vector<double>& floor_map, double seconds) {
    if (floor_map.size() != belief_.size()) throw std::invalid_argument("the floor map is the wrong size");
    if (!(seconds >= 0.0) || !std::isfinite(seconds)) throw std::invalid_argument("time can't go backwards");
    predict(seconds);

    // a blank image says nothing about where they are
    const double brightest = *std::max_element(floor_map.begin(), floor_map.end());
    if (brightest > 0.0) {
        for (size_t i = 0; i < belief_.size(); ++i) {
            belief_[i] *= std::exp(trust_ * (std::max(0.0, floor_map[i]) / brightest - 1.0));
        }
        const double total = std::accumulate(belief_.begin(), belief_.end(), 0.0);
        for (double& p : belief_) p /= total;
    }
    return estimate();
}

Position Tracker::estimate() const {
    Position mean{0.0, 0.0};
    for (int j = 0; j < ny_; ++j) {
        for (int i = 0; i < nx_; ++i) {
            const double p = belief_[static_cast<size_t>(i + j * nx_)];
            mean.x += p * (i + 0.5) * cell_;
            mean.y += p * (j + 0.5) * cell_;
        }
    }
    return mean;
}
