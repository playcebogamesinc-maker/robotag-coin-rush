#pragma once

// The hunters' brains (docs/hunters.md): real routes along the rails and four ways of hunting
// that work together. Pure logic, no scene: the run (coin_rush.cpp) says where everybody is and
// gives each hunter robot a driver that asks choose() at every intersection.
//
//   - ChaseMap: the railway as a graph of "arrivals" (a robot reaching a node by one of its
//     ports) with every shortest distance between them, the robot's way in included: a hunter
//     can't turn back, so the shortest way for it depends on the way it is going.
//   - Goal: where a hunter wants to be (one or more arrivals, each with a distance to add).
//     choose() takes the exit with the shortest way to the goal.
//   - plan_chase(): each hunter's goal this tick, from the player's spot, its queued turn and
//     where it is probably going (the nearest exit when it carries an artifact, else the nearest
//     artifact still on a pedestal):
//       Blinky, the chaser:   the shortest way to the player itself (from behind or head-on).
//       Pinky, the ambusher:  the first node on the player's likely route she reaches before
//                             it does; from there she drives head-on at it.
//       Inky, the cutter:     the same on the route the player would take to get around Pinky
//                             and Blinky: he closes the escape.
//       Clyde, the guard:     the node nearest the player's goal on its route that he reaches
//                             first: he waits in front of the exit (or the artifact).
//     Everyone goes straight for the player when it is close along the rails, and a hunter
//     alone in an expedition ambushes when it can, else chases. `cunning` below 1 makes a
//     hunter forget its role (and just chase) for some 2 s spells.

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/hunters.hpp"
#include "rails/core/rail_graph.hpp"
#include "robots/core/robot_motion.hpp"

namespace coin_rush {

// Turning around at a dead end costs a stop and a launch: counted as this many metres.
inline constexpr float kTurnaroundCost = 6.0f;
// Closer than this along the rails: every hunter goes straight for the player.
inline constexpr float kCloseChase = 8.0f;
// A hunter "gets there first" when it would arrive at least this much earlier (seconds).
inline constexpr float kAmbushMargin = 0.2f;
// Ambushes look this far along the player's likely route (metres): further on, it may well
// have turned elsewhere.
inline constexpr float kAmbushHorizon = 40.0f;
// A hunter decides its turn this far before the intersection's line (metres), so the choice
// uses fresh positions; earlier asks are answered "not yet".
inline constexpr float kDecideAhead = 3.0f;

// Where a robot is, seen by the hunters: on its way to `node`, arriving by port `entry`,
// `ahead` metres before it; it came from `back_node` (left it by `back_port`), `behind` metres
// back. Parked: on `node` (entry = the port it arrived by, -1 = unknown), ahead 0, no back.
struct RailSpot {
    int node = -1;
    int entry = -1;
    float ahead = 0.0f;
    int back_node = -1;
    int back_port = -1;
    float behind = 0.0f;
    bool parked = false;
    bool valid() const { return node >= 0; }
};

// An arrival to aim for: reaching `node` (by port `entry`, -1 = any) and then `extra` metres
// more (negative: the target is that far before the node).
struct Target {
    int node = -1;
    int entry = -1;
    float extra = 0.0f;
};
using Goal = std::vector<Target>;

class ChaseMap {
public:
    explicit ChaseMap(const rails::RailGraph& graph);

    const robots::RailMap& rails() const { return map_; }
    int node_index(const std::string& id) const;  // -1 = none
    const std::string& node_id(int node) const;
    int node_count() const { return static_cast<int>(map_.nodes().size()); }

    // One move from an arrival: leave by `exit` (a legal turn, or back the way it came at a dead
    // end) and arrive at (`node`, `entry`) after `length` metres (turnarounds cost more).
    // Worked out once when the map is built (no allocation per call: the brains ask often).
    struct Move {
        int exit = -1;
        int node = -1;
        int entry = -1;
        float length = 0.0f;
    };
    const std::vector<Move>& moves(int node, int entry) const;

    // Shortest metres from arriving at (node, entry) to arriving at `to` (by `to_entry`, -1 =
    // any way in); 0 when it is the same arrival (or the same node and any way in). A huge
    // number when unreachable. entry -1 = a robot parked there that may leave by any port.
    float distance(int node, int entry, int to, int to_entry = -1) const;
    // ... from a robot's spot (its `ahead` included).
    float distance(const RailSpot& from, int to, int to_entry = -1) const;
    // Shortest metres to the goal (the best of its targets) from arriving at (node, entry).
    float goal_distance(int node, int entry, const Goal& goal) const;
    float goal_distance(const RailSpot& from, const Goal& goal) const;

    // The swipe for a hunter arriving at `node` by `entry`: up / left / right, the exit with the
    // shortest way to `goal` (ties: up, left, right); never back, but Up at a dead end (the
    // robot turns around there). nullopt = no way on.
    std::optional<robots::Swipe> choose(int node, int entry, const Goal& goal) const;

    // A robot on track `track` (robots::RailMap index), `along` metres from its start, going
    // `dir` (+1 = towards its end); corners count as being on their node.
    RailSpot locate(int track, float along, int dir) const;
    // From a RailRider: `rail` id ("" = parked on `node`, arrived by `entry`, -1 = unknown).
    RailSpot locate(const std::string& rail, const std::string& node, float along, int dir,
                    int entry = -1) const;
    // From a robots::Rider (tests).
    RailSpot locate(const robots::Rider& rider) const;

    // A track's length in metres (RailMap index).
    float track_length(int track) const;

    // The goal "touch the robot at `spot`": catch it up from behind or meet it head-on.
    Goal reach(const RailSpot& spot) const;

    // The route a robot at `from` would drive to the nearest of `goals` (nodes): every node it
    // passes, with the metres to it. `first_exit` = the exit it has queued at `from.node` (-1 =
    // free choice; a free robot may also turn back, at kTurnaroundCost). Nodes in `avoid` cost
    // as if they were 200 m further (taken only when there is no other way).
    struct Waypoint {
        int node = -1;
        int entry = -1;
        float distance = 0.0f;
    };
    std::vector<Waypoint> route(const RailSpot& from, int first_exit, const std::vector<int>& goals,
                                const std::vector<int>& avoid = {}) const;

private:
    int arrival(int node, int entry) const;  // Index of an arrival, -1 = none.
    std::vector<Move> compute_moves(int node, int entry) const;

    robots::RailMap map_;
    std::vector<std::string> ids_;
    std::unordered_map<std::string, int> index_;
    std::vector<int> first_arrival_;  // Per node: its arrivals start here (one per port).
    std::vector<int> arrival_node_;
    std::vector<int> arrival_entry_;
    std::vector<float> between_;  // arrivals x arrivals shortest distances.
    std::vector<float> to_node_;  // arrivals x nodes (any way in).
    std::vector<std::vector<Move>> arrival_moves_;  // Per arrival: moves().
    std::vector<std::vector<Move>> parked_moves_;   // Per node: moves(node, -1).
};

// What the hunters know this tick.
struct ChaseView {
    RailSpot player;
    int player_exit = -1;       // The exit of the player's queued turn at player.node, -1 = none.
    float player_speed = 9.8f;  // m/s (top speed).
    std::vector<int> player_goals;  // Where it is probably heading (nodes).
    int64_t ticks = 0;              // Play ticks (the cunning spells).
    uint32_t seed = 0;              // Changes every run.
};

// One hunter as plan_chase sees it.
struct ChaseHunter {
    Hunter who = Hunter::Blinky;
    RailSpot spot;
    float speed = 6.0f;    // m/s
    bool out = false;      // Released and hunting (not at home, not scattering).
    float cunning = 1.0f;  // 0..1: share of the time it plays its role.
};

// One hunter's orders.
struct ChaseOrder {
    Goal goal;
    int aim = -1;           // The node it heads for (-1 = the player itself).
    const char* role = "";  // "chase", "ambush", "cut off", "guard", "close", "plain"
};

// Every hunter's goal this tick (same order as `hunters`; hunters not out get an empty goal).
std::vector<ChaseOrder> plan_chase(const ChaseMap& map, const ChaseView& view,
                                   const std::vector<ChaseHunter>& hunters);

}  // namespace coin_rush
