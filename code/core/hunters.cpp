#include "core/hunters.hpp"

#include <algorithm>

namespace coin_rush {

namespace {

constexpr std::array<const char*, 4> kNames = {"Blinky", "Pinky", "Inky", "Clyde"};

}  // namespace

const char* hunter_name(Hunter hunter) {
    return kNames[static_cast<size_t>(hunter)];
}

std::optional<Hunter> hunter_from_name(const std::string& name) {
    for (size_t i = 0; i < kNames.size(); ++i) {
        if (name == kNames[i]) return static_cast<Hunter>(i);
    }
    return std::nullopt;
}

float hunter_speed(int level, float player_top_speed) {
    const int i = std::clamp(level, 1, static_cast<int>(kHunterSpeed.size())) - 1;
    return kHunterSpeed[static_cast<size_t>(i)] * player_top_speed;
}

const char* mode_name(HunterMode mode) {
    switch (mode) {
        case HunterMode::Home: return "home";
        case HunterMode::Scatter: return "scatter";
        case HunterMode::Chase: return "chase";
    }
    return "?";
}

HunterMode hunter_mode(Hunter hunter, int64_t ticks, const HunterRules& rules) {
    const int64_t release =
        rules.first_release_ticks + static_cast<int64_t>(hunter) * rules.release_gap_ticks;
    if (ticks < release) return HunterMode::Home;
    if (ticks < release + rules.scatter_ticks) return HunterMode::Scatter;
    return HunterMode::Chase;
}

bool is_catch(const std::string& a, const std::string& b, const std::string& player) {
    return (a == player && hunter_from_name(b)) || (b == player && hunter_from_name(a));
}

}  // namespace coin_rush
