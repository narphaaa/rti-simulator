#include "cli.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

using Catch::Matchers::ContainsSubstring;
namespace fs = std::filesystem;

namespace {

struct Outcome {
    int code;
    std::string out, err;
};

Outcome call(const std::vector<std::string>& arguments) {
    std::ostringstream out, err;
    const int code = run_cli(arguments, out, err);
    return {code, out.str(), err.str()};
}

// tests run at the same time, and so might two copies of the whole suite, so
// every folder gets a random name
struct TemporaryFolder {
    fs::path path;
    explicit TemporaryFolder(const std::string& name)
        : path(fs::temp_directory_path() / ("rti_test_" + name + "_" + std::to_string(std::random_device{}()))) {}
    ~TemporaryFolder() { fs::remove_all(path); }
};

} // namespace

TEST_CASE("with no arguments every built-in scene is run") {
    const auto result = call({});
    CHECK(result.code == 0);
    CHECK(result.err.empty());
    for (const char* scene : {"empty", "single_person_centre", "single_person_corner",
                              "two_people", "person_with_wall"}) {
        CHECK_THAT(result.out, ContainsSubstring(scene));
    }
    CHECK_THAT(result.out, ContainsSubstring("detected nobody"));
}

TEST_CASE("someone behind a concrete wall is found") {
    // the original simulator reported a 1.97m error here
    const auto result = call({"run", "--scene", "person_with_wall"});
    CHECK(result.code == 0);
    CHECK_THAT(result.out, ContainsSubstring("found 1 of 1"));
}

TEST_CASE("run writes a page and an image") {
    const TemporaryFolder folder("run");
    const auto result = call({"run", "--scene", PROJECT_DIR "/scenes/two_people.json", "--noise", "0",
                              "--voxel", "0.2", "--layout", "ring16", "--method", "tikhonov",
                              "--lambda", "0.5", "--seed", "9", "--out", folder.path.string()});
    CHECK(result.code == 0);
    CHECK_THAT(result.out, ContainsSubstring("lambda: 0.5000"));
    CHECK(fs::file_size(folder.path / "two_people.html") > 10000);
    CHECK(fs::file_size(folder.path / "two_people.ppm") > 10000);
}

TEST_CASE("the same seed prints the same thing") {
    CHECK(call({"--seed", "3"}).out == call({"--seed", "3"}).out);
    CHECK(call({"--seed", "3"}).out != call({"--seed", "4"}).out);
}

TEST_CASE("study writes its results") {
    const TemporaryFolder folder("study");
    fs::create_directories(folder.path);
    const std::string csv = (folder.path / "r.csv").string();
    CHECK(call({"study", "--trials", "1", "--csv", csv}).code == 0);
    std::ifstream file(csv);
    std::string header;
    std::getline(file, header);
    CHECK_THAT(header, ContainsSubstring("median_error_m"));
    CHECK(call({"study", "--trials", "1", "--csv", "no/such/folder.csv"}).code == 1);
}

TEST_CASE("study can map the error across the floor") {
    const TemporaryFolder folder("map");
    fs::create_directories(folder.path);
    const std::string csv = (folder.path / "r.csv").string(), map = (folder.path / "m.csv").string();
    REQUIRE(call({"study", "--trials", "1", "--csv", csv, "--map", map}).code == 0);
    std::ifstream file(map);
    int lines = 0;
    for (std::string line; std::getline(file, line);) ++lines;
    CHECK(lines == 1 + 2 * 256);  // a header, then every spot for both layouts
}

TEST_CASE("bench compares the solver with the textbook formula") {
    const auto result = call({"bench", "--voxel", "0.4"});
    CHECK(result.code == 0);
    CHECK_THAT(result.out, ContainsSubstring("     125"));
    CHECK_THAT(result.out, ContainsSubstring("e-1"));  // agree to at least 10 digits
}

TEST_CASE("walk scores the real recordings") {
    const TemporaryFolder folder("walk");
    fs::create_directories(folder.path);
    const auto csv = (folder.path / "walks.csv").string();
    const auto result = call({"walk", "--data", PROJECT_DIR "/viewer/data/basement", "--csv", csv});
    CHECK(result.code == 0);
    CHECK(result.err.empty());
    CHECK_THAT(result.out, ContainsSubstring("published-example"));
    std::ifstream file(csv);
    int lines = 0;
    for (std::string line; std::getline(file, line);) ++lines;
    CHECK(lines == 9);  // a heading, then 4 methods on 2 walks
}

TEST_CASE("missing recordings exit with 1") {
    const auto result = call({"walk", "--data", "nowhere"});
    CHECK(result.code == 1);
    CHECK_THAT(result.err, ContainsSubstring("sensor_coords_basement_m.txt"));
}

TEST_CASE("help is available") {
    for (const char* flag : {"help", "--help", "-h"}) {
        const auto result = call({flag});
        CHECK(result.code == 0);
        CHECK_THAT(result.out, ContainsSubstring("usage:"));
    }
}

TEST_CASE("mistakes are explained and exit with 2") {
    const auto arguments = GENERATE(
        std::vector<std::string>{"dance"},
        std::vector<std::string>{"run", "--colour", "red"},
        std::vector<std::string>{"run", "--noise"},
        std::vector<std::string>{"run", "--noise", "loud"},
        std::vector<std::string>{"run", "--noise", "0.5x"},
        std::vector<std::string>{"run", "--noise", "-1"},
        std::vector<std::string>{"run", "--noise", "nan"},
        std::vector<std::string>{"run", "--voxel", "0"},
        std::vector<std::string>{"run", "--lambda", "-2"},
        std::vector<std::string>{"run", "--seed", "1.5"},
        std::vector<std::string>{"run", "--layout", "circle"},
        std::vector<std::string>{"run", "--method", "magic"},
        std::vector<std::string>{"run", "--scene", "atlantis"},
        std::vector<std::string>{"study", "--trials", "0"},
        std::vector<std::string>{"walk", "--walk", "3"},
        std::vector<std::string>{"bench", "--fast", "yes"});
    const auto result = call(arguments);
    INFO(arguments.back());
    CHECK(result.code == 2);
    CHECK(result.out.empty());
    CHECK_THAT(result.err, ContainsSubstring("error: "));
}

TEST_CASE("a missing scene file exits with 1") {
    const auto result = call({"run", "--scene", "missing.json"});
    CHECK(result.code == 1);
    CHECK_THAT(result.err, ContainsSubstring("missing.json"));
}
