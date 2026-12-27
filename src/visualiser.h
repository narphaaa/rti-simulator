// ============================================================================
// visualiser.h - Output and Visualisation
// ============================================================================
// three ways to look at a voxel grid:
//   1. text slices, for a quick look in the terminal
//   2. PPM images, a format simple enough to write without a library
//   3. a 3D page that opens in any browser
//
// the 3D page uses the same drawing code as the website's live demo:
// viewer/js/room.js is compiled into the program and pasted into every page.
// ============================================================================

#ifndef VISUALISER_H
#define VISUALISER_H

#include "evaluation.h"
#include "node.h"
#include "voxel_grid.h"

#include <iosfwd>
#include <string>
#include <vector>

// one room in a 3D page. several are drawn side by side.
struct Panel {
    std::string label;
    const VoxelGrid* grid;
    std::vector<Target> targets;  // marked on the floor
};

class Visualiser {
public:
    // ---- text ----
    // darker characters mean more attenuation, relative to the whole grid's
    // peak, so an empty slice looks empty

    // looking down at one layer (0 = floor)
    static void print_slice_z(std::ostream& out, const VoxelGrid& grid, int layer);
    // looking from the front at one row (0 = nearest)
    static void print_slice_y(std::ostream& out, const VoxelGrid& grid, int row);

    // ---- images ----
    // one layer from each grid, side by side on a shared colour scale.
    // `scale` is the size of a voxel in pixels.
    static void export_ppm(const std::string& filepath,
                           const std::vector<const VoxelGrid*>& grids, int layer, int scale = 20);

    // ---- 3D page ----
    static void export_html(const std::string& filepath, const std::string& title,
                            const std::vector<Panel>& panels, const NodeNetwork& network);

    // the colour scale: black, blue, cyan, green, yellow, red.
    // viewer/js/room.js has the same one.
    struct Colour { unsigned char r, g, b; };
    static Colour heat_map(double value);
};

#endif // VISUALISER_H
