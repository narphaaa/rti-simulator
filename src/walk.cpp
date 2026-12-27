// ============================================================================
// walk.cpp - Implementation of the Real House Study
// ============================================================================

#include "walk.h"

#include "forward_model.h"
#include "node.h"
#include "reconstructor.h"
#include "tracker.h"

#include <Eigen/Cholesky>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace {

constexpr double HOUSE_X = 8.25, HOUSE_Y = 8.0;  // metres, just big enough for every radio
constexpr double SQUARE = 0.25;

// real images are blurrier than simulated ones, because the signal spreads out
// and the body affects links it doesn't touch
constexpr double CORRELATION = 1.0;

void check(const Recording& recording) {
    if (recording.num_scans() < CALIBRATION_SCANS) {
        throw std::invalid_argument("the recording is too short to calibrate");
    }
}

// the rows of `streams` with the strongest signal in the empty house. weak
// links are mostly reflections, and jump around whatever anyone does.
std::vector<int> strongest(std::vector<int> streams, const Eigen::VectorXd& empty, size_t count) {
    std::stable_sort(streams.begin(), streams.end(), [&](int a, int b) { return empty(a) > empty(b); });
    streams.resize(std::min(count, streams.size()));
    return streams;
}

Eigen::VectorXd empty_house(const Recording& recording) {
    check(recording);
    return recording.strength.leftCols(CALIBRATION_SCANS).rowwise().mean();
}

} // namespace

VoxelGrid walk_grid() { return VoxelGrid(HOUSE_X, HOUSE_Y, SQUARE, SQUARE); }

Eigen::MatrixXd link_changes(const Recording& recording) {
    const Eigen::VectorXd empty = empty_house(recording);
    const int nodes = static_cast<int>(recording.sensors.size());

    // the same order as NodeNetwork::generate_links
    Eigen::MatrixXd changes(nodes * (nodes - 1) / 2, recording.num_scans());
    Eigen::Index link = 0;
    for (int a = 0; a < nodes; ++a) {
        for (int b = a + 1; b < nodes; ++b, ++link) {
            std::vector<int> streams;
            for (int channel = 0; channel < recording.channels; ++channel) {
                streams.push_back(recording.stream(channel, a, b));
                streams.push_back(recording.stream(channel, b, a));
            }
            streams = strongest(streams, empty, static_cast<size_t>(recording.channels));
            changes.row(link).setZero();
            for (int s : streams) {
                changes.row(link).array() += (recording.strength.row(s).array() - empty(s)).abs();
            }
            changes.row(link) /= static_cast<double>(streams.size());
        }
    }
    return changes;
}

std::vector<WalkStep> follow(const Recording& recording) {
    const Eigen::MatrixXd changes = link_changes(recording);
    const VoxelGrid grid = walk_grid();
    NodeNetwork network;
    for (size_t n = 0; n < recording.sensors.size(); ++n) {
        network.add_node(static_cast<int>(n), recording.sensors[n].x, recording.sensors[n].y, SQUARE / 2);
    }
    network.generate_links();

    const Reconstructor solver(ForwardModel(grid, network), grid, CORRELATION);
    // trust the readings and the prior equally. cross-validation assumes the
    // noise on each link is independent, but reflections move many links at
    // once, so on real data it trusts the readings too much.
    const double lambda = solver.average_strength(Method::smooth);
    Tracker tracker(grid.get_nx(), grid.get_ny(), SQUARE);

    std::vector<WalkStep> steps;
    for (int scan = 0; scan < recording.num_scans(); ++scan) {
        WalkStep step;
        step.changes = changes.col(scan);
        step.image = solver.smooth(step.changes, lambda);

        Eigen::Index top = 0;
        step.image.maxCoeff(&top);
        int i, j, k;
        double z;
        grid.to_3d_index(static_cast<size_t>(top), i, j, k);
        grid.get_voxel_centre(i, j, k, step.brightest.x, step.brightest.y, z);

        const size_t now = static_cast<size_t>(scan);
        const double elapsed = scan == 0 ? 0.0 : recording.times[now] - recording.times[now - 1];
        step.tracked = tracker.update(floor_map(solver.to_grid(step.image)), elapsed);
        steps.push_back(std::move(step));
    }
    return steps;
}

// ============================================================================
// follow_published - the comparison
// ============================================================================
// written from the description and settings in the published example: pixels
// every 0.2m, a link notices anything inside a thin ellipse around it, a pixel
// variance of 0.5 that's correlated over 1m, and the brightest pixel as the
// answer. the formula is solved in its links x links form, which gives the
// same image.
//
// Kaltiokallio, Bocca and Patwari (2012), IEEE MASS, describe the method.
// ============================================================================
std::vector<Position> follow_published(const Recording& recording) {
    constexpr double PIXEL = 0.2, VARIANCE = 0.5, LENGTH = 1.0, ELLIPSE = 0.1;
    constexpr size_t CHANNELS = 3;
    const Eigen::VectorXd empty = empty_house(recording);
    const auto& sensors = recording.sensors;
    const int nodes = static_cast<int>(sensors.size());

    double right = 0.0, top = 0.0;
    for (const auto& s : sensors) {
        right = std::max(right, s.x);
        top = std::max(top, s.y);
    }
    std::vector<Position> pixels;
    for (int j = 0; j * PIXEL < top; ++j) {
        for (int i = 0; i * PIXEL < right; ++i) pixels.push_back({i * PIXEL, j * PIXEL});
    }
    const Eigen::Index count = static_cast<Eigen::Index>(pixels.size());

    Eigen::MatrixXd W = Eigen::MatrixXd::Zero(nodes * (nodes - 1), count);
    Eigen::MatrixXd drops = Eigen::MatrixXd::Zero(W.rows(), recording.num_scans());
    Eigen::Index link = 0;
    for (int a = 0; a < nodes; ++a) {
        for (int b = 0; b < nodes; ++b) {
            if (a == b) continue;
            const Position &from = sensors[static_cast<size_t>(a)], &to = sensors[static_cast<size_t>(b)];
            for (Eigen::Index p = 0; p < count; ++p) {
                const Position& pixel = pixels[static_cast<size_t>(p)];
                const double detour = distance(from, pixel) + distance(pixel, to) - distance(from, to);
                if (detour < ELLIPSE) W(link, p) = 1.0;
            }
            const double inside = W.row(link).sum();
            if (inside > 0.0) W.row(link) /= inside;

            std::vector<int> streams;
            for (int c = 0; c < recording.channels; ++c) streams.push_back(recording.stream(c, a, b));
            for (int s : strongest(streams, empty, CHANNELS)) {
                drops.row(link).array() += empty(s) - recording.strength.row(s).array();
            }
            ++link;
        }
    }

    Eigen::MatrixXd covariance(count, count);
    for (Eigen::Index p = 0; p < count; ++p) {
        for (Eigen::Index q = 0; q < count; ++q) {
            covariance(p, q) = VARIANCE * std::exp(
                -distance(pixels[static_cast<size_t>(p)], pixels[static_cast<size_t>(q)]) / LENGTH);
        }
    }
    const Eigen::MatrixXd spread = covariance * W.transpose();
    Eigen::MatrixXd between = W * spread;
    between.diagonal().array() += 1.0;
    const Eigen::MatrixXd images = spread * between.ldlt().solve(drops);

    std::vector<Position> answers;
    for (Eigen::Index scan = 0; scan < images.cols(); ++scan) {
        Eigen::Index best = 0;
        images.col(scan).maxCoeff(&best);
        answers.push_back(pixels[static_cast<size_t>(best)]);
    }
    return answers;
}
