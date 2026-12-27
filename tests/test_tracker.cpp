#include "tracker.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <vector>

using Catch::Matchers::WithinAbs;

namespace {

constexpr int NX = 24, NY = 20;
constexpr double CELL = 0.25;

// a floor map with a bright patch around each place
std::vector<double> spots(const std::vector<Target>& places) {
    std::vector<double> map(NX * NY, 0.0);
    for (int j = 0; j < NY; ++j) {
        for (int i = 0; i < NX; ++i) {
            for (const auto& p : places) {
                const double d = distance({(i + 0.5) * CELL, (j + 0.5) * CELL}, p.position);
                map[static_cast<size_t>(i + j * NX)] += p.strength * std::exp(-d * d / 0.5);
            }
        }
    }
    return map;
}

double total(const Tracker& t) {
    return std::accumulate(t.belief().begin(), t.belief().end(), 0.0);
}

} // namespace

TEST_CASE("a new tracker has no idea, so it says the middle") {
    const Tracker tracker(NX, NY, CELL);
    CHECK_THAT(tracker.estimate().x, WithinAbs(3.0, 1e-9));
    CHECK_THAT(tracker.estimate().y, WithinAbs(2.5, 1e-9));
    CHECK_THAT(total(tracker), WithinAbs(1.0, 1e-12));
}

TEST_CASE("the tracker settles on someone standing still") {
    Tracker tracker(NX, NY, CELL);
    Position answer{};
    for (int n = 0; n < 20; ++n) answer = tracker.update(spots({{{1.5, 3.5}, 1.0}}), 0.5);
    CHECK(distance(answer, {1.5, 3.5}) < 0.25);
    CHECK_THAT(total(tracker), WithinAbs(1.0, 1e-12));
}

TEST_CASE("the tracker keeps up with someone walking") {
    Tracker tracker(NX, NY, CELL);
    for (int n = 0; n <= 80; ++n) {
        const Position person{1.0 + 0.05 * n, 2.5};  // 5cm every half second
        const auto answer = tracker.update(spots({{person, 1.0}}), 0.5);
        if (n > 20) CHECK(distance(answer, person) < 0.4);
    }
}

TEST_CASE("one false image doesn't move the tracker far") {
    Tracker tracker(NX, NY, CELL);
    const Position person{1.0, 1.0}, reflection{5.0, 4.0};
    for (int n = 0; n < 20; ++n) tracker.update(spots({{person, 1.0}}), 0.5);
    // the image alone would say 5m away
    const auto fooled = tracker.update(spots({{reflection, 1.0}}), 0.5);
    CHECK(distance(fooled, person) < 0.5);
    CHECK(distance(fooled, reflection) > 4.0);
}

TEST_CASE("a brighter reflection loses to a steadier history") {
    Tracker tracker(NX, NY, CELL);
    const Position person{1.0, 1.0}, reflection{5.0, 4.0};
    for (int n = 0; n < 10; ++n) tracker.update(spots({{person, 1.0}}), 0.5);
    Position answer{};
    for (int n = 0; n < 3; ++n) answer = tracker.update(spots({{person, 0.8}, {reflection, 1.0}}), 0.5);
    CHECK(distance(answer, person) < distance(answer, reflection));
}

TEST_CASE("the tracker changes its mind when the evidence keeps coming") {
    Tracker tracker(NX, NY, CELL);
    for (int n = 0; n < 20; ++n) tracker.update(spots({{{1.0, 1.0}, 1.0}}), 0.5);
    Position answer{};
    for (int n = 0; n < 30; ++n) answer = tracker.update(spots({{{5.0, 4.0}, 1.0}}), 0.5);
    CHECK(distance(answer, {5.0, 4.0}) < 0.4);
}

TEST_CASE("prediction matches a direct 2D blur") {
    Tracker tracker(NX, NY, CELL, 1.3);
    tracker.update(spots({{{0.4, 0.6}, 1.0}}), 0.0);  // near a corner, where the walls matter
    const auto before = tracker.belief();
    const std::vector<double> blank(NX * NY, 0.0);
    tracker.update(blank, 0.7);                       // nothing seen, so only the prediction runs

    const double sigma = 1.3 * 0.7;
    std::vector<double> expected(before.size(), 0.0);
    for (size_t a = 0; a < before.size(); ++a) {
        const auto weight = [&](size_t b) {
            const double dx = (static_cast<double>(a % NX) - static_cast<double>(b % NX)) * CELL;
            const double dy = (static_cast<double>(a / NX) - static_cast<double>(b / NX)) * CELL;
            return std::exp(-(dx * dx + dy * dy) / (2 * sigma * sigma));
        };
        double sum = 0.0;
        for (size_t b = 0; b < before.size(); ++b) sum += weight(b);
        for (size_t b = 0; b < before.size(); ++b) expected[b] += before[a] * weight(b) / sum;
    }
    double worst = 0.0;
    for (size_t b = 0; b < expected.size(); ++b) {
        worst = std::max(worst, std::abs(expected[b] - tracker.belief()[b]));
    }
    CHECK(worst < 1e-12);
    CHECK_THAT(total(tracker), WithinAbs(1.0, 1e-12));
}

TEST_CASE("bad tracker inputs are refused") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_AS(Tracker(0, 5, CELL), std::invalid_argument);
    CHECK_THROWS_AS(Tracker(5, 5, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(Tracker(5, 5, CELL, -1.0), std::invalid_argument);
    CHECK_THROWS_AS(Tracker(5, 5, CELL, 1.0, nan), std::invalid_argument);
    Tracker tracker(NX, NY, CELL);
    CHECK_THROWS_AS(tracker.update({1.0, 2.0}, 0.5), std::invalid_argument);
    CHECK_THROWS_AS(tracker.update(std::vector<double>(NX * NY, 1.0), -0.5), std::invalid_argument);
    CHECK_THROWS_AS(tracker.update(std::vector<double>(NX * NY, 1.0), nan), std::invalid_argument);
}
