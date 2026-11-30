#pragma once

// The maze: the scene's railway plus the MazeSpots that name its places (hunter homes, the
// expedition's entrance, exits and artifact pedestals, optional player spawns), and the layout
// rules from docs/maze.md as checks. Read-only: the layout itself is content
// (tools/maze_layout.py).

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "rails/core/rail_graph.hpp"
#include "scene/scene.hpp"

namespace coin_rush {

// The hunters in home order (MazeSpot.role).
inline constexpr std::array<const char*, 4> kHunters = {"blinky", "pinky", "inky", "clyde"};

// An artifact pedestal: a dead end holding an artifact, or a fake ("fake_<rarity>").
struct Pedestal {
    std::string node;
    std::string item;
};

struct Maze {
    rails::RailGraph graph;
    float ride_height = 0.0f;          // Wheel bottom above the rails (rails::ride_height).
    std::vector<std::string> spawns;   // Player spawn nodes, in scene order (optional).
    std::array<std::string, 4> homes;  // Home node per hunter (kHunters order), "" = missing.
    std::string entrance;              // The expedition's entrance (a dead end), "" = none.
    std::vector<std::string> exits;    // Escape dead ends.
    std::vector<Pedestal> pedestals;   // Artifact dead ends, in scene order.
};

// Where a run starts: parked on `node` as if it arrived by `port` (robots::place_robot).
struct Start {
    std::string node;
    int port = 0;
};

// The maze of a running or loaded scene: its RailNetwork's railway (path relative to
// `content_root`, or as-is when that is empty) and its MazeSpots. nullopt + error when the
// scene has no railway or it doesn't load.
std::optional<Maze> load_maze(const scene::Scene& scene, const std::string& content_root,
                              std::string& error);

// What breaks the layout rules (empty = none): a dead end that isn't the entrance, an exit or a
// pedestal (or such a spot that isn't a dead end), a port without a rail, an entry with no way
// out, rails under 5 m, no entrance / exit / pedestal, two spots on one node, a missing,
// shared or dead-end home, spawns that aren't intersections, a node the entrance can't reach.
std::vector<std::string> check_maze(const Maze& maze);

// The run's start next to the entrance: the node at the other end of the entrance's rail,
// arrived at from the entrance (so the robot faces into the maze). nullopt without an entrance.
std::optional<Start> entrance_start(const Maze& maze);

// The spawn node for a run from a random seed ("" when the maze has none).
std::string pick_spawn(const Maze& maze, uint32_t seed);

}  // namespace coin_rush
