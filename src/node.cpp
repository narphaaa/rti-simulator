// ============================================================================
// node.cpp - Implementation of the Node Network
// ============================================================================

#include "node.h"

#include <stdexcept>

void NodeNetwork::add_node(int id, double x, double y, double z) {
    for (const auto& node : nodes_) {
        if (node.id == id) {
            throw std::invalid_argument("duplicate node ID: " + std::to_string(id));
        }
    }
    nodes_.emplace_back(id, x, y, z);
}

// starting j at i + 1 visits each pair exactly once: N*(N-1)/2 links
void NodeNetwork::generate_links() {
    links_.clear();
    for (size_t i = 0; i < nodes_.size(); ++i) {
        for (size_t j = i + 1; j < nodes_.size(); ++j) {
            links_.emplace_back(nodes_[i].id, nodes_[j].id);
        }
    }
}

const Node& NodeNetwork::get_node(int id) const {
    for (const auto& node : nodes_) {
        if (node.id == id) return node;
    }
    throw std::out_of_range("node ID not found: " + std::to_string(id));
}

// top-down view:
//
//   node 2 -------- node 3
//     |                |
//   node 0 -------- node 1
//
NodeNetwork NodeNetwork::create_2d_square(double room_x, double room_y, double height) {
    NodeNetwork network;
    network.add_node(0, 0.0,    0.0,    height);
    network.add_node(1, room_x, 0.0,    height);
    network.add_node(2, 0.0,    room_y, height);
    network.add_node(3, room_x, room_y, height);
    network.generate_links();
    return network;
}

//        node 6 -------- node 7     (top layer, z = room_z)
//       /|              /|
//   node 4 -------- node 5
//     |  node 2 ------|-- node 3    (bottom layer, z = 0)
//     | /             | /
//   node 0 -------- node 1
//
// 28 links: 12 edges + 12 face diagonals + 4 space diagonals
NodeNetwork NodeNetwork::create_3d_cube(double room_x, double room_y, double room_z) {
    NodeNetwork network;
    int id = 0;
    for (double z : {0.0, room_z}) {
        for (double y : {0.0, room_y}) {
            for (double x : {0.0, room_x}) {
                network.add_node(id++, x, y, z);
            }
        }
    }
    network.generate_links();
    return network;
}

NodeNetwork NodeNetwork::create_perimeter(double room_x, double room_y, double room_z,
                                          int nodes_per_layer, int num_layers) {
    if (nodes_per_layer < 1 || num_layers < 1) {
        throw std::invalid_argument("a perimeter layout needs at least 1 node and 1 layer");
    }

    NodeNetwork network;
    int id = 0;
    const double spacing = 2.0 * (room_x + room_y) / nodes_per_layer;

    for (int layer = 0; layer < num_layers; ++layer) {
        const double z = room_z * (layer + 0.5) / num_layers;

        for (int n = 0; n < nodes_per_layer; ++n) {
            // walk anticlockwise around the walls from the (0, 0) corner
            const double dist = n * spacing;
            double x, y;
            if (dist < room_x) {                          // along y = 0
                x = dist;
                y = 0.0;
            } else if (dist < room_x + room_y) {          // up x = room_x
                x = room_x;
                y = dist - room_x;
            } else if (dist < 2.0 * room_x + room_y) {    // back along y = room_y
                x = 2.0 * room_x + room_y - dist;
                y = room_y;
            } else {                                      // down x = 0
                x = 0.0;
                y = 2.0 * (room_x + room_y) - dist;
            }
            network.add_node(id++, x, y, z);
        }
    }
    network.generate_links();
    return network;
}

const std::vector<std::string>& NodeNetwork::layout_names() {
    static const std::vector<std::string> names = {"cube8", "ring16", "ring24"};
    return names;
}

NodeNetwork NodeNetwork::create_named(const std::string& name,
                                      double room_x, double room_y, double room_z) {
    if (name == "cube8")  return create_3d_cube(room_x, room_y, room_z);
    if (name == "ring16") return create_perimeter(room_x, room_y, room_z, 8, 2);
    if (name == "ring24") return create_perimeter(room_x, room_y, room_z, 8, 3);
    throw std::invalid_argument("unknown layout '" + name + "' (try cube8, ring16 or ring24)");
}
