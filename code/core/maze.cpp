#include "core/maze.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <glm/glm.hpp>

#include "rails/core/rail_bake.hpp"
#include "rails/core/rail_junctions.hpp"
#include "rails/core/rail_style.hpp"
#include "schema/coin_rush.gen.hpp"

namespace coin_rush {

namespace {

// Rails shorter than this are a layout slip (a branch split too close to a corner).
constexpr float kMinRail = 5.0f;

template <class T>
const T* find_component(const scene::Entity& e) {
    for (const auto& box : e.module_components) {
        if (const T* c = scene::module_component_as<T>(*box)) return c;
    }
    return nullptr;
}

std::string fmt(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(v));
    return buf;
}

// The node at the other end of `edge` from (node, port).
const rails::EdgeEnd* other_end(const rails::Edge& edge, const std::string& node, int port) {
    if (edge.from.node == node && edge.from.port == port) return &edge.to;
    return &edge.from;
}

}  // namespace

std::optional<Maze> load_maze(const scene::Scene& scene, const std::string& content_root,
                              std::string& error) {
    const rails::RailNetwork* network = nullptr;
    for (const scene::Entity& e : scene.entities) {
        if (!network) network = find_component<rails::RailNetwork>(e);
    }
    if (!network || network->rails.empty()) {
        error = "the scene has no RailNetwork with a rails file (the maze)";
        return std::nullopt;
    }
    const std::string path =
        content_root.empty() ? network->rails : content_root + "/" + network->rails;
    std::optional<rails::RailGraph> graph = rails::load_rails(path, error);
    if (!graph) return std::nullopt;

    Maze maze;
    maze.graph = std::move(*graph);
    maze.ride_height = rails::ride_height(*network);
    for (const scene::Entity& e : scene.entities) {
        const MazeSpot* spot = find_component<MazeSpot>(e);
        if (!spot) continue;
        if (spot->role == "spawn") {
            maze.spawns.push_back(spot->node);
            continue;
        }
        if (spot->role == "entrance") {
            if (!maze.entrance.empty()) {
                error = "two entrances (entity \"" + e.name + "\"); keep one";
                return std::nullopt;
            }
            maze.entrance = spot->node;
            continue;
        }
        if (spot->role == "exit") {
            maze.exits.push_back(spot->node);
            continue;
        }
        if (spot->role == "pedestal") {
            maze.pedestals.push_back({spot->node, spot->item});
            continue;
        }
        for (size_t i = 0; i < kHunters.size(); ++i) {
            if (spot->role == kHunters[i]) {
                if (!maze.homes[i].empty()) {
                    error = std::string("two homes for ") + kHunters[i] + " (entity \"" + e.name +
                            "\"); keep one MazeSpot per hunter";
                    return std::nullopt;
                }
                maze.homes[i] = spot->node;
            }
        }
    }
    return maze;
}

std::vector<std::string> check_maze(const Maze& maze) {
    std::vector<std::string> problems;
    const rails::RailGraph& graph = maze.graph;
    if (graph.nodes.empty()) return {"the railway has no nodes"};

    // The named places: dead ends are exactly the entrance, the exits and the pedestals.
    std::map<std::string, std::string> spot_at;  // node -> what is there
    auto claim = [&](const std::string& node, const std::string& what, bool dead_end) {
        if (node.empty() || !graph.find_node(node)) {
            problems.push_back(what + " names no rail node (\"" + node + "\")");
            return;
        }
        if (auto [it, fresh] = spot_at.emplace(node, what); !fresh) {
            problems.push_back(what + " and " + it->second + " share node " + node);
        }
        if (dead_end && !rails::is_dead_end(graph, node)) {
            problems.push_back(what + " (" + node + ") isn't a dead end");
        }
        if (!dead_end && rails::is_dead_end(graph, node)) {
            problems.push_back(what + " (" + node + ") is a dead end");
        }
    };
    if (maze.entrance.empty()) problems.push_back("no entrance (add a MazeSpot with role entrance)");
    else claim(maze.entrance, "the entrance", true);
    if (maze.exits.empty()) problems.push_back("no exit (add MazeSpots with role exit)");
    for (const std::string& id : maze.exits) claim(id, "exit", true);
    if (maze.pedestals.empty()) problems.push_back("no pedestal (add MazeSpots with role pedestal)");
    for (const Pedestal& p : maze.pedestals) {
        claim(p.node, "pedestal " + (p.item.empty() ? std::string("(no item)") : p.item), true);
        if (p.item.empty()) problems.push_back("pedestal on " + p.node + " has no item");
    }
    for (size_t i = 0; i < kHunters.size(); ++i) {
        const std::string who = std::string(kHunters[i]) + "'s home";
        if (maze.homes[i].empty()) problems.push_back(who + " is missing (add a MazeSpot with that role)");
        else claim(maze.homes[i], who, false);
    }
    for (const std::string& id : maze.spawns) {
        claim(id, "spawn", false);
        const rails::Node* n = graph.find_node(id);
        if (n && n->ports.size() < 3) problems.push_back("spawn " + id + " isn't an intersection");
    }
    for (const std::string& id : rails::dead_end_nodes(graph)) {
        if (!spot_at.count(id)) {
            problems.push_back("node " + id + " is a dead end that isn't the entrance, an exit or a pedestal");
        }
    }

    // Every port has a rail and every way in has a way out (dead ends turn around).
    for (const rails::Node& node : graph.nodes) {
        if (rails::is_dead_end(graph, node.id)) continue;
        const std::vector<std::vector<int>> turns = rails::node_turns(graph, node);
        for (size_t p = 0; p < node.ports.size(); ++p) {
            const std::string where = "node " + node.id + " port " + std::to_string(p);
            if (!graph.edge_at(node.id, static_cast<int>(p))) {
                problems.push_back(where + " has no rail");
            } else if (p >= turns.size() || turns[p].empty()) {
                problems.push_back(where + ": arriving there has no way out");
            }
        }
    }

    // Rail lengths.
    rails::BakeCache bakes;
    bakes.update(graph);
    for (const rails::Edge& edge : graph.edges) {
        const rails::EdgeBake* bake = bakes.find(edge.id);
        const float length = bake ? bake->length : 0.0f;
        if (length < kMinRail) {
            problems.push_back("rail " + edge.id + " is " + fmt(length) + " m long (keep it " +
                               fmt(kMinRail) + " m or more)");
        }
    }

    // Everything reachable from the entrance.
    if (graph.find_node(maze.entrance)) {
        std::set<std::string> seen{maze.entrance};
        std::vector<std::string> todo{maze.entrance};
        while (!todo.empty()) {
            const std::string id = todo.back();
            todo.pop_back();
            for (const rails::Edge& e : graph.edges) {
                for (const auto& [a, b] : {std::pair(&e.from, &e.to), std::pair(&e.to, &e.from)}) {
                    if (a->node == id && seen.insert(b->node).second) todo.push_back(b->node);
                }
            }
        }
        for (const rails::Node& n : graph.nodes) {
            if (!seen.count(n.id)) problems.push_back("node " + n.id + " can't be reached from the entrance");
        }
    }
    return problems;
}

std::optional<Start> entrance_start(const Maze& maze) {
    const rails::Node* entrance = maze.graph.find_node(maze.entrance);
    if (!entrance) return std::nullopt;
    for (size_t p = 0; p < entrance->ports.size(); ++p) {
        if (const rails::Edge* edge = maze.graph.edge_at(entrance->id, static_cast<int>(p))) {
            const rails::EdgeEnd* end = other_end(*edge, entrance->id, static_cast<int>(p));
            return Start{end->node, end->port};
        }
    }
    return std::nullopt;
}

std::string pick_spawn(const Maze& maze, uint32_t seed) {
    if (maze.spawns.empty()) return "";
    seed ^= seed >> 16;  // Mix so nearby seeds don't pick neighbours.
    seed *= 0x7feb352dU;
    seed ^= seed >> 15;
    return maze.spawns[seed % maze.spawns.size()];
}

}  // namespace coin_rush
