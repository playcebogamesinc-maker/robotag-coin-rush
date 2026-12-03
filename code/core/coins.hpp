#pragma once

// Platforms and levels (docs/gameplay.md "Coins, levels and scoring", docs/platforms.md): the
// coins became platform buttons (Vlad, Dec 1 2026). Platforms line every rail of the maze at
// even spacing, the player lights them up by driving over them, and once all are lit they go
// dark and the next level (round) starts, where they light up in a new colour and are worth
// twice as much. Clearing level 5 wins the run. The code keeps the coin names ("coin" = one
// platform spot). No scene or graphics here: the run (coin_rush.cpp) puts the platforms in the
// scene and feeds the player's position in.

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "rails/core/rail_graph.hpp"

namespace coin_rush {

// Metres between platforms along a rail in coin_spots (each rail gets a whole number of them, as
// close to this as fits). The game uses the platforms placed in the editor
// (tools/platform_layout.py lays them out with the same rule and spacing; Vlad, Dec 1 2026).
inline constexpr float kCoinSpacing = 2.5f;
// Platforms sit on the track where the wheel rides (rails::ride_height): their origin is the
// groove floor (tools/platform.py).
inline constexpr float kCoinHeight = 0.0f;
// Platforms stay this far past the end of a junction's curves (the node's junction_radius: a
// 90 degree turn leaves each arm that far from the node), so none sits on a junction or its
// entrance (Vlad, Dec 1 2026): half a platform (0.3 m) + a small gap.
inline constexpr float kJunctionGap = 0.5f;
// A platform lights up when the player robot is this close to its middle (on the ground plane).
inline constexpr float kPickupRadius = 1.0f;
// The platforms' glow while off (content/materials/, tools/platform.py).
inline constexpr const char* kPlatformOff = "materials/platform_off.material.json";

struct Level {
    int points;            // Per coin.
    const char* colour;    // As the design names it.
    const char* material;  // The lit platforms' glow material (content/).
    const char* effect;    // Played where a platform lights up (content/fx/<effect>.fx.json).
    float light[3];        // Linear RGB of the light the lit platforms and the ceiling cast.
};

// The five levels of a run, in order.
inline constexpr std::array<Level, 5> kLevels = {{
    {1, "yellow", "materials/platform_yellow.material.json", "platform_yellow", {1.0f, 0.78f, 0.22f}},
    {2, "green", "materials/platform_green.material.json", "platform_green", {0.3f, 1.0f, 0.45f}},
    {4, "blue", "materials/platform_blue.material.json", "platform_blue", {0.3f, 0.55f, 1.0f}},
    {8, "red", "materials/platform_red.material.json", "platform_red", {1.0f, 0.32f, 0.16f}},
    {16, "violet", "materials/platform_violet.material.json", "platform_violet", {0.78f, 0.4f, 1.0f}},
}};

// The ceiling lamp strips (tools/environment.py, docs/environment.md): the entities whose mesh
// is in this folder glow in the round's colour, like the platforms (Vlad, Dec 1 2026).
inline constexpr const char* kCeilingLightsFolder = "models/env/ceiling_lights/";
// The strips' material for a level: materials/env/ceiling_light_<colour>.material.json.
inline std::string ceiling_material(const Level& level) {
    return std::string("materials/env/ceiling_light_") + level.colour + ".material.json";
}

// Where a platform sits: `s` metres along rail `rail`, at `position` (world, on the rail),
// facing along the rail (`forward`, the direction of travel).
struct CoinSpot {
    std::string rail;
    float s = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
};

// Every coin of a maze: along each rail (not the corner rails inside junctions), on the plain
// segment between its junctions' curves, in rail order.
float end_clearance(const rails::RailGraph& graph, const std::string& node_id);
std::vector<CoinSpot> coin_spots(const rails::RailGraph& graph, float ride_height = 0.0f,
                                 float spacing = kCoinSpacing);

// The coins of one run: which are still out, the level and the score.
class CoinBoard {
public:
    explicit CoinBoard(std::vector<CoinSpot> spots);

    struct Pickup {
        std::vector<int> taken;  // Coins picked up by this move (indices into spots()).
        int points = 0;          // What they were worth.
        bool level_cleared = false;  // The last coin of a level went: the next level started
                                     // (all coins back) or, after level 5, the run is won.
    };
    // The player robot is at `position`: picks up every coin in reach. Does nothing once won.
    Pickup collect(const glm::vec3& position);

    const std::vector<CoinSpot>& spots() const { return spots_; }
    bool out(int coin) const { return out_[static_cast<size_t>(coin)]; }
    int left() const { return left_; }
    int level() const { return level_; }  // 1..5.
    const Level& level_info() const { return kLevels[static_cast<size_t>(level_ - 1)]; }
    int score() const { return score_; }
    bool won() const { return won_; }

private:
    std::vector<CoinSpot> spots_;
    std::vector<bool> out_;
    int left_ = 0;
    int level_ = 1;
    int score_ = 0;
    bool won_ = false;
};

}  // namespace coin_rush
