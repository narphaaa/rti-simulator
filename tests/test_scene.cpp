#include "random.h"
#include "scene.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <stdexcept>

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using Catch::Matchers::WithinAbs;

namespace {

double total_absorber(const VoxelGrid& grid) {
    const double volume = std::pow(grid.get_voxel_size(), 3);
    return volume * std::accumulate(grid.data().begin(), grid.data().end(), 0.0);
}

class TemporaryFile {
public:
    explicit TemporaryFile(const std::string& name)
        : path_((std::filesystem::temp_directory_path() / name).string()) {}
    ~TemporaryFile() { std::filesystem::remove(path_); }
    const std::string& path() const { return path_; }
    void write(const std::string& text) const { std::ofstream(path_) << text; }

private:
    std::string path_;
};

void check_same(const Scene& a, const Scene& b) {
    CHECK(a.get_name() == b.get_name());
    CHECK(a.get_room_x() == b.get_room_x());
    CHECK(a.get_room_y() == b.get_room_y());
    CHECK(a.get_room_z() == b.get_room_z());
    REQUIRE(a.get_obstacles().size() == b.get_obstacles().size());
    for (size_t i = 0; i < a.get_obstacles().size(); ++i) {
        const auto& p = a.get_obstacles()[i];
        const auto& q = b.get_obstacles()[i];
        CHECK(p.name == q.name);
        CHECK(p.is_static == q.is_static);
        CHECK(p.attenuation == q.attenuation);
        CHECK_THAT(p.min_x, WithinAbs(q.min_x, 1e-12));
        CHECK_THAT(p.min_y, WithinAbs(q.min_y, 1e-12));
        CHECK_THAT(p.min_z, WithinAbs(q.min_z, 1e-12));
        CHECK_THAT(p.max_x, WithinAbs(q.max_x, 1e-12));
        CHECK_THAT(p.max_y, WithinAbs(q.max_y, 1e-12));
        CHECK_THAT(p.max_z, WithinAbs(q.max_z, 1e-12));
    }
}

} // namespace

TEST_CASE("path loss matches a hand calculation") {
    // corner to corner through someone in the centre. y is the tightest
    // constraint: they fill y = 0.85 to 1.15, so the line is inside them for
    // t = 0.425 to 0.575, which is 0.15 of its 2*sqrt(3) length.
    const Scene scene = Scene::create_single_person_centre();
    const double expected = 0.15 * 2.0 * std::sqrt(3.0) * 4.0;  // 2.078 dB
    CHECK_THAT(scene.path_loss(0, 0, 0, 2, 2, 2), WithinAbs(expected, 1e-12));
    CHECK_THAT(scene.path_loss(2, 2, 2, 0, 0, 0), WithinAbs(expected, 1e-12));
    CHECK(scene.path_loss(0, 0, 1, 2, 0, 1) == 0.0);      // along a wall
    CHECK(scene.path_loss(0, 1, 1.9, 2, 1, 1.9) == 0.0);  // over their head
    CHECK(scene.path_loss(1, 1, 1, 1, 1, 1) == 0.0);      // no length at all
}

TEST_CASE("where obstacles overlap the densest one counts") {
    Scene scene;
    scene.add_obstacle(Obstacle("a", 0.0, 0.0, 0.0, 1.2, 1.0, 1.0, 2.0));
    scene.add_obstacle(Obstacle("b", 0.8, 0.0, 0.0, 2.0, 1.0, 1.0, 5.0));
    CHECK_THAT(scene.path_loss(0, 0.5, 0.5, 2, 0.5, 0.5), WithinAbs(0.8 * 2.0 + 1.2 * 5.0, 1e-12));

    VoxelGrid grid = scene.make_grid(0.4);  // voxel edges at 0.8 and 1.2
    scene.apply_to_grid(grid);
    CHECK_THAT(grid.get(1, 0, 0), WithinAbs(2.0, 1e-9));
    CHECK_THAT(grid.get(2, 0, 0), WithinAbs(5.0, 1e-9));
}

TEST_CASE("static obstacles can be separated from moving ones") {
    const Scene scene = Scene::create_person_with_wall();
    const auto loss = [&](Scene::Include what) { return scene.path_loss(1, 0, 1, 1, 2, 1, what); };
    CHECK_THAT(loss(Scene::Include::static_only), WithinAbs(0.15 * 12.0, 1e-12));
    CHECK_THAT(loss(Scene::Include::moving_only), WithinAbs(0.30 * 4.0, 1e-12));
    CHECK_THAT(loss(Scene::Include::everything), WithinAbs(0.15 * 12.0 + 0.30 * 4.0, 1e-12));
}

TEST_CASE("walls are as long as they're drawn, whichever way they run") {
    Scene scene;
    scene.add_wall("along_x", 0.5, 1.0, 1.5, 1.0, 0.1, 2.0, 12.0);
    scene.add_wall("along_y", 1.0, 1.5, 1.0, 0.5, 0.1, 2.0, 12.0);
    const auto& a = scene.get_obstacles()[0];
    const auto& b = scene.get_obstacles()[1];
    CHECK_THAT(a.max_x - a.min_x, WithinAbs(1.0, 1e-12));
    CHECK_THAT(a.max_y - a.min_y, WithinAbs(0.1, 1e-12));
    CHECK_THAT(b.max_x - b.min_x, WithinAbs(0.1, 1e-12));
    CHECK_THAT(b.max_y - b.min_y, WithinAbs(1.0, 1e-12));
}

TEST_CASE("drawing onto voxels preserves the amount of absorber") {
    const double voxel = GENERATE(0.4, 0.2, 0.125, 0.1);
    Random random(5);
    Scene scene;
    const double x = random.uniform(0.3, 1.7), y = random.uniform(0.3, 1.7);
    scene.add_person("person", x, y);
    VoxelGrid grid = scene.make_grid(voxel);
    scene.apply_to_grid(grid);
    CHECK_THAT(total_absorber(grid), WithinAbs(0.4 * 0.3 * 1.7 * 4.0, 1e-9));
    CHECK(grid.max_value() <= 4.0 + 1e-9);
}

TEST_CASE("a wall thinner than a voxel doesn't vanish") {
    // 0.15m thick, so it fits between the centres of 0.2m voxels. checking
    // only the centres used to leave this scene without its wall.
    const Scene scene = Scene::create_person_with_wall();
    VoxelGrid grid = scene.make_grid(0.2);
    scene.apply_to_grid(grid, Scene::Include::static_only);
    CHECK_THAT(total_absorber(grid), WithinAbs(2.0 * 0.15 * 2.0 * 12.0, 1e-9));
    CHECK(grid.get(0, 4, 0) > 0.0);
    CHECK(grid.get(0, 5, 0) > 0.0);
}

TEST_CASE("impossible obstacles and rooms are refused") {
    CHECK_THROWS_AS(Obstacle("inside out", 1, 0, 0, 0, 1, 1, 4.0), std::invalid_argument);
    CHECK_THROWS_AS(Obstacle("flat", 0, 0, 0, 1, 0, 1, 4.0), std::invalid_argument);
    CHECK_THROWS_AS(Obstacle("amplifier", 0, 0, 0, 1, 1, 1, -4.0), std::invalid_argument);
    CHECK_THROWS_AS(Obstacle("nan", 0, 0, 0, 1, 1, std::nan(""), 4.0), std::invalid_argument);
    CHECK_THROWS_AS(Scene("no room", 0.0, 2.0, 2.0), std::invalid_argument);
}

TEST_CASE("scenes survive being saved and loaded") {
    const TemporaryFile file("rti_round_trip.json");
    for (const auto& scene : Scene::all_presets()) {
        scene.save_json(file.path());
        check_same(Scene::load_json(file.path()), scene);
    }
    const Scene odd("odd room", 3.0, 4.0, 2.4);
    odd.save_json(file.path());
    check_same(Scene::load_json(file.path()), odd);
}

TEST_CASE("the example files match the built-in scenes") {
    for (const auto& scene : Scene::all_presets()) {
        INFO(scene.get_name());
        check_same(Scene::load_json(PROJECT_DIR "/scenes/" + scene.get_name() + ".json"), scene);
    }
}

TEST_CASE("bad scene files give an error that names the file") {
    const TemporaryFile file("rti_bad_scene.json");
    const std::string contents = GENERATE(
        "not json at all",
        "{}",
        R"({"obstacles": [{"name": "x"}]})",
        R"({"obstacles": [{"min": [0,0], "max": [1,1,1], "attenuation": 1}]})",
        R"({"obstacles": [{"min": [0,0,0], "max": [1,1,1], "attenuation": "lots"}]})",
        R"({"obstacles": [{"min": [1,1,1], "max": [0,0,0], "attenuation": 1}]})",
        R"({"room": [0, 2, 2], "obstacles": []})");
    file.write(contents);
    INFO(contents);
    CHECK_THROWS_MATCHES(Scene::load_json(file.path()), std::runtime_error,
                         MessageMatches(ContainsSubstring("rti_bad_scene.json")));
    CHECK_THROWS_AS(Scene::load_json("does/not/exist.json"), std::runtime_error);
    CHECK_THROWS_AS(Scene().save_json("does/not/exist.json"), std::runtime_error);
}
