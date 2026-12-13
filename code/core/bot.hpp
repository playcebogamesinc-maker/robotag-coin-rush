#pragma once

// The bot opponent's brain (docs/gameplay.md "The bot"): a robot that races you for the coins.
// It decides only at intersections (the engine asks its driver there, robots::set_driver) and
// never stops or turns back mid-rail, like the hunters before it. At each intersection it looks
// a few legs ahead along the rails and takes the exit with the most coins still out, nearer
// coins counting more, and coins you are closer to counting less (you will likely get them
// first). With nothing worth having in sight it heads for the nearest coin still out.
// Pure logic, no scene: the run (coin_rush.cpp) feeds the coins and your position in.

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "core/coins.hpp"
#include "robots/core/robot_motion.hpp"

namespace coin_rush {

// The next intersection along the rails leaving `node` by `port` (through two-port nodes), and
// the port it is reached by. node -1 = no rail there.
struct Stop {
    int node = -1;
    int entry = -1;
};
Stop next_stop(const robots::RailMap& map, int node, int port);

// Where a rider will next be asked for a way: the intersection it is parked on, else the next
// one ahead (through corners).
Stop decision_point(const robots::RailMap& map, const robots::Rider& rider);

// One leg: from an intersection out by a port to the next intersection, with the plain rails
// (not junction curves) driven on the way and its length in metres.
struct Leg {
    Stop to;
    float length = 0.0f;
    std::vector<std::string> rails;  // Track ids (RailMap::Track::id = the rail edge's id).
    std::vector<int> corners;        // The two-port nodes (corners) driven through on the way.
};
Leg walk_leg(const robots::RailMap& map, int node, int port);

// Which coins lie on which rail (by track id): each coin on the plain rail nearest to it.
class CoinRoutes {
public:
    CoinRoutes(const robots::RailMap& map, const std::vector<CoinSpot>& spots);
    // Coins on a rail (indices into the spots), empty for none.
    const std::vector<int>& coins_on(const std::string& rail) const;
    const std::vector<CoinSpot>& spots() const { return spots_; }

private:
    std::vector<CoinSpot> spots_;
    std::unordered_map<std::string, std::vector<int>> by_rail_;
};

struct BotRules {
    int depth = 4;            // Legs looked ahead.
    float horizon = 30.0f;    // A coin this many metres away along the rails counts e^-1.
    float contested = 0.35f;  // A coin you are nearer to counts this much...
    float your_edge = 0.8f;   // ...when your straight-line distance < this x the bot's route.
};

// Where you stand still (parked at an intersection, or stopped on a rail): the bot would only
// bounce off you there, again and again. A leg into that place is worth only the coins on the
// way to you (it takes them and bounces back), never what lies beyond you; with nothing on it,
// any other way wins.
struct Blocked {
    int node = -1;     // The node you are parked on (-1 = none).
    std::string rail;  // The rail you stopped on ("" = none).
    bool any() const { return node >= 0 || !rail.empty(); }
};
// True when driving `leg` would run into the blocked place.
bool leg_blocked(const Leg& leg, const Blocked& blocked);

// The bot's swipe arriving at intersection `node` by `entry`: among the exits up / left / right
// (never back) the one whose look-ahead holds the most coin value; ties go up, then left, then
// right. `out[i]` = coin i still out. Exits into `blocked` count only up to you.
// nullopt = no exit at all.
std::optional<robots::Swipe> choose_bot_swipe(const robots::RailMap& map, const CoinRoutes& routes,
                                              int node, int entry, const std::vector<bool>& out,
                                              const glm::vec3& you, const BotRules& rules = {},
                                              const Blocked& blocked = {});

// Its speed: a share of your top speed (docs/gameplay.md "The bot": a little slower than you,
// but it never makes a routing mistake).
inline constexpr float kBotSpeedShare = 0.92f;

}  // namespace coin_rush
