#include "node.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace {

// does a link pass through the room, or just run along one of its surfaces?
bool crosses_the_room(const Node& a, const Node& b, double size) {
    const auto on_same_face = [size](double p, double q) {
        return p == q && (p == 0.0 || p == size);
    };
    return !on_same_face(a.x, b.x) && !on_same_face(a.y, b.y) && !on_same_face(a.z, b.z);
}

int crossing_links(const NodeNetwork& network, double size) {
    int count = 0;
    for (const auto& link : network.get_links()) {
        if (crosses_the_room(network.get_node(link.node_a), network.get_node(link.node_b), size)) ++count;
    }
    return count;
}

} // namespace

TEST_CASE("every pair of nodes is linked exactly once") {
    const int nodes = GENERATE(range(1, 12));
    const auto network = NodeNetwork::create_perimeter(2.0, 2.0, 2.0, nodes, 1);
    std::set<std::pair<int, int>> pairs;
    for (const auto& link : network.get_links()) {
        CHECK(link.node_a < link.node_b);
        pairs.insert({link.node_a, link.node_b});
    }
    CHECK(pairs.size() == network.num_links());
    CHECK(network.num_links() == static_cast<size_t>(nodes * (nodes - 1) / 2));
}

TEST_CASE("nodes are looked up by ID") {
    NodeNetwork network;
    network.add_node(7, 1.0, 2.0, 3.0);
    CHECK(network.get_node(7).y == 2.0);
    CHECK_THROWS_AS(network.get_node(0), std::out_of_range);
    CHECK_THROWS_AS(network.add_node(7, 0.0, 0.0, 0.0), std::invalid_argument);
}

TEST_CASE("preset layouts have the documented sizes") {
    CHECK(NodeNetwork::create_2d_square(2.0, 2.0, 1.0).num_links() == 6);
    CHECK(NodeNetwork::create_named("cube8", 2.0, 2.0, 2.0).num_links() == 28);
    CHECK(NodeNetwork::create_named("ring16", 2.0, 2.0, 2.0).num_links() == 120);
    CHECK(NodeNetwork::create_named("ring24", 2.0, 2.0, 2.0).num_links() == 276);
    CHECK_THROWS_AS(NodeNetwork::create_named("nope", 2.0, 2.0, 2.0), std::invalid_argument);
    for (const auto& name : NodeNetwork::layout_names()) {
        CHECK_NOTHROW(NodeNetwork::create_named(name, 2.0, 3.0, 2.5));
    }
}

TEST_CASE("most links in the corner layout never enter the room") {
    // this is why cube8 performs so badly
    CHECK(crossing_links(NodeNetwork::create_named("cube8", 2.0, 2.0, 2.0), 2.0) == 4);
    CHECK(crossing_links(NodeNetwork::create_named("ring24", 2.0, 2.0, 2.0), 2.0) == 144);
}

TEST_CASE("perimeter nodes sit on the walls, clear of the floor and ceiling") {
    const auto network = NodeNetwork::create_perimeter(2.0, 3.0, 2.4, 7, 3);
    CHECK(network.num_nodes() == 21);
    for (const auto& n : network.get_nodes()) {
        const bool on_x_wall = n.x == 0.0 || std::abs(n.x - 2.0) < 1e-12;
        const bool on_y_wall = n.y == 0.0 || std::abs(n.y - 3.0) < 1e-12;
        CHECK((on_x_wall || on_y_wall));
        CHECK((n.x >= 0.0 && n.x <= 2.0 && n.y >= 0.0 && n.y <= 3.0));
        CHECK((n.z > 0.0 && n.z < 2.4));
    }
    CHECK_THROWS_AS(NodeNetwork::create_perimeter(2.0, 2.0, 2.0, 0, 2), std::invalid_argument);
    CHECK_THROWS_AS(NodeNetwork::create_perimeter(2.0, 2.0, 2.0, 8, 0), std::invalid_argument);
}
