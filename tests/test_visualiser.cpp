#include "visualiser.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

using Catch::Matchers::ContainsSubstring;

namespace {

std::string read_and_delete(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    std::stringstream contents;
    contents << file.rdbuf();
    file.close();
    std::filesystem::remove(path);
    return contents.str();
}

std::string temporary(const std::string& name) {
    return (std::filesystem::temp_directory_path()
            / (std::to_string(std::random_device{}()) + "_" + name)).string();
}

} // namespace

TEST_CASE("text slices are the right way up") {
    VoxelGrid grid(0.3, 0.2, 0.2, 0.1);
    grid.set(0, 1, 0, 4.0);  // back left, on the floor
    grid.set(2, 0, 0, 2.0);  // front right, on the floor
    std::ostringstream top, front, ceiling;
    Visualiser::print_slice_z(top, grid, 0);
    CHECK(top.str() == "+---+\n|@  |\n|  +|\n+---+\n");
    Visualiser::print_slice_y(front, grid, 0);
    CHECK(front.str() == "+---+\n|   |\n|  +|\n+---+\n");
    Visualiser::print_slice_z(ceiling, grid, 1);
    CHECK(ceiling.str() == "+---+\n|   |\n|   |\n+---+\n");
}

TEST_CASE("the heat map runs from black through blue and green to red") {
    const auto is = [](double value, int r, int g, int b) {
        const auto c = Visualiser::heat_map(value);
        return c.r == r && c.g == g && c.b == b;
    };
    CHECK(is(0.0, 0, 0, 0));
    CHECK(is(0.2, 0, 0, 255));
    CHECK(is(0.4, 0, 255, 255));
    CHECK(is(0.6, 0, 255, 0));
    CHECK(is(0.8, 255, 255, 0));
    CHECK(is(1.0, 255, 0, 0));
    CHECK(is(0.1, 0, 0, 128));
    CHECK(is(-1.0, 0, 0, 0));
    CHECK(is(2.0, 255, 0, 0));
}

TEST_CASE("images have the right size and orientation") {
    VoxelGrid grid(0.3, 0.2, 0.1, 0.1);
    grid.set(0, 1, 0, 1.0);  // back left, so top left of the image
    const std::string path = temporary("rti_test.ppm");
    Visualiser::export_ppm(path, {&grid, &grid}, 0, 5);
    const std::string file = read_and_delete(path);

    const std::string header = "P6\n34 10\n255\n";  // two 15px images and a 4px gap
    REQUIRE(file.rfind(header, 0) == 0);
    CHECK(file.size() == header.size() + 34 * 10 * 3);
    CHECK(static_cast<unsigned char>(file[header.size()]) == 255);  // red, for the peak
    CHECK(static_cast<unsigned char>(file[header.size() + 1]) == 0);
    CHECK(file[file.size() - 1] == 0);  // black, for nothing
}

TEST_CASE("3D pages contain the scene as data") {
    VoxelGrid grid(1.0, 1.0, 1.0, 0.0625);
    grid.set(3, 2, 1, 2.0);
    grid.set(0, 0, 0, 0.01);  // too faint to draw
    const auto network = NodeNetwork::create_3d_cube(1.0, 1.0, 1.0);
    const std::string path = temporary("rti_test.html");
    Visualiser::export_html(path, "a <b> & c", {{"</script><b>", &grid, {{{0.25, 0.75}, 1.0}}}}, network);
    const std::string page = read_and_delete(path);

    CHECK_THAT(page, ContainsSubstring("<h1>a &lt;b&gt; &amp; c</h1>"));
    CHECK_THAT(page, ContainsSubstring("class RoomView"));
    CHECK_THAT(page, !ContainsSubstring("{{"));

    const std::string open = R"(<script type="application/json" id="data">)";
    const size_t from = page.find(open) + open.size();
    const auto data = nlohmann::json::parse(page.substr(from, page.find("</script>", from) - from));
    // the page used to round positions to 2 decimals, which moved small voxels
    CHECK(data["voxelSize"] == 0.0625);
    CHECK(data["nodes"].size() == 8);
    CHECK(data["panels"][0]["label"] == "</script><b>");
    REQUIRE(data["panels"][0]["voxels"].size() == 1);
    CHECK(data["panels"][0]["voxels"][0][0] == grid.to_flat_index(3, 2, 1));
    CHECK(data["panels"][0]["targets"][0][1] == 0.75);
}

TEST_CASE("output problems are reported") {
    const VoxelGrid grid(1.0, 1.0, 1.0, 0.5), other(1.0, 1.0, 1.0, 0.25);
    const auto network = NodeNetwork::create_3d_cube(1.0, 1.0, 1.0);
    CHECK_THROWS_AS(Visualiser::export_ppm("no/such/folder.ppm", {&grid}, 0), std::runtime_error);
    CHECK_THROWS_AS(Visualiser::export_html("no/such/folder.html", "x", {{"", &grid, {}}}, network),
                    std::runtime_error);
    CHECK_THROWS_AS(Visualiser::export_ppm("x.ppm", {}, 0), std::invalid_argument);
    CHECK_THROWS_AS(Visualiser::export_ppm("x.ppm", {&grid, &other}, 0), std::invalid_argument);
    CHECK_THROWS_AS(Visualiser::export_html("x.html", "x", {}, network), std::invalid_argument);
    CHECK_THROWS_AS(Visualiser::export_html("x.html", "x", {{"", &grid, {}}, {"", &other, {}}}, network),
                    std::invalid_argument);
}
