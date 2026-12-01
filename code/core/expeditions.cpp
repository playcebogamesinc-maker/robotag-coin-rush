#include "core/expeditions.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "scene/module_component.hpp"
#include "schema/coin_rush.gen.hpp"

namespace coin_rush {

namespace {

int64_t to_ticks(float seconds) {
    return static_cast<int64_t>(std::lround(std::max(0.0f, seconds) * 60.0f));
}

}  // namespace

bool ExpeditionPlan::runs(Hunter hunter) const {
    return std::find(hunters.begin(), hunters.end(), hunter) != hunters.end();
}

int64_t ExpeditionPlan::release_tick(Hunter hunter) const {
    const auto it = std::find(hunters.begin(), hunters.end(), hunter);
    if (it == hunters.end()) return -1;
    return first_release_ticks + static_cast<int64_t>(it - hunters.begin()) * release_gap_ticks;
}

HunterMode ExpeditionPlan::mode(Hunter hunter, int64_t ticks) const {
    const int64_t release = release_tick(hunter);
    if (release < 0 || ticks < release) return HunterMode::Home;
    if (ticks < release + scatter_ticks) return HunterMode::Scatter;
    return HunterMode::Chase;
}

std::vector<ExpeditionPlan> load_expeditions(const scene::Scene& scene,
                                             std::vector<std::string>* problems) {
    struct Found {
        int order;
        ExpeditionPlan plan;
    };
    std::vector<Found> found;
    for (const scene::Entity& e : scene.entities) {
        for (const auto& box : e.module_components) {
            const Expedition* x = scene::module_component_as<Expedition>(*box);
            if (!x) continue;
            ExpeditionPlan plan;
            plan.title = x->title;
            plan.subtitle = x->subtitle;
            plan.hunter_speed = x->hunter_speed;
            plan.first_release_ticks = to_ticks(x->first_release);
            plan.release_gap_ticks = to_ticks(x->release_gap);
            plan.scatter_ticks = to_ticks(x->scatter);
            plan.cunning = std::clamp(x->cunning, 0.0f, 1.0f);
            std::istringstream names(x->hunters);
            for (std::string name; names >> name;) {
                const std::optional<Hunter> h = hunter_from_name(name);
                if (!h) {
                    if (problems) {
                        problems->push_back("expedition \"" + x->title + "\": no hunter \"" +
                                            name + "\" (Blinky, Pinky, Inky, Clyde)");
                    }
                } else if (!plan.runs(*h)) {
                    plan.hunters.push_back(*h);
                }
            }
            found.push_back({x->order, std::move(plan)});
        }
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const Found& a, const Found& b) { return a.order < b.order; });
    std::vector<ExpeditionPlan> out;
    for (Found& f : found) out.push_back(std::move(f.plan));
    if (out.empty()) {
        // No expeditions in the scene: the old chase, all four with the default rules.
        const HunterRules rules;
        ExpeditionPlan all;
        all.title = "Expedition";
        all.hunters = {Hunter::Blinky, Hunter::Pinky, Hunter::Inky, Hunter::Clyde};
        all.hunter_speed = kHunterSpeed[0];
        all.first_release_ticks = rules.first_release_ticks;
        all.release_gap_ticks = rules.release_gap_ticks;
        all.scatter_ticks = rules.scatter_ticks;
        out.push_back(std::move(all));
    }
    return out;
}

}  // namespace coin_rush
