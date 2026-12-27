// ============================================================================
// node.h - Sensor Nodes and Radio Links
// ============================================================================
// a "node" is one radio (an ESP32, say) at a known position in the room.
// a "link" is the straight path between two nodes.
//
// N nodes give N*(N-1)/2 links, so coverage grows quickly:
//   8 nodes = 28 links,  16 nodes = 120 links,  24 nodes = 276 links
//
// but the number of links isn't the whole story. a link only says something
// about the space it passes through, so where the nodes go matters just as
// much. see docs/results.md for how much.
// ============================================================================

#ifndef NODE_H
#define NODE_H

#include <cstddef>
#include <string>
#include <vector>

// a sensor. positions are in metres from the room's (0, 0, 0) corner.
struct Node {
    int id;
    double x, y, z;

    Node(int id, double x, double y, double z) : id(id), x(x), y(y), z(z) {}
};

// a radio path between two nodes, stored as their IDs
struct Link {
    int node_a, node_b;

    Link(int a, int b) : node_a(a), node_b(b) {}
};

class NodeNetwork {
public:
    // throws std::invalid_argument if the ID is already taken
    void add_node(int id, double x, double y, double z);

    // connect every pair of nodes once. call after adding all the nodes.
    void generate_links();

    const std::vector<Node>& get_nodes() const { return nodes_; }
    const std::vector<Link>& get_links() const { return links_; }
    size_t num_nodes() const { return nodes_.size(); }
    size_t num_links() const { return links_.size(); }

    // look a node up by ID, throws std::out_of_range if there isn't one
    const Node& get_node(int id) const;

    // ---- preset layouts ----

    // 4 nodes in the corners of a horizontal square, all at one height
    static NodeNetwork create_2d_square(double room_x, double room_y, double height);

    // 8 nodes, one in each corner of the room. simple, but 24 of its 28 links
    // run along the walls, floor and ceiling where nobody ever stands: only
    // the 4 space diagonals cross the inside of the room.
    static NodeNetwork create_3d_cube(double room_x, double room_y, double room_z);

    // rings of nodes around the walls, stacked in layers. each layer sits in
    // the middle of its share of the height (2 layers in a 2m room = 0.5m and
    // 1.5m), so no links are wasted on the floor and ceiling. with 3 layers of
    // 8, 144 of the 276 links cross the room.
    static NodeNetwork create_perimeter(double room_x, double room_y, double room_z,
                                        int nodes_per_layer, int num_layers);

    // the layouts used by the command line, the results and the live demo:
    // "cube8", "ring16" (2 layers of 8) and "ring24" (3 layers of 8)
    static NodeNetwork create_named(const std::string& name,
                                    double room_x, double room_y, double room_z);
    static const std::vector<std::string>& layout_names();

private:
    std::vector<Node> nodes_;
    std::vector<Link> links_;
};

#endif // NODE_H
