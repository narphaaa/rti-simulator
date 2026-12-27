#include "study.h"

#include "evaluation.h"
#include "forward_model.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using Catch::Matchers::WithinAbs;

namespace {

std::vector<std::vector<std::string>> read_csv(std::istream& in) {
    std::vector<std::vector<std::string>> rows;
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> cells;
        std::istringstream stream(line);
        for (std::string cell; std::getline(stream, cell, ',');) cells.push_back(cell);
        rows.push_back(cells);
    }
    return rows;
}

} // namespace

TEST_CASE("the default setup finds people wherever they stand") {
    StudySettings settings;
    settings.trials = 60;
    const auto result = run_study("quick", settings);
    CHECK(result.found >= 93.0);
    CHECK(result.median_error < 0.10);
    CHECK(result.median_error < 0.25 * guess_the_middle(60).median_error);
}

TEST_CASE("studies are repeatable") {
    StudySettings settings;
    settings.trials = 10;
    settings.people = 2;
    const auto a = run_study("a", settings), b = run_study("b", settings);
    CHECK(a.median_error == b.median_error);
    CHECK(a.found == b.found);
}

TEST_CASE("the error map covers the room") {
    const auto points = run_error_map("cube8", 1);
    CHECK(points.size() == 256);
    std::ostringstream csv;
    write_csv(csv, points);
    CHECK(csv.str().rfind("layout,x_m,y_m,median_error_m\ncube8,0.250,0.250,", 0) == 0);
}

// web/test/simulator.test.mjs checks the WebAssembly build against this same
// file, so the demo is known to give the same answers as the native program
TEST_CASE("results match the values shared with the browser build") {
    std::ifstream file(PROJECT_DIR "/tests/golden.json");
    const auto golden = nlohmann::json::parse(file);
    for (const auto& c : golden) {
        INFO(c.dump());
        const auto network = NodeNetwork::create_named(
            NodeNetwork::layout_names().at(c["layout"].get<size_t>()), 2.0, 2.0, 2.0);
        const VoxelGrid grid(2.0, 2.0, 2.0, c["voxel"].get<double>());
        const Reconstructor reconstructor(ForwardModel(grid, network), grid);
        Scene scene;
        for (const auto& p : c["people"]) scene.add_person("person", p[0], p[1]);
        Random random(c["seed"].get<std::uint64_t>());
        const auto y = simulate_measurements(scene, network, c["noise"], random);
        const auto image = reconstructor.reconstruct(
            all_methods().at(c["method"].get<size_t>()), y);
        DetectionOptions options;
        if (c["method"] == 0) options.min_peak = 0.0;
        const auto targets = find_targets(reconstructor.to_grid(image), options);

        CHECK_THAT(y.sum(), WithinAbs(c["measurement_sum"].get<double>(), 1e-6));
        CHECK_THAT(image.sum(), WithinAbs(c["image_sum"].get<double>(), 1e-4));
        REQUIRE(targets.size() == c["targets"].size());
        for (size_t t = 0; t < targets.size(); ++t) {
            CHECK_THAT(targets[t].position.x, WithinAbs(c["targets"][t][0].get<double>(), 1e-6));
            CHECK_THAT(targets[t].position.y, WithinAbs(c["targets"][t][1].get<double>(), 1e-6));
        }
    }
}

TEST_CASE("the published results can be reproduced", "[slow]") {
    std::ifstream file(PROJECT_DIR "/docs/results.csv");
    const auto published = read_csv(file);
    std::stringstream fresh_csv;
    write_csv(fresh_csv, run_all_studies());
    const auto fresh = read_csv(fresh_csv);

    REQUIRE(published.size() == fresh.size());
    CHECK(published[0] == fresh[0]);
    for (size_t r = 1; r < fresh.size(); ++r) {
        INFO("row " << r << ": " << fresh[r][0] << ' ' << fresh[r][1] << ' ' << fresh[r][2]);
        REQUIRE(published[r].size() == 11);
        for (size_t c = 0; c < 7; ++c) CHECK(published[r][c] == fresh[r][c]);
        // different compilers round differently, which can tip a borderline
        // trial or two out of 500
        CHECK_THAT(std::stod(fresh[r][7]), WithinAbs(std::stod(published[r][7]), 0.02));
        CHECK_THAT(std::stod(fresh[r][9]), WithinAbs(std::stod(published[r][9]), 1.0));
        CHECK_THAT(std::stod(fresh[r][10]), WithinAbs(std::stod(published[r][10]), 0.05));
    }
}
