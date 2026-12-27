#include "recording.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>
#include <stdexcept>
#include <string>

using Catch::Matchers::WithinAbs;

namespace {
const std::string THREE_RADIOS = "0 0\n4 0\n0 3\n";
}

TEST_CASE("a recording is read in channel, transmitter, receiver order") {
    // 2 channels x 3 transmitters x 2 receivers. each reading spells out its
    // own place: -(channel+1)(transmitter)(receiver)
    const auto r = parse_recording(THREE_RADIOS,
        "-101 -102 -110 -112 -120 -121 -201 -202 -210 -212 -220 -221 500\n");
    REQUIRE(r.sensors.size() == 3);
    CHECK(r.sensors[1].x == 4.0);
    CHECK(r.channels == 2);
    REQUIRE(r.num_scans() == 1);
    CHECK_THAT(r.times[0], WithinAbs(0.5, 1e-12));

    std::set<int> seen;
    for (int c = 0; c < 2; ++c) {
        for (int tx = 0; tx < 3; ++tx) {
            for (int rx = 0; rx < 3; ++rx) {
                if (tx == rx) continue;
                const int s = r.stream(c, tx, rx);
                CHECK(r.strength(s, 0) == -(100.0 * (c + 1) + 10 * tx + rx));
                seen.insert(s);
            }
        }
    }
    CHECK(seen.size() == 12);
    CHECK_THROWS_AS(r.stream(0, 1, 1), std::out_of_range);
    CHECK_THROWS_AS(r.stream(2, 0, 1), std::out_of_range);
    CHECK_THROWS_AS(r.stream(0, 0, 3), std::out_of_range);
}

TEST_CASE("lost packets take the last good reading") {
    const auto r = parse_recording("0 0\n1 0\n",
        "127 -50 0\r\n-60 127 500\r\n-61 127 1000\r\n127 -53 1500\r\n\r\n");
    REQUIRE(r.num_scans() == 4);
    CHECK(r.strength.row(0) == Eigen::RowVector4d(-60, -60, -61, -61));  // nothing before it, so the first
    CHECK(r.strength.row(1) == Eigen::RowVector4d(-50, -50, -50, -53));
}

TEST_CASE("broken recordings are refused") {
    CHECK_THROWS_AS(parse_recording("0 0\n", "-50 0\n"), std::invalid_argument);           // one radio
    CHECK_THROWS_AS(parse_recording("0 0 1\n1 0 1\n", "-50 -50 0\n"), std::invalid_argument); // 3 coordinates
    CHECK_THROWS_AS(parse_recording(THREE_RADIOS, ""), std::invalid_argument);
    CHECK_THROWS_AS(parse_recording(THREE_RADIOS, "500\n"), std::invalid_argument);        // only a time
    CHECK_THROWS_AS(parse_recording(THREE_RADIOS, "-50 -50 -50 0\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_recording("0 0\n1 0\n", "-50 -50 0\n-50 0\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_recording("0 0\n1 0\n", "-50 -50 9\n-50 -50 3\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_recording("0 0\n1 0\n", "-50 oops 0\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_recording("0 0\n1 0\n", "-50 nan 0\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_recording("0 0\n1 0\n", "-50 127 0\n-50 127 1\n"), std::invalid_argument); // dead link
}

TEST_CASE("a route gives the position at any moment") {
    const Route route = parse_route("0 0\n2 0\n2 4\n", "0\n1\n2\n1\n");
    REQUIRE(route.stops.size() == 4);
    CHECK_FALSE(route.at(55.9));          // hasn't set off
    REQUIRE(route.at(56.0));
    CHECK(route.at(56.0)->x == 0.0);
    CHECK_THAT(route.at(60.0)->x, WithinAbs(1.0, 1e-12));  // halfway to the first spot
    CHECK_THAT(route.at(66.0)->y, WithinAbs(1.0, 1e-12));  // a quarter of the way to the second
    CHECK_THAT(route.at(74.0)->y, WithinAbs(3.0, 1e-12));  // on the way back
    CHECK_FALSE(route.at(80.0));          // arrived

    CHECK_FALSE(Route{}.at(60.0));
    CHECK_THROWS_AS(parse_route("0 0\n", "1\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_route("0 0\n", "-1\n"), std::invalid_argument);
    CHECK_THROWS_AS(parse_route("0 0\n", "0.5\n"), std::invalid_argument);
}
