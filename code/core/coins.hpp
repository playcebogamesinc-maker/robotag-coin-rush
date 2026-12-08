#pragma once

// The coins of a race (docs/gameplay.md "Coins", docs/coins.md): coins line every rail of the
// maze at even spacing; you and the bot drive through them, whoever reaches a coin first takes
// it and it is gone. When the last coin is taken the race is over: more coins wins (Vlad,
// Dec 8 2026). No scene or graphics here: the run (coin_rush.cpp) puts the coins in the scene
// and feeds the robots' positions in.

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "rails/core/rail_graph.hpp"

namespace coin_rush {

// Metres between coins along a rail in coin_spots (each rail gets a whole number of them, as
// close to this as fits). The game uses the coins placed in the editor (tools/coin_layout.py
// lays them out with the same rule and spacing).
inline constexpr float kCoinSpacing = 2.5f;
// Coins hover this far above the track where the wheel rides (rails::ride_height).
inline constexpr float kCoinHeight = 0.5f;
// Coins stay this far past the end of a junction's curves (the node's junction_radius: a
// 90 degree turn leaves each arm that far from the node), so none sits on a junction or its
// entrance.
inline constexpr float kJunctionGap = 0.5f;
// A robot takes a coin when it is this close to the coin's middle (on the ground plane).
inline constexpr float kPickupRadius = 1.0f;
// ... and no more than this far above or below it (rails cross over each other).
inline constexpr float kPickupHeight = 1.5f;

// Where a coin sits: `s` metres along rail `rail`, at `position` (world, over the rail),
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

// The coins of one race: which are still out.
class CoinBoard {
public:
    explicit CoinBoard(std::vector<CoinSpot> spots);

    // A robot is at `position`: takes every coin still out within reach; returns them
    // (indices into spots()).
    std::vector<int> collect(const glm::vec3& position);

    const std::vector<CoinSpot>& spots() const { return spots_; }
    const std::vector<bool>& out_flags() const { return out_; }
    bool out(int coin) const { return out_[static_cast<size_t>(coin)]; }
    int total() const { return static_cast<int>(spots_.size()); }
    int left() const { return left_; }
    bool done() const { return !spots_.empty() && left_ == 0; }  // The race is over.

private:
    std::vector<CoinSpot> spots_;
    std::vector<bool> out_;
    int left_ = 0;
};

// Who won a finished race: you, with more coins than the bot (an odd number of coins can't
// tie; a tie counts as a loss).
inline bool you_win(int your_coins, int bot_coins) {
    return your_coins > bot_coins;
}

}  // namespace coin_rush
