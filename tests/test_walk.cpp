#include "walk.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using Catch::Matchers::WithinAbs;

namespace {

const std::string DATA = std::string(PROJECT_DIR) + "/viewer/data/basement/";

std::string text_of(const std::string& path) {
    std::ifstream file(path);
    REQUIRE(file);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

Recording recorded(int walk) {
    return parse_recording(text_of(DATA + "sensor_coords_basement_m.txt"),
                           text_of(DATA + "basement_listenx_out_" + std::to_string(walk) + ".txt"));
}

Route route(int walk) {
    return parse_route(text_of(DATA + "pivot_coords_basement_m.txt"),
                       text_of(DATA + "path_basement_" + std::to_string(walk) + "_f.txt"));
}

// a made-up recording from the basement's radios: every link steady at -50dBm
Recording quiet(int scans) {
    Recording r = recorded(1);
    r.times.resize(static_cast<size_t>(scans));
    r.strength = Eigen::MatrixXd::Constant(r.strength.rows(), scans, -50.0);
    return r;
}

} // namespace

TEST_CASE("the recordings are what their description says") {
    for (int walk : {1, 2}) {
        const auto r = recorded(walk);
        CHECK(r.sensors.size() == 10);
        CHECK(r.channels == 8);
        CHECK(r.strength.rows() == 720);
        CHECK(r.num_scans() == (walk == 1 ? 642 : 635));
        CHECK(r.strength.maxCoeff() < -10.0);
        CHECK(route(walk).stops.size() == 41);
        // nobody is there while it calibrates
        CHECK(r.times[CALIBRATION_SCANS] < route(walk).start);
        for (const auto& s : r.sensors) {
            CHECK((s.x >= 0 && s.x <= walk_grid().get_room_x()));
            CHECK((s.y >= 0 && s.y <= walk_grid().get_room_y()));
        }
    }
}

TEST_CASE("a link counts as changed whether it gets weaker or stronger") {
    Recording r = quiet(CALIBRATION_SCANS + 2);
    for (int c = 0; c < r.channels; ++c) {
        for (const auto& [a, b] : {std::pair{0, 1}, std::pair{1, 0}}) {
            r.strength(r.stream(c, a, b), CALIBRATION_SCANS) -= 6.0;
            r.strength(r.stream(c, a, b), CALIBRATION_SCANS + 1) += 6.0;
        }
    }
    const auto changes = link_changes(r);
    REQUIRE(changes.rows() == 45);
    CHECK(changes.leftCols(CALIBRATION_SCANS).isZero());
    CHECK_THAT(changes(0, CALIBRATION_SCANS), WithinAbs(6.0, 1e-12));
    CHECK_THAT(changes(0, CALIBRATION_SCANS + 1), WithinAbs(6.0, 1e-12));
    CHECK(changes.bottomRows(44).isZero());
}

TEST_CASE("weak readings of a link are ignored") {
    Recording r = quiet(CALIBRATION_SCANS + 1);
    for (int c = 0; c < r.channels; ++c) {
        const int s = r.stream(c, 1, 0);
        r.strength.row(s).setConstant(-90.0);
        r.strength(s, CALIBRATION_SCANS) = -60.0;  // a huge change, but on a reading that was never any good
    }
    CHECK(link_changes(r).isZero());
}

TEST_CASE("an unchanging house doesn't break anything") {
    const auto steps = follow(quiet(60));
    REQUIRE(steps.size() == 60);
    CHECK(steps.back().image.isZero());
    CHECK_THAT(steps.back().tracked.x, WithinAbs(walk_grid().get_room_x() / 2, 1e-9));
    CHECK_THROWS_AS(follow(quiet(CALIBRATION_SCANS - 1)), std::invalid_argument);
    CHECK_THROWS_AS(follow_published(quiet(CALIBRATION_SCANS - 1)), std::invalid_argument);
}

TEST_CASE("the past never depends on the future") {
    Recording r = recorded(1);
    const auto whole = follow(r);
    r.times.resize(200);
    r.strength = r.strength.leftCols(200).eval();
    const auto part = follow(r);
    CHECK(part.back().tracked.x == whole[199].tracked.x);
    CHECK(part.back().tracked.y == whole[199].tracked.y);
}

TEST_CASE("scoring counts only the scans while someone is walking") {
    Recording r = quiet(4);
    r.times = {0.0, 56.0, 60.0, 500.0};
    const Route line{{{0, 0}, {2, 0}}};
    // the first and last answers are nonsense and must not matter
    const auto result = score_walk(3, "test", r, line, {{99, 99}, {0, 0.5}, {1, 3}, {99, 99}});
    CHECK(result.scans == 2);
    CHECK_THAT(result.median_error, WithinAbs(0.5, 1e-12));
    CHECK_THAT(result.within_1m, WithinAbs(50.0, 1e-12));
    CHECK_THROWS_AS(score_walk(3, "test", r, line, {{0, 0}}), std::invalid_argument);
    r.times = {0, 1, 2, 3};
    CHECK_THROWS_AS(score_walk(3, "test", r, line, std::vector<Position>(4)), std::invalid_argument);
}

TEST_CASE("the published real-house results still hold") {
    std::vector<WalkResult> results;
    for (int walk : {1, 2}) {
        for (const auto& r : study_walk(walk, recorded(walk), route(walk))) results.push_back(r);
    }
    std::ostringstream csv;
    write_csv(csv, results);
    CHECK(csv.str() == text_of(std::string(PROJECT_DIR) + "/docs/real-walks.csv"));

    // these came from running the published Python itself, so the comparison is
    // with the real thing and not with a mistake in copying it
    CHECK_THAT(results[1].median_error, WithinAbs(1.07, 0.005));
    CHECK_THAT(results[1].p90_error, WithinAbs(2.64, 0.005));
    CHECK_THAT(results[5].median_error, WithinAbs(1.01, 0.005));
    CHECK_THAT(results[5].p90_error, WithinAbs(2.74, 0.005));

    // on both walks: tracking beats single images, which beat the example
    for (size_t first : {size_t{0}, size_t{4}}) {
        CHECK(results[first + 3].median_error < results[first + 2].median_error);
        CHECK(results[first + 2].median_error < results[first + 1].median_error);
        CHECK(results[first + 1].median_error < results[first].median_error);
    }
}
