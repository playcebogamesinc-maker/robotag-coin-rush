#include "core/coin_rush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/artifacts.hpp"
#include "core/chase.hpp"
#include "core/collection.hpp"
#include "core/expeditions.hpp"
#include "core/hunters.hpp"
#include "core/markers.hpp"
#include "core/maze.hpp"
#include "crash/crash.hpp"
#include "perf/perf.hpp"
#include "robots/core/robots_module.hpp"
#include "runtime/session.hpp"
#include "scene/module_component.hpp"
#include "schema/coin_rush.gen.hpp"

namespace coin_rush {

namespace {

template <class T>
const T* find_component(const scene::Entity& e) {
    for (const auto& box : e.module_components) {
        if (const T* c = scene::module_component_as<T>(*box)) return c;
    }
    return nullptr;
}

// The collection (code/core/collection.hpp): the artifacts escaped with. Kept while the app runs
// (Play Again, the editor's Play / Stop); saving it across launches waits for the engine's save
// data (engine request #6, docs/engine-requests/save-data.md): then load it with
// Collection::from_text at start and save to_text() when it grows.
Collection g_collection;
// Where each artifact stands (pedestal node -> MazeSpot.item) after swaps in earlier runs; kept
// like the collection (saved with it once engine request #6 lands). Empty = the scene's layout.
std::map<std::string, std::string> g_layout;

// The run flow (milestone 5, docs/run-flow.md): the start screen, a 3-2-1 countdown with
// everything frozen, play, pause, and the results screen with Play Again.
enum class Phase { Menu, Countdown, Playing, Paused, Over };

const char* phase_name(Phase phase) {
    switch (phase) {
        case Phase::Menu:
            return "menu";
        case Phase::Countdown:
            return "countdown";
        case Phase::Playing:
            return "playing";
        case Phase::Paused:
            return "paused";
        case Phase::Over:
            return "over";
    }
    return "menu";
}

constexpr int64_t kCountdownTicks = 3 * 60;  // 3-2-1, one second each.
// The way of the player's queued premove ("left early" -> "left"; "" = none).
std::string plan_way(const std::string& plan) {
    const size_t space = plan.find(' ');
    return space == std::string::npos ? plan : plan.substr(0, space);
}

// The wall boxes of the maze (tools/maze_layout.py: "Wall NNN" entities, a Transform only: the
// rock between corridors as boxes, not rotated), on the ground plane: what hides a hunter from
// the camera.
std::vector<WallRect> wall_rects(const scene::Scene& scene) {
    std::vector<WallRect> walls;
    for (const scene::Entity& e : scene.entities) {
        if (e.name.rfind("Wall ", 0) != 0) continue;
        const glm::vec3 c = e.transform.position, h = glm::abs(e.transform.scale);
        walls.push_back({c.x - h.x, c.z - h.z, c.x + h.x, c.z + h.z});
    }
    return walls;
}

std::string number(float v, int decimals = 1) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, static_cast<double>(v));
    return buf;
}

// The way a robot faces on the ground (x, z): its local -z turned by its yaw (the maze is flat).
glm::vec2 ground_heading(const scene::Entity& robot) {
    const float yaw = glm::radians(robot.transform.rotation.y);
    return glm::vec2(-std::sin(yaw), -std::cos(yaw));
}

// The artifacts (milestone E2, docs/artifacts.md; made by tools/artifacts.py): per pedestal
// "Artifact <item>" (the model, spinning on its pedestal) and "Artifact Glow <item>" (its
// rarity glow, a LightShaft). Revealed fakes turn to this dull material.
constexpr const char* kFakeMaterial = "materials/artifact_fake.material.json";
// "A fake!" stays on screen this long.
constexpr int64_t kNoticeTicks = 150;

// The run log: a dead end counts as entered this close to its end (the player parks 0.7 m
// short of the buffer; the pedestals stand behind it).
constexpr float kDeadEndReach = 2.0f;

// Hunter markers are sent every this many ticks (30 a second).
constexpr int64_t kMarkTicks = 2;
// Hunters farther than this along the rails are left out of the markers (the UI shows badges
// within 42 m and fades them out beyond: by here they are gone).
constexpr float kMarkSendRadius = 50.0f;
// The hunters plan again at least this often (ticks), else only when something changed.
constexpr int64_t kReplanTicks = 6;
// The danger glow pulses: on / off every this many ticks.
constexpr int64_t kPulseTicks = 20;

// Coin Rush's expedition run (docs/expedition.md, docs/run-flow.md): the maze, the artifacts
// (docs/artifacts.md), the hunters (docs/hunters.md) and their markers (docs/markers.md); no
// coins since E3 (Vlad, Dec 1 2026). The session opens on the start screen with everything held.
// Play (or Play Again) starts the chosen expedition (code/core/expeditions.hpp: which hunters
// run, how fast, when): it resets the artifacts and the hunters, parks the player at the
// entrance and counts 3-2-1; then each of the expedition's hunters waits at home until its
// release, then hunts in its role (chase.hpp: chaser, ambusher, cutter, guard); the others
// stay parked at home, without badges, and can't catch. Parking at an exit escapes ("Escaped": the artifact joins the
// collection); empty-handed it asks first. A touch from a hunter ends the run as "Lost": the
// artifact is gone. Everything then stands still and the results show the outcome.
class Run : public runtime::Instance {
public:
    Run(scene::Scene& scene, std::optional<Maze> maze) : maze_(std::move(maze)) {
        std::vector<std::string> problems;
        expeditions_ = load_expeditions(scene, &problems);
        for (const std::string& p : problems) std::fprintf(stderr, "coin_rush: %s\n", p.c_str());
        for (const scene::Entity& e : scene.entities) {
            const robots::Robot* robot = find_component<robots::Robot>(e);
            if (!robot) continue;
            if (robot->player && player_.empty()) {
                player_ = e.id;
                player_name_ = e.name;
                player_speed_ = robot->top_speed;
                player_pos_ = e.transform.position;
            }
            if (robot->player) continue;
            if (std::optional<Hunter> which = hunter_from_name(e.name)) {
                hunters_.push_back({e.id, *which, e.transform.position, robot->start_port});
            }
        }
        if (maze_) {
            start_hunters();
            paths_.emplace(maze_->graph);
            for (const std::string& id : rails::dead_end_nodes(maze_->graph)) {
                const bool door = id == maze_->entrance ||
                                  std::find(maze_->exits.begin(), maze_->exits.end(), id) !=
                                      maze_->exits.end();
                if (const rails::Node* n = maze_->graph.find_node(id); n && !door) {
                    dead_ends_.push_back({id, n->data.position});
                }
            }
            walls_ = wall_rects(scene);
            find_artifacts(scene);
        }
        robots::set_held("", true);  // The start screen: nothing moves until Play.
        spin_artifacts(scene, true);
        publish();
    }

    void tick(scene::Scene& scene, float /*dt*/) override {
        RT_PERF_ZONE("coin_rush");  // Inside the frame's "game" zone (overlay, rt render --perf).
        ++clock_;
        if (!maze_ || player_.empty()) return;
        if (phase_ == Phase::Countdown) {
            if (--countdown_ <= 0) go();
            publish();
            return;
        }
        if (phase_ != Phase::Playing) return;
        if (check_catch()) {
            end_run(scene, false);
            return;
        }
        const scene::Entity* player = scene.find(player_);
        if (!player) return;
        steer_hunters(scene, player->transform.position);
        if (ticks_ % kMarkTicks == 0) publish_marks(scene, *player);
        const robots::RailRider* rider = find_component<robots::RailRider>(*player);
        std::string plan = rider ? plan_way(rider->plan) : "";
        bool changed = plan != plan_;
        plan_ = std::move(plan);
        changed = update_artifacts(scene, rider) || changed;
        note_dead_end(player->transform.position);
        // Parked at an exit: with an artifact the expedition escapes at once; empty-handed the
        // HUD asks first ("escape" request), so a wrong turn doesn't end the run.
        const bool exit_here = at_exit(rider);
        if (exit_here && pedestals_ && pedestals_->carrying()) {
            end_run(scene, true);
            return;
        }
        if (exit_here != exit_offer_) {
            exit_offer_ = exit_here;
            changed = true;
        }
        if (changed) publish();
    }

    // The UI's buttons: "play" (start screen: {"expedition": N} picks the Nth expedition, 1 =
    // first; results / pause: the same one again), "pause", "resume", "menu", "take" (the
    // artifact the player is parked at), "swap" (the same: Swap when one is carried), "escape" (leave by the exit empty-handed).
    void ui_request(scene::Scene& scene, const std::string& name,
                    const std::string& json) override {
        if ((name == "take" || name == "swap") && phase_ == Phase::Playing) {
            take_artifact(scene);
        } else if (name == "escape" && phase_ == Phase::Playing && exit_offer_) {
            end_run(scene, true);
        } else if (name == "play" &&
            (phase_ == Phase::Menu || phase_ == Phase::Over || phase_ == Phase::Paused)) {
            new_run(scene, chosen_expedition(json));
        } else if (name == "pause" && phase_ == Phase::Playing) {
            pause(scene);
        } else if (name == "resume" && phase_ == Phase::Paused) {
            resume(scene);
        } else if (name == "menu" && (phase_ == Phase::Over || phase_ == Phase::Paused)) {
            phase_ = Phase::Menu;
            robots::set_held("", true);
            spin_artifacts(scene, true);
            publish();
        }
    }

    // Desktop shortcuts: Space / Enter = Play (Again), Escape / P = pause and resume, T = Take.
    void key(scene::Scene& scene, const runtime::KeyEvent& event) override {
        if (event.key == "T" && phase_ == Phase::Playing) {
            take_artifact(scene);
        } else if (event.key == "Space" || event.key == "Return") {
            if (phase_ == Phase::Menu || phase_ == Phase::Over) new_run(scene, expedition_);
        } else if (event.key == "Escape" || event.key == "P") {
            if (phase_ == Phase::Playing) {
                pause(scene);
            } else if (phase_ == Phase::Paused) {
                resume(scene);
            }
        }
    }

private:
    // An artifact's model and glow as the scene has them ("Artifact <item>", "Artifact Glow
    // <item>"), and each pedestal's spot (where its scene artifact and glow stand). Artifacts
    // move between pedestals with swaps, so a model goes to the spot of the pedestal holding it.
    struct ArtifactLook {
        std::string id;    // "" = not in the scene.
        std::string glow;  // "" = none.
        scene::Transform transform;
        std::optional<scene::Mesh> mesh;
        std::optional<scene::Spin> spin;
        std::optional<scene::LightShaft> shaft;
    };
    struct Spot {
        glm::vec3 model{0.0f};
        glm::vec3 glow{0.0f};
    };

    // The models and glows by item, the spots by pedestal (from the scene, where pedestal i
    // shows its MazeSpot item), and the rules with the layout kept from earlier runs.
    void find_artifacts(scene::Scene& scene) {
        spots_.assign(maze_->pedestals.size(), Spot{});
        for (size_t i = 0; i < maze_->pedestals.size(); ++i) {
            const std::string& item = maze_->pedestals[i].item;
            ArtifactLook& look = looks_[item];
            for (const scene::Entity& e : scene.entities) {
                if (e.name == "Artifact " + item) {
                    look.id = e.id;
                    look.transform = e.transform;
                    look.mesh = e.mesh;
                    look.spin = e.spin;
                    spots_[i].model = e.transform.position;
                } else if (e.name == "Artifact Glow " + item) {
                    look.glow = e.id;
                    look.shaft = e.light_shaft;
                    spots_[i].glow = e.transform.position;
                }
            }
        }
        std::vector<Pedestal> layout = maze_->pedestals;
        for (Pedestal& p : layout) {
            if (const auto it = g_layout.find(p.node); it != g_layout.end()) p.item = it->second;
        }
        pedestals_.emplace(std::move(layout));
    }

    // Shows pedestal i's artifact on its spot (glowing, turning) or hides it (taken / carried).
    void show_artifact(scene::Scene& scene, const std::string& item, int pedestal, bool shown) {
        const auto it = looks_.find(item);
        if (it == looks_.end()) return;
        const ArtifactLook& a = it->second;
        if (scene::Entity* e = scene.find(a.id)) {
            e->parent.clear();
            e->transform = a.transform;
            if (pedestal >= 0) e->transform.position = spots_[static_cast<size_t>(pedestal)].model;
            e->mesh = shown ? a.mesh : std::nullopt;
            e->spin = shown ? a.spin : std::nullopt;
        }
        if (scene::Entity* g = scene.find(a.glow)) {
            if (pedestal >= 0) g->transform.position = spots_[static_cast<size_t>(pedestal)].glow;
            g->light_shaft = shown ? a.shaft : std::nullopt;
        }
    }

    // A new run: the last run's swaps become the layout (kept for later runs and expeditions),
    // every artifact on its pedestal, glowing, no fake revealed.
    void reset_artifacts(scene::Scene& scene) {
        if (!pedestals_) return;
        pedestals_->reset();
        for (int i = 0; i < pedestals_->size(); ++i) {
            g_layout[pedestals_->pedestal(i).node] = pedestals_->item_id(i);
            show_artifact(scene, pedestals_->item_id(i), i, true);
        }
        offer_ = -1;
        swap_ = false;
        notice_ = -1;
    }

    // The player parked on a pedestal: a fake is revealed (dull, no glow, "A fake!"), a real
    // artifact offers the Take button, or Swap while carrying one. true = the UI model changed.
    bool update_artifacts(scene::Scene& scene, const robots::RailRider* rider) {
        if (!pedestals_) return false;
        bool changed = false;
        const bool parked = rider && rider->rail.empty();
        const Pedestals::Stop stop = pedestals_->stop(rider ? rider->node : "", parked);
        if (stop.revealed) {
            ++fakes_found_;
            const auto it = looks_.find(pedestals_->item_id(stop.pedestal));
            if (it != looks_.end()) {
                if (scene::Entity* e = scene.find(it->second.id)) {
                    if (e->mesh) e->mesh->material = kFakeMaterial;
                    e->spin.reset();
                }
                if (scene::Entity* g = scene.find(it->second.glow)) g->light_shaft.reset();
            }
            notice_ = stop.pedestal;
            notice_ticks_ = kNoticeTicks;
            crash::breadcrumb("fake revealed: " + pedestals_->item_id(stop.pedestal));
            changed = true;
        }
        if (notice_ >= 0 && --notice_ticks_ <= 0) {
            notice_ = -1;
            changed = true;
        }
        const int offer = stop.offer || stop.swap ? stop.pedestal : -1;
        if (offer != offer_ || stop.swap != swap_) {
            offer_ = offer;
            swap_ = stop.swap;
            changed = true;
        }
        return changed;
    }

    // Take, or Swap while carrying one: the artifact leaves its pedestal (hidden: the HUD slot
    // shows what is carried, not the robot); a swapped one appears on that pedestal instead.
    void take_artifact(scene::Scene& scene) {
        if (!pedestals_) return;
        const scene::Entity* player = scene.find(player_);
        const robots::RailRider* rider = player ? find_component<robots::RailRider>(*player) : nullptr;
        if (!rider) return;
        const bool parked = rider->rail.empty();
        const int i = pedestals_->find(rider->node);
        if (pedestals_->carrying()) {
            const std::string old = pedestals_->carried_id();
            if (!pedestals_->swap(rider->node, parked)) return;
            show_artifact(scene, old, i, true);
            crash::breadcrumb("swapped " + old + " for " + pedestals_->carried_id());
        } else {
            if (!pedestals_->take(rider->node, parked)) return;
            crash::breadcrumb("took " + pedestals_->carried_id());
        }
        show_artifact(scene, pedestals_->carried_id(), -1, false);
        runtime::play_effect("coin_pickup", "", player->transform.position);
        offer_ = -1;
        swap_ = false;
        publish();
    }

    // The run model's artifact fields: what the Take / Swap button offers (`offer`,
    // `offer_rarity`), `swap` (Swap instead of Take: one is carried), the carried one
    // (`carried`, `carried_rarity`, `carried_icon`: content/ui/icons/artifact_<icon>.png) and
    // `fake` (the "A fake!" notice: what it imitated, "" = none).
    std::string artifact_fields() const {
        std::string offer, offer_rarity, carried, carried_rarity, carried_icon, fake;
        if (pedestals_ && offer_ >= 0) {
            const Item& item = pedestals_->item(offer_);
            offer = item.looks->name;
            offer_rarity = rarity_id(item.rarity);
        }
        if (pedestals_ && pedestals_->carrying()) {
            const Item& item = pedestals_->carried_item();
            carried = item.looks->name;
            carried_rarity = rarity_id(item.rarity);
            carried_icon = item.looks->id;
        }
        if (pedestals_ && notice_ >= 0) fake = pedestals_->item(notice_).looks->name;
        const auto text = [](const char* key, const std::string& v) {
            return ",\"" + std::string(key) + "\":\"" + v + "\"";
        };
        return text("offer", offer) + text("offer_rarity", offer_rarity) +
               ",\"swap\":" + (swap_ ? "true" : "false") + text("carried", carried) +
               text("carried_rarity", carried_rarity) + text("carried_icon", carried_icon) +
               text("fake", fake);
    }

    struct HunterBot {
        std::string id;  // Entity id.
        Hunter which;
        glm::vec3 home{0.0f};  // Its home corner (where it starts).
        int home_port = 0;     // Robot.start_port: parked at home as if arrived by it.
        bool active = false;  // It runs in this expedition (else parked at home all run).
        bool released = false;
    };
    // The hunters' brains (code/core/chase.hpp): the railway's routes and each hunter's goal
    // (HunterBot order), set every tick by steer_hunters and read by its driver.
    struct Brains {
        explicit Brains(const rails::RailGraph& graph) : map(graph) {}
        ChaseMap map;
        std::vector<Goal> goals;
    };

    // Give each hunter its brain as the robot's driver: at each intersection, the exit with the
    // shortest way to its goal, chosen just before the intersection (kDecideAhead).
    void start_hunters() {
        if (!maze_) return;
        brains_ = std::make_shared<Brains>(maze_->graph);
        brains_->goals.resize(hunters_.size());
        for (size_t i = 0; i < hunters_.size(); ++i) {
            const std::shared_ptr<const Brains> brains = brains_;
            robots::set_driver(hunters_[i].id,
                               [brains, i](const robots::DriveRequest& r)
                                   -> std::optional<robots::Swipe> {
                if (!r.rider->parked) {
                    const std::optional<robots::StopAhead> stop =
                        robots::next_stop_ahead(*r.map, *r.rider);
                    if (stop && stop->distance > r.map->line_distance(stop->node, stop->entry) +
                                                     robots::to_units(kDecideAhead)) {
                        return std::nullopt;  // Not yet: decide on fresh positions.
                    }
                }
                const int node = brains->map.node_index(
                    r.map->nodes()[static_cast<size_t>(r.node)].node->id);
                return brains->map.choose(node, r.entry, brains->goals[i]);
            });
        }
        set_hunter_speed();
    }

    // The expedition's hunter speed (a share of the player's top speed).
    void set_hunter_speed() {
        const float speed = plan().hunter_speed * player_speed_;
        for (const HunterBot& h : hunters_) robots::set_top_speed(h.id, speed);
    }

    const ExpeditionPlan& plan() const { return expeditions_[expedition_]; }

    // The expedition a "play" request asks for ({"expedition": N}, 1 = first), else the last one.
    size_t chosen_expedition(const std::string& json) const {
        const std::string key = "\"expedition\":";
        const size_t at = json.find(key);
        if (at == std::string::npos) return expedition_;
        const long n = std::strtol(json.c_str() + at + key.size(), nullptr, 10);
        if (n < 1 || static_cast<size_t>(n) > expeditions_.size()) return expedition_;
        return static_cast<size_t>(n - 1);
    }

    // Artifacts turn on the menu, in play and on the results (not revealed fakes); they stop
    // while paused.
    void spin_artifacts(scene::Scene& scene, bool on) {
        if (!pedestals_) return;
        for (int i = 0; i < pedestals_->size(); ++i) {
            const auto it = looks_.find(pedestals_->item_id(i));
            if (it == looks_.end() || pedestals_->taken(i)) continue;
            scene::Entity* e = scene.find(it->second.id);
            if (!e || !it->second.spin) continue;
            if (on && !pedestals_->revealed(i)) {
                e->spin = it->second.spin;
            } else {
                e->spin.reset();
            }
        }
    }

    // Play / Play Again: expedition `expedition`, the artifacts back, the hunters back home, the
    // player at the entrance (or on a random spawn), then the countdown. Everything is held
    // until "go".
    void new_run(scene::Scene& scene, size_t expedition) {
        if (!maze_) return;
        expedition_ = std::min(expedition, expeditions_.size() - 1);
        spin_artifacts(scene, true);
        reset_artifacts(scene);
        robots::set_held("", true);
        for (HunterBot& h : hunters_) {
            h.active = plan().runs(h.which);
            h.released = false;
            robots::place_robot(h.id, "", h.home_port);
        }
        set_hunter_speed();
        for (float& d : last_distance_) d = -1.0f;
        motion_.clear();
        plan_key_.clear();
        // The spawn's seed: ticks since the session started (how long the player waited on a
        // screen), so it differs between runs but stays the same for the same inputs.
        const auto seed = static_cast<uint32_t>(clock_ * 2654435761u) ^ (++runs_ * 40503u);
        // The expedition starts at the entrance, facing into the maze; older mazes use spawns.
        if (const std::optional<Start> start = entrance_start(*maze_)) {
            spawn_ = start->node;
            robots::place_robot(player_, start->node, start->port);
        } else if (spawn_ = pick_spawn(*maze_, seed); !spawn_.empty()) {
            int ports = 1;
            for (const rails::Node& n : maze_->graph.nodes) {
                if (n.id == spawn_) ports = std::max(1, static_cast<int>(n.ports.size()));
            }
            robots::place_robot(player_, spawn_, static_cast<int>((seed >> 8) % ports));
        }
        ticks_ = 0;
        distance_ = 0.0f;
        fakes_found_ = 0;
        dead_ends_visited_.clear();
        player_pos_ = glm::vec3(1e6f);  // The first step after the countdown isn't driven.
        caught_ = false;
        caught_by_.clear();
        outcome_.clear();
        exit_offer_ = false;
        new_artifact_ = false;
        plan_.clear();
        countdown_ = kCountdownTicks;
        phase_ = Phase::Countdown;
        // Crash reports (engine crash/): what the player was doing before a crash.
        crash::breadcrumb("run " + std::to_string(runs_) + " (" + plan().title + ") started at " +
                          spawn_);
        publish();
    }

    // The countdown is over: the player may drive, the hunters' release clock starts.
    void go() {
        phase_ = Phase::Playing;
        robots::set_held(player_, false);
        last_contact_ = newest_contact();  // Touches from before the run don't count.
    }

    void pause(scene::Scene& scene) {
        phase_ = Phase::Paused;
        robots::set_held("", true);
        spin_artifacts(scene, false);
        publish();
    }

    // Back to play: the player and the hunters already out start again (0.5 s launch).
    void resume(scene::Scene& scene) {
        phase_ = Phase::Playing;
        robots::set_held(player_, false);
        for (const HunterBot& h : hunters_) {
            if (h.released) robots::set_held(h.id, false);
        }
        spin_artifacts(scene, true);
        publish();
    }

    // Escaped or Lost: everything stands still. Escaped adds the carried artifact to the
    // collection ("New!" the first time); Lost loses it (the collection doesn't get it; it is
    // back on a pedestal next run).
    void end_run(scene::Scene& /*scene*/, bool escaped) {
        phase_ = Phase::Over;
        outcome_ = escaped ? "escaped" : "lost";
        crash::breadcrumb((escaped ? std::string("escaped") : "lost: caught by " + caught_by_) +
                          " after " + std::to_string(ticks_ / 60) + " s, " +
                          std::to_string(static_cast<int>(distance_)) + " m, " +
                          std::to_string(dead_ends_visited_.size()) + " dead ends");
        robots::set_held("", true);
        new_artifact_ = false;
        if (escaped) {
            robots::trigger_robot_anim("victory", player_);
            if (pedestals_ && pedestals_->carrying()) {
                new_artifact_ =
                    g_collection.add(std::string(pedestals_->carried_item().looks->id));
            }
        }
        exit_offer_ = false;
        offer_ = -1;
        swap_ = false;
        notice_ = -1;
        plan_.clear();
        publish();
    }

    // The run log (milestone E6, docs/expedition.md "Playtest"): a dead end counts as entered
    // once the player gets within kDeadEndReach of its end (the entrance and exits don't count).
    void note_dead_end(const glm::vec3& at) {
        for (const DeadEnd& d : dead_ends_) {
            if (glm::distance(at, d.position) < kDeadEndReach) dead_ends_visited_.insert(d.node);
        }
    }

    // The player is parked on an exit (a dead end, MazeSpot role "exit").
    bool at_exit(const robots::RailRider* rider) const {
        if (!rider || !rider->rail.empty() || !maze_) return false;
        return std::find(maze_->exits.begin(), maze_->exits.end(), rider->node) !=
               maze_->exits.end();
    }

    // Releases hunters on time and gives each its goal for this tick (chase.hpp: plan_chase).
    void steer_hunters(const scene::Scene& scene, const glm::vec3& player) {
        RT_PERF_ZONE("hunters");
        ++ticks_;
        const glm::vec3 step = player - player_pos_;
        if (glm::dot(step, step) < 4.0f) distance_ += glm::length(step);  // Not a teleport.
        player_pos_ = player;
        if (!brains_) return;
        const ChaseMap& map = brains_->map;
        ChaseView view;
        view.player_speed = player_speed_;
        view.ticks = ticks_;
        view.seed = runs_;
        if (const scene::Entity* e = scene.find(player_)) {
            if (const robots::RailRider* r = find_component<robots::RailRider>(*e)) {
                view.player = map.locate(r->rail, r->node, r->distance, travel_dir(player_, *r));
                const std::string way = plan_way(r->plan);
                const robots::Swipe swipe = way == "left"    ? robots::Swipe::Left
                                            : way == "right" ? robots::Swipe::Right
                                                             : robots::Swipe::Up;
                if (!view.player.parked && (way == "left" || way == "right" || way == "up")) {
                    view.player_exit =
                        map.rails().resolve(view.player.node, view.player.entry, swipe);
                }
            }
        }
        // Where the player is probably heading: an exit with an artifact, else an artifact.
        if (pedestals_ && !pedestals_->carrying()) {
            for (int i = 0; i < pedestals_->size(); ++i) {
                if (pedestals_->taken(i) || pedestals_->revealed(i)) continue;
                view.player_goals.push_back(map.node_index(pedestals_->pedestal(i).node));
            }
        }
        if (view.player_goals.empty()) {
            for (const std::string& x : maze_->exits) view.player_goals.push_back(map.node_index(x));
        }
        std::vector<ChaseHunter> seen;
        for (size_t i = 0; i < hunters_.size(); ++i) {
            HunterBot& h = hunters_[i];
            ChaseHunter c;
            c.who = h.which;
            c.speed = plan().hunter_speed * player_speed_;
            c.cunning = plan().cunning;
            if (h.active) {  // Else parked at home (held) for the whole run.
                const HunterMode mode = plan().mode(h.which, ticks_);
                if (mode != HunterMode::Home && !h.released) {
                    h.released = true;
                    robots::set_held(h.id, false);
                }
                c.out = mode == HunterMode::Chase;
                const scene::Entity* e = scene.find(h.id);
                const robots::RailRider* r = e ? find_component<robots::RailRider>(*e) : nullptr;
                if (r) {
                    c.spot = map.locate(r->rail, r->node, r->distance, travel_dir(h.id, *r),
                                        r->rail.empty() ? h.home_port : -1);
                }
            }
            seen.push_back(c);
        }
        // Plan again only when something the plan depends on changed (a robot reached another
        // rail or node, the player's queued turn or likely goal, a hunter's mode) or every
        // kReplanTicks: the goals are only read when a hunter decides a turn (docs/perf-plan.md P2).
        std::vector<int> key{view.player.node, view.player.entry, view.player.parked ? 1 : 0,
                             view.player_exit};
        key.insert(key.end(), view.player_goals.begin(), view.player_goals.end());
        for (const ChaseHunter& c : seen) {
            key.insert(key.end(), {c.spot.node, c.spot.entry, c.spot.parked ? 1 : 0, c.out ? 1 : 0});
        }
        if (key == plan_key_ && ticks_ - planned_at_ < kReplanTicks) return;
        plan_key_ = std::move(key);
        planned_at_ = ticks_;
        RT_PERF_ZONE("hunter_plan");
        const std::vector<ChaseOrder> orders = plan_chase(map, view, seen);
        for (size_t i = 0; i < hunters_.size(); ++i) {
            if (seen[i].out) {
                brains_->goals[i] = orders[i].goal;
            } else {  // Scattering (or at home): its home corner.
                brains_->goals[i] = {{map.node_index(maze_->homes[static_cast<size_t>(hunters_[i].which)]), -1, 0.0f}};
            }
        }
    }

    // Which way a robot drives along its rail (+1 = towards the rail's end): RailRider has no
    // direction, so it is read from how its distance changes (a fresh rail: from the end it is
    // nearer to, the one it came in by).
    int travel_dir(const std::string& id, const robots::RailRider& r) {
        Motion& m = motion_[id];
        if (r.rail != m.rail) {
            m.rail = r.rail;
            const float length = brains_->map.track_length(brains_->map.rails().find_track(r.rail));
            m.dir = r.distance <= 0.5f * length ? 1 : -1;
        } else if (r.distance > m.distance + 1e-4f) {
            m.dir = 1;
        } else if (r.distance < m.distance - 1e-4f) {
            m.dir = -1;
        }
        m.distance = r.distance;
        return m.dir;
    }

    static int64_t newest_contact() {
        int64_t newest = -1;
        for (const robots::ContactEvent& c : robots::contact_log()) {
            newest = std::max(newest, static_cast<int64_t>(c.tick));
        }
        return newest;
    }

    // A hunter touched the player since the last tick (robots' contact log).
    bool check_catch() {
        int64_t newest = last_contact_;
        for (const robots::ContactEvent& c : robots::contact_log()) {
            const auto tick = static_cast<int64_t>(c.tick);
            if (tick <= last_contact_) continue;
            newest = std::max(newest, tick);
            if (!caught_ && is_catch(c.a, c.b, player_name_) &&
                hunter_runs(c.a == player_name_ ? c.b : c.a)) {
                caught_ = true;
                caught_by_ = c.a == player_name_ ? c.b : c.a;
            }
        }
        last_contact_ = newest;
        return caught_;
    }

    // The hunter named `name` runs in this expedition (an idle one at home can't catch).
    bool hunter_runs(const std::string& name) const {
        const std::optional<Hunter> which = hunter_from_name(name);
        if (!which) return false;
        for (const HunterBot& h : hunters_) {
            if (h.which == *which) return h.active;
        }
        return false;
    }

    // The expeditions for the start screen: [{"title", "subtitle", "hunters": count}, ...].
    std::string expedition_list() const {
        const auto quoted = [](const std::string& text) {
            std::string out = "\"";
            for (char c : text) {
                if (c == '"' || c == '\\') out += '\\';
                out += c;
            }
            return out + "\"";
        };
        std::string out = "[";
        for (size_t i = 0; i < expeditions_.size(); ++i) {
            const ExpeditionPlan& x = expeditions_[i];
            if (i) out += ',';
            out += "{\"title\":" + quoted(x.title) + ",\"subtitle\":" + quoted(x.subtitle) +
                   ",\"hunters\":" + std::to_string(x.hunters.size()) + "}";
        }
        return out + "]";
    }

    // The collection for the menu and its screen: `points`, `unlock_points` (Location 2),
    // `location2` (unlocked) and `artifacts`: the table with what is owned,
    // [{"id", "name", "rarity", "points", "owned"}, ...] (Common to Legendary).
    static std::string collection_fields() {
        std::string list = "[";
        for (const ArtifactInfo& a : artifacts()) {
            if (list.size() > 1) list += ',';
            list += "{\"id\":\"" + std::string(a.id) + "\",\"name\":\"" + std::string(a.name) +
                    "\",\"rarity\":\"" + std::string(rarity_id(a.rarity)) +
                    "\",\"points\":" + std::to_string(rarity_points(a.rarity)) +
                    ",\"owned\":" + (g_collection.has(std::string(a.id)) ? "true" : "false") + "}";
        }
        list += "]";
        return ",\"points\":" + std::to_string(g_collection.points()) +
               ",\"unlock_points\":" + std::to_string(kLocation2Points) +
               ",\"location2\":" + (g_collection.location2_unlocked() ? "true" : "false") +
               ",\"artifacts\":" + list;
    }

    void publish() const {
        const int count = phase_ == Phase::Countdown
                              ? static_cast<int>((countdown_ + 59) / 60)  // 3, 2, 1.
                              : 0;
        const auto flag = [](bool b) { return b ? "true" : "false"; };
        runtime::set_ui_model(
            "run", "{\"outcome\":\"" + outcome_ + "\"" +
                       ",\"time\":" + std::to_string(ticks_ / 60) +
                       ",\"distance\":" + std::to_string(static_cast<int>(distance_)) +
                       ",\"dead_ends\":" + std::to_string(dead_ends_visited_.size()) +
                       ",\"dead_ends_total\":" + std::to_string(dead_ends_.size()) +
                       ",\"fakes_found\":" + std::to_string(fakes_found_) +
                       ",\"collection\":" + std::to_string(g_collection.size()) +
                       collection_fields() +
                       ",\"new_artifact\":" + flag(new_artifact_) +
                       ",\"exit_offer\":" + flag(exit_offer_) +
                       ",\"caught\":" + flag(caught_) + ",\"caught_by\":\"" + caught_by_ + "\"" +
                       ",\"hunters\":" + std::to_string(active_hunters()) +
                       ",\"expedition\":" + std::to_string(expedition_ + 1) +
                       ",\"expeditions\":" + expedition_list() + ",\"phase\":\"" +
                       phase_name(phase_) + "\",\"countdown\":" + std::to_string(count) +
                       ",\"plan\":\"" + plan_ + "\"" +
                       ",\"spawn\":\"" + spawn_ + "\"" + artifact_fields() + "}");
    }

    int active_hunters() const {
        return static_cast<int>(std::count_if(hunters_.begin(), hunters_.end(),
                                              [](const HunterBot& h) { return h.active; }));
    }

    // The hunter markers (docs/markers.md, content/ui/markers.tsx): for each hunter its
    // direction from the camera (degrees, + right), how far it is along the rails (metres),
    // whether a wall hides it and whether it's close and coming; `pulse` flips for the danger
    // glow. Sent every kMarkTicks ticks in play, only hunters within kMarkSendRadius (the
    // engine skips a model that didn't change, e.g. everybody parked) (docs/perf-plan.md P1).
    void publish_marks(const scene::Scene& scene, const scene::Entity& player) {
        RT_PERF_ZONE("marks");
        if (!paths_) return;
        const glm::vec2 at(player.transform.position.x, player.transform.position.z);
        const glm::vec2 forward = ground_heading(player);
        last_distance_.resize(hunters_.size(), -1.0f);
        std::string out = "{\"pulse\":" + std::string((ticks_ / kPulseTicks) % 2 ? "true" : "false") +
                          ",\"list\":[";
        bool first = true;
        for (size_t i = 0; i < hunters_.size(); ++i) {
            if (!hunters_[i].active) continue;  // Idle at home in this expedition: no badge.
            const scene::Entity* e = scene.find(hunters_[i].id);
            if (!e) continue;
            const glm::vec2 h(e->transform.position.x, e->transform.position.z);
            const HunterMark m = mark_hunter(*paths_, walls_, at, forward, h, last_distance_[i]);
            const glm::vec3 v = view_space(player.transform.position, forward,
                                           e->transform.position + glm::vec3(0, kTagHeight, 0));
            last_distance_[i] = m.distance;
            if (m.distance > kMarkSendRadius) continue;  // Far: no badge, nothing for the UI to do.
            if (!first) out += ',';
            first = false;
            out += "{\"name\":\"" + e->name + "\",\"vx\":" + number(v.x, 2) + ",\"vy\":" + number(v.y, 2) +
                   ",\"vz\":" + number(v.z, 2) + ",\"d\":" + number(m.distance, 0) + ",\"seen\":" + (m.seen ? "true" : "false") +
                   ",\"danger\":" + (m.danger ? "true" : "false") + "}";
        }
        out += "]}";
        runtime::set_ui_model("hunter_marks", out);
    }

    std::optional<Maze> maze_;
    std::optional<Pedestals> pedestals_;  // The artifacts' rules (code/core/artifacts.hpp).
    std::map<std::string, ArtifactLook> looks_;  // By item: its model and glow as loaded.
    std::vector<Spot> spots_;                    // By pedestal: where its artifact stands.
    int offer_ = -1;          // The pedestal whose artifact the Take button offers, -1 = none.
    bool swap_ = false;       // The offer is a swap (one is carried).
    int notice_ = -1;         // The fake pedestal "A fake!" is about, -1 = none.
    int64_t notice_ticks_ = 0;
    std::optional<RailPaths> paths_;  // Rail distances for the hunter markers.
    std::vector<WallRect> walls_;     // What hides a hunter from the camera.
    std::vector<float> last_distance_;  // Each hunter's rail distance at the last marks.
    std::string player_;              // The player robot's entity.
    std::string player_name_;         // ...and its name (contacts name robots).
    float player_speed_ = 9.8f;       // Its top speed (hunter speeds are shares of it).
    glm::vec3 player_pos_{0.0f};      // Last tick's position (the run log's distance).
    std::vector<HunterBot> hunters_;  // Blinky, Pinky, Inky, Clyde as found in the scene.
    std::vector<ExpeditionPlan> expeditions_;  // Never empty (load_expeditions).
    size_t expedition_ = 0;                    // The one being played / last played.
    std::shared_ptr<Brains> brains_;  // The hunters' routes and goals (shared with their drivers).
    struct Motion {
        std::string rail;
        float distance = 0.0f;
        int dir = 1;
    };
    std::map<std::string, Motion> motion_;  // Per robot: its rail last tick (travel_dir).
    Phase phase_ = Phase::Menu;
    int64_t clock_ = 0;          // Ticks since the session started (the spawn's seed).
    uint32_t runs_ = 0;          // Runs started in this session.
    int64_t countdown_ = 0;      // Ticks left in the 3-2-1.
    int64_t ticks_ = 0;          // Play ticks this run (the hunters' release clock).
    std::vector<int> plan_key_;  // What the hunters' last plan was made from (steer_hunters).
    int64_t planned_at_ = 0;     // Its tick.
    // The run log (E6): metres driven, dead ends entered, fakes found this run.
    struct DeadEnd {
        std::string node;
        glm::vec3 position{0.0f};
    };
    std::vector<DeadEnd> dead_ends_;  // The maze's dead ends but the entrance and exits.
    float distance_ = 0.0f;
    std::set<std::string> dead_ends_visited_;
    int fakes_found_ = 0;
    int64_t last_contact_ = -1;  // Newest contact tick looked at.
    bool caught_ = false;
    std::string outcome_;        // "escaped", "lost", "" while the run is on.
    bool exit_offer_ = false;    // Parked at an exit empty-handed: the Leave button shows.
    bool new_artifact_ = false;  // Escaped with an artifact not yet in the collection.
    std::string caught_by_;  // The hunter that caught the player.
    std::string plan_;       // The player's queued premove: up / left / right / down.
    std::string spawn_;      // The node this run started on.
};

std::unique_ptr<runtime::Instance> start_run(scene::Scene& scene,
                                             const runtime::StartContext& context) {
    std::string error;
    std::optional<Maze> maze = load_maze(scene, context.content_root, error);
    if (!maze) {
        std::fprintf(stderr, "coin_rush: %s\n", error.c_str());
    } else {
        for (const std::string& problem : check_maze(*maze)) {
            std::fprintf(stderr, "coin_rush: maze: %s\n", problem.c_str());
        }
    }
    return std::make_unique<Run>(scene, std::move(maze));
}

}  // namespace

void register_game(doc::Registry& /*registry*/) {
    static bool added = false;  // Apps may build several registries.
    if (added) return;
    added = true;
    scene::register_component<MazeSpot>();  // Its rules: check_maze (tests, run start).
    scene::register_component<Expedition>();  // Read by load_expeditions at run start.
    runtime::add_system({"CoinRushRun", nullptr, start_run});
}

}  // namespace coin_rush
