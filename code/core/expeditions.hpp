#pragma once

// The expeditions of a location (milestone E4, docs/expedition.md "Expeditions"): data in the
// scene (`Expedition` components, layer "expeditions"), read when a run starts. Each says which
// hunters run, in which order they leave home, how fast they drive and how long they scatter.
// Pure data and rules: the Run system (coin_rush.cpp) drives the robots.

#include <cstdint>
#include <string>
#include <vector>

#include "core/hunters.hpp"
#include "scene/scene.hpp"

namespace coin_rush {

struct ExpeditionPlan {
    std::string title;
    std::string subtitle;
    std::vector<Hunter> hunters;  // In release order; the others stay parked at home.
    float hunter_speed = 0.6f;    // Share of the player's top speed.
    int64_t first_release_ticks = 60;
    int64_t release_gap_ticks = 120;
    int64_t scatter_ticks = 0;
    float cunning = 1.0f;  // 0..1: share of the time hunters play their roles (chase.hpp).

    bool runs(Hunter hunter) const;
    // When `hunter` leaves home (ticks after the countdown); -1 = it doesn't run.
    int64_t release_tick(Hunter hunter) const;
    // Its mode `ticks` after the countdown (Home before its release and when it doesn't run).
    HunterMode mode(Hunter hunter, int64_t ticks) const;
};

// The scene's expeditions by `order` (ties: scene order). A scene without any gets one with all
// four hunters and the default timing (the old chase). Unknown hunter names are skipped and
// listed in `problems`.
std::vector<ExpeditionPlan> load_expeditions(const scene::Scene& scene,
                                             std::vector<std::string>* problems = nullptr);

}  // namespace coin_rush
