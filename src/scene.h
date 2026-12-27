// ============================================================================
// scene.h - What's in the Room
// ============================================================================
// a scene is a room size plus a list of box-shaped obstacles, each with an
// attenuation coefficient (how strongly it absorbs radio, in dB per metre).
//
// rough values used at 2.4GHz:
//   air:       0 dB/m
//   wood:      2-3 dB/m
//   person:    4 dB/m
//   concrete:  10-15 dB/m
//
// these are effective numbers for a straight-line model, not tissue
// measurements. a real 2.4GHz wave mostly bends around a body instead of
// going through it, and that's folded into the one coefficient.
//
// static vs moving: RTI measures *change*. the network is calibrated with the
// walls and furniture already in place, so anything marked static is part of
// the baseline and cancels out. only the moving obstacles are imaged.
// ============================================================================

#ifndef SCENE_H
#define SCENE_H

#include "voxel_grid.h"

#include <string>
#include <vector>

struct Obstacle {
    std::string name;            // label, e.g. "person_1" or "wall_north"
    double min_x, min_y, min_z;  // bounding box corners in metres
    double max_x, max_y, max_z;
    double attenuation;          // dB/m
    bool is_static;              // part of the calibrated room?

    // throws std::invalid_argument for an inside-out box or a negative or
    // non-finite value
    Obstacle(const std::string& name,
             double min_x, double min_y, double min_z,
             double max_x, double max_y, double max_z,
             double attenuation, bool is_static = false);
};

class Scene {
public:
    // which obstacles to consider
    enum class Include { everything, static_only, moving_only };

    explicit Scene(const std::string& name = "unnamed",
                   double room_x = 2.0, double room_y = 2.0, double room_z = 2.0);

    // ---- building ----
    void add_obstacle(const Obstacle& obstacle);

    // a person: 0.4m wide, 0.3m deep, 1.7m tall, standing on the floor
    void add_person(const std::string& name, double centre_x, double centre_y);

    // an axis-aligned wall along the line (x1,y1)-(x2,y2). static, because
    // walls are there when the network is calibrated.
    void add_wall(const std::string& name,
                  double x1, double y1, double x2, double y2,
                  double thickness, double height, double attenuation);

    // ---- physics ----

    // exact signal loss in dB along the straight line from a to b. works on
    // the boxes themselves, with no voxels involved, so simulated measurements
    // don't depend on the resolution used to reconstruct them. where obstacles
    // overlap, the densest one wins.
    double path_loss(double ax, double ay, double az,
                     double bx, double by, double bz,
                     Include include = Include::everything) const;

    // draw the obstacles onto a voxel grid. a voxel that's 40% covered gets
    // 40% of the attenuation, so objects thinner than a voxel still show up
    // and the total amount of absorber is preserved at any resolution.
    void apply_to_grid(VoxelGrid& grid, Include include = Include::everything) const;

    // an empty grid the size of this scene's room
    VoxelGrid make_grid(double voxel_size) const;

    // ---- JSON files ----
    void save_json(const std::string& filepath) const;
    // throws std::runtime_error with the file name and reason if it can't
    static Scene load_json(const std::string& filepath);

    // ---- accessors ----
    const std::string& get_name() const { return name_; }
    const std::vector<Obstacle>& get_obstacles() const { return obstacles_; }
    double get_room_x() const { return room_x_; }
    double get_room_y() const { return room_y_; }
    double get_room_z() const { return room_z_; }

    // ---- presets (all in a 2m cube) ----
    static Scene create_empty();
    static Scene create_single_person_centre();
    static Scene create_single_person_corner();
    static Scene create_two_people();
    static Scene create_person_with_wall();  // concrete wall between person and half the room
    static std::vector<Scene> all_presets();

private:
    static bool wanted(const Obstacle& obstacle, Include include);

    std::string name_;
    double room_x_, room_y_, room_z_;
    std::vector<Obstacle> obstacles_;
};

#endif // SCENE_H
