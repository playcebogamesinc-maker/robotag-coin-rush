#pragma once

// The four hunters (docs/hunters.md): names, when each leaves home and whether it scatters or
// hunts, speeds and what counts as a catch. Their brains (routes and roles) are in chase.hpp.
// Pure logic, no scene.


#include <array>
#include <cstdint>
#include <optional>
#include <string>


namespace coin_rush {

// kHunters order (maze.hpp).
enum class Hunter { Blinky, Pinky, Inky, Clyde };
const char* hunter_name(Hunter hunter);  // "Blinky", ... (the robot entity's name).
std::optional<Hunter> hunter_from_name(const std::string& name);

// A "tile" of the design's distances, in metres (the layout grid, docs/maze.md).
inline constexpr float kTile = 3.0f;

struct HunterRules {
    int first_release_ticks = 60;  // Blinky leaves home 1 s after the run starts...
    int release_gap_ticks = 120;   // ...and the others follow 2 s apart.
    int scatter_ticks = 0;         // After release: heading for its own corner (none: hunt at once).
};

// Hunter speed per level as a share of the player's top speed (level 1 well below, level 5
// around the player's speed).
inline constexpr std::array<float, 5> kHunterSpeed = {0.6f, 0.7f, 0.8f, 0.9f, 1.0f};
float hunter_speed(int level, float player_top_speed);  // m/s; level 1..5 (clamped).

enum class HunterMode { Home, Scatter, Chase };
const char* mode_name(HunterMode mode);
// The mode of hunter `hunter`, `ticks` after the run started (ticks keep counting across
// levels: the release happens once per run).
HunterMode hunter_mode(Hunter hunter, int64_t ticks, const HunterRules& rules = {});

// A contact between robots `a` and `b` (entity names) is a catch: one is the player, the other
// a hunter.
bool is_catch(const std::string& a, const std::string& b, const std::string& player);

}  // namespace coin_rush
