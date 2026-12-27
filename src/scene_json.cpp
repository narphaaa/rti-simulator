// ============================================================================
// scene_json.cpp - Loading and Saving Scenes
// ============================================================================
// separate from scene.cpp so the browser build doesn't have to carry a JSON
// parser it never uses.
// ============================================================================

#include "scene.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <stdexcept>
#include <vector>

using json = nlohmann::json;

void Scene::save_json(const std::string& filepath) const {
    json j;
    j["name"] = name_;
    j["room"] = {room_x_, room_y_, room_z_};
    j["obstacles"] = json::array();
    for (const auto& o : obstacles_) {
        json entry = {
            {"name", o.name},
            {"min", {o.min_x, o.min_y, o.min_z}},
            {"max", {o.max_x, o.max_y, o.max_z}},
            {"attenuation", o.attenuation}
        };
        if (o.is_static) entry["static"] = true;
        j["obstacles"].push_back(entry);
    }

    std::ofstream file(filepath);
    file << j.dump(4) << '\n';
    if (!file) throw std::runtime_error("could not write scene file: " + filepath);
}

Scene Scene::load_json(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file) throw std::runtime_error("could not open scene file: " + filepath);

    // every way a file can be wrong (bad syntax, missing field, wrong type,
    // impossible box) ends up as one error that names the file
    try {
        const json j = json::parse(file);
        const auto triple = [](const json& value) {
            const auto v = value.get<std::vector<double>>();
            if (v.size() != 3) throw std::invalid_argument("expected 3 numbers: [x, y, z]");
            return v;
        };

        // files from before scenes had a room size are all for a 2m cube
        const auto room = j.contains("room") ? triple(j.at("room"))
                                             : std::vector<double>{2.0, 2.0, 2.0};
        Scene scene(j.value("name", std::string("unnamed")), room[0], room[1], room[2]);
        for (const auto& entry : j.at("obstacles")) {
            const auto lo = triple(entry.at("min"));
            const auto hi = triple(entry.at("max"));
            scene.add_obstacle(Obstacle(entry.value("name", std::string("obstacle")),
                                        lo[0], lo[1], lo[2], hi[0], hi[1], hi[2],
                                        entry.at("attenuation").get<double>(),
                                        entry.value("static", false)));
        }
        return scene;
    } catch (const std::exception& e) {
        throw std::runtime_error("bad scene file " + filepath + ": " + e.what());
    }
}
