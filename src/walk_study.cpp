// ============================================================================
// walk_study.cpp - Scoring the Real House Study
// ============================================================================

#include "walk.h"

#include <algorithm>
#include <iomanip>
#include <ostream>
#include <stdexcept>

WalkResult score_walk(int walk, const std::string& method, const Recording& recording,
                      const Route& route, const std::vector<Position>& answers) {
    if (answers.size() != recording.times.size()) {
        throw std::invalid_argument("expected one answer per scan");
    }
    std::vector<double> errors;
    for (size_t scan = 0; scan < answers.size(); ++scan) {
        if (const auto truth = route.at(recording.times[scan])) {
            errors.push_back(distance(*truth, answers[scan]));
        }
    }
    if (errors.empty()) throw std::invalid_argument("nobody walks during this recording");
    std::sort(errors.begin(), errors.end());
    const auto percentile = [&](double fraction) {
        return errors[static_cast<size_t>(fraction * static_cast<double>(errors.size() - 1))];
    };

    WalkResult result;
    result.walk = walk;
    result.method = method;
    result.scans = static_cast<int>(errors.size());
    result.median_error = percentile(0.5);
    result.p90_error = percentile(0.9);
    const auto close = std::upper_bound(errors.begin(), errors.end(), 1.0) - errors.begin();
    result.within_1m = 100.0 * static_cast<double>(close) / static_cast<double>(errors.size());
    return result;
}

std::vector<WalkResult> study_walk(int walk, const Recording& recording, const Route& route) {
    const VoxelGrid grid = walk_grid();
    const Position middle{grid.get_room_x() / 2, grid.get_room_y() / 2};
    std::vector<Position> brightest, tracked;
    for (const auto& step : follow(recording)) {
        brightest.push_back(step.brightest);
        tracked.push_back(step.tracked);
    }
    return {
        score_walk(walk, "guess-the-middle", recording, route,
                   std::vector<Position>(recording.times.size(), middle)),
        score_walk(walk, "published-example", recording, route, follow_published(recording)),
        score_walk(walk, "image-only", recording, route, brightest),
        score_walk(walk, "tracked", recording, route, tracked),
    };
}

void write_csv(std::ostream& out, const std::vector<WalkResult>& results) {
    out << "walk,method,scans,median_error_m,p90_error_m,within_1m_pct\n" << std::fixed;
    for (const auto& r : results) {
        out << r.walk << ',' << r.method << ',' << r.scans << ',' << std::setprecision(2)
            << r.median_error << ',' << r.p90_error << ',' << std::setprecision(0) << r.within_1m << '\n';
    }
}
