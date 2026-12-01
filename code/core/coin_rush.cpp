#include "core/coin_rush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/artifacts.hpp"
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
// The carried artifact rides this high over the robot's origin, this big.
constexpr float kCarryHeight = 1.6f;
constexpr float kCarryScale = 0.6f;
// "A fake!" stays on screen this long.
constexpr int64_t kNoticeTicks = 150;

// Hunter markers are sent every this many ticks (30 a second).
constexpr int64_t kMarkTicks = 2;
// The danger glow pulses: on / off every this many ticks.
constexpr int64_t kPulseTicks = 20;

// Coin Rush's expedition run (docs/expedition.md, docs/run-flow.md): the maze, the artifacts
// (docs/artifacts.md), the hunters (docs/hunters.md) and their markers (docs/markers.md); no
// coins since E3 (Vlad, Dec 1 2026). The session opens on the start screen with everything held.
// Play (or Play Again) starts the chosen expedition (code/core/expeditions.hpp: which hunters
// run, how fast, when): it resets the artifacts and the hunters, parks the player at the
// entrance and counts 3-2-1; then each of the expedition's hunters waits at home until its
// release, scatters to its corner and hunts with its own brain; the others stay parked at home,
// without badges, and can't catch. Parking at an exit escapes ("Escaped": the artifact joins the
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
        // Parked at an exit: with an artifact the expedition escapes at once; empty-handed the
        // HUD asks first ("escape" request), so a wrong turn doesn't end the run.
        const bool exit_here = at_exit(rider);
        if (exit_here && pedestals_ && pedestals_->carried() >= 0) {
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
    // artifact the player is parked at), "escape" (leave by the exit empty-handed).
    void ui_request(scene::Scene& scene, const std::string& name,
                    const std::string& json) override {
        if (name == "take" && phase_ == Phase::Playing) {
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
    // A pedestal's model and glow as the scene has them (put back for every run).
    struct ArtifactLook {
        std::string id;       // "Artifact <item>", "" = not in the scene.
        std::string glow;     // "Artifact Glow <item>", "" = none.
        scene::Transform transform;
        std::optional<scene::Mesh> mesh;
        std::optional<scene::Spin> spin;
        std::optional<scene::LightShaft> shaft;
    };

    // Each pedestal's model and glow, by name (tools/artifacts.py).
    void find_artifacts(scene::Scene& scene) {
        pedestals_.emplace(maze_->pedestals);
        artifacts_.assign(maze_->pedestals.size(), ArtifactLook{});
        for (size_t i = 0; i < maze_->pedestals.size(); ++i) {
            const std::string& item = maze_->pedestals[i].item;
            for (const scene::Entity& e : scene.entities) {
                if (e.name == "Artifact " + item) {
                    artifacts_[i].id = e.id;
                    artifacts_[i].transform = e.transform;
                    artifacts_[i].mesh = e.mesh;
                    artifacts_[i].spin = e.spin;
                } else if (e.name == "Artifact Glow " + item) {
                    artifacts_[i].glow = e.id;
                    artifacts_[i].shaft = e.light_shaft;
                }
            }
        }
    }

    // A new run: every artifact back on its pedestal, glowing, no fake revealed.
    void reset_artifacts(scene::Scene& scene) {
        if (!pedestals_) return;
        pedestals_->reset();
        for (const ArtifactLook& a : artifacts_) {
            if (scene::Entity* e = scene.find(a.id)) {
                e->parent.clear();
                e->transform = a.transform;
                e->mesh = a.mesh;
                e->spin = a.spin;
            }
            if (scene::Entity* g = scene.find(a.glow)) g->light_shaft = a.shaft;
        }
        offer_ = -1;
        blocked_ = false;
        notice_ = -1;
    }

    // The player parked on a pedestal: a fake is revealed (dull, no glow, "A fake!"), a real
    // artifact offers the Take button. true = the UI model changed.
    bool update_artifacts(scene::Scene& scene, const robots::RailRider* rider) {
        if (!pedestals_) return false;
        bool changed = false;
        const bool parked = rider && rider->rail.empty();
        const Pedestals::Stop stop = pedestals_->stop(rider ? rider->node : "", parked);
        if (stop.revealed) {
            const ArtifactLook& a = artifacts_[static_cast<size_t>(stop.pedestal)];
            if (scene::Entity* e = scene.find(a.id)) {
                if (e->mesh) e->mesh->material = kFakeMaterial;
                e->spin.reset();
            }
            if (scene::Entity* g = scene.find(a.glow)) g->light_shaft.reset();
            notice_ = stop.pedestal;
            notice_ticks_ = kNoticeTicks;
            crash::breadcrumb("fake revealed: " + pedestals_->pedestal(stop.pedestal).item);
            changed = true;
        }
        if (notice_ >= 0 && --notice_ticks_ <= 0) {
            notice_ = -1;
            changed = true;
        }
        const int offer = stop.offer ? stop.pedestal : -1;
        if (offer != offer_ || stop.blocked != blocked_) {
            offer_ = offer;
            blocked_ = stop.blocked;
            changed = true;
        }
        return changed;
    }

    // Take: the artifact leaves its pedestal (the glow goes out) and rides over the robot (a
    // child of it, so it follows smoothly).
    void take_artifact(scene::Scene& scene) {
        if (!pedestals_) return;
        const scene::Entity* player = scene.find(player_);
        const robots::RailRider* rider = player ? find_component<robots::RailRider>(*player) : nullptr;
        if (!rider || !pedestals_->take(rider->node, rider->rail.empty())) return;
        const ArtifactLook& a = artifacts_[static_cast<size_t>(pedestals_->carried())];
        if (scene::Entity* g = scene.find(a.glow)) g->light_shaft.reset();
        if (scene::Entity* e = scene.find(a.id)) {
            e->parent = player_;
            e->transform.position = {0.0f, kCarryHeight, 0.0f};
            e->transform.scale = a.transform.scale * kCarryScale;
            runtime::play_effect("coin_pickup", "", player->transform.position);
        }
        crash::breadcrumb("took " + pedestals_->pedestal(pedestals_->carried()).item);
        offer_ = -1;
        blocked_ = false;
        publish();
    }

    // The run model's artifact fields: what the Take button offers (`offer`, `offer_rarity`),
    // `blocked` (one is carried already), the carried one (`carried`, `carried_rarity`,
    // `carried_icon`: content/ui/icons/artifact_<icon>.png) and `fake` (the "A fake!" notice:
    // what it imitated, "" = none).
    std::string artifact_fields() const {
        std::string offer, offer_rarity, carried, carried_rarity, carried_icon, fake;
        if (pedestals_ && offer_ >= 0) {
            const Item& item = pedestals_->item(offer_);
            offer = item.looks->name;
            offer_rarity = rarity_id(item.rarity);
        }
        if (pedestals_ && pedestals_->carried() >= 0) {
            const Item& item = pedestals_->item(pedestals_->carried());
            carried = item.looks->name;
            carried_rarity = rarity_id(item.rarity);
            carried_icon = item.looks->id;
        }
        if (pedestals_ && notice_ >= 0) fake = pedestals_->item(notice_).looks->name;
        const auto text = [](const char* key, const std::string& v) {
            return ",\"" + std::string(key) + "\":\"" + v + "\"";
        };
        return text("offer", offer) + text("offer_rarity", offer_rarity) +
               ",\"blocked\":" + (blocked_ ? "true" : "false") + text("carried", carried) +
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
    // Where each hunter aims (HunterBot order), read by its driver in the Robots tick.
    using Targets = std::vector<glm::vec3>;

    // Give each hunter its brain as the robot's driver.
    void start_hunters() {
        targets_ = std::make_shared<Targets>();
        for (size_t i = 0; i < hunters_.size(); ++i) {
            targets_->push_back(hunters_[i].home);
            const std::shared_ptr<const Targets> targets = targets_;
            robots::set_driver(hunters_[i].id, [targets, i](const robots::DriveRequest& r) {
                return choose_swipe(*r.map, r.node, r.entry, (*targets)[i]);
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
        for (size_t i = 0; i < artifacts_.size(); ++i) {
            scene::Entity* e = scene.find(artifacts_[i].id);
            if (!e || !artifacts_[i].spin) continue;
            const bool fake = pedestals_ && pedestals_->revealed(static_cast<int>(i));
            if (on && !fake) {
                e->spin = artifacts_[i].spin;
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
        caught_ = false;
        caught_by_.clear();
        outcome_.clear();
        exit_offer_ = false;
        new_artifact_ = false;
        plan_.clear();
        player_forward_ = {0.0f, 0.0f, -1.0f};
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
    // collection ("New!" the first time); Lost drops it (it vanishes).
    void end_run(scene::Scene& scene, bool escaped) {
        phase_ = Phase::Over;
        outcome_ = escaped ? "escaped" : "lost";
        crash::breadcrumb(escaped ? std::string("escaped") : "lost: caught by " + caught_by_);
        robots::set_held("", true);
        const int carried = pedestals_ ? pedestals_->carried() : -1;
        new_artifact_ = false;
        if (escaped) {
            robots::trigger_robot_anim("victory", player_);
            if (carried >= 0) {
                new_artifact_ =
                    g_collection.add(std::string(pedestals_->item(carried).looks->id));
            }
        } else if (carried >= 0) {
            if (scene::Entity* e = scene.find(artifacts_[static_cast<size_t>(carried)].id))
                e->mesh.reset();
        }
        exit_offer_ = false;
        offer_ = -1;
        blocked_ = false;
        notice_ = -1;
        plan_.clear();
        publish();
    }

    // The player is parked on an exit (a dead end, MazeSpot role "exit").
    bool at_exit(const robots::RailRider* rider) const {
        if (!rider || !rider->rail.empty() || !maze_) return false;
        return std::find(maze_->exits.begin(), maze_->exits.end(), rider->node) !=
               maze_->exits.end();
    }

    // Releases hunters on time and points each at its target for this tick.
    void steer_hunters(const scene::Scene& scene, const glm::vec3& player) {
        ++ticks_;
        const glm::vec3 step = player - player_pos_;  // The way the player is heading.
        if (glm::dot(step, step) > 1e-6f && glm::dot(step, step) < 4.0f) player_forward_ = step;
        player_pos_ = player;
        glm::vec3 blinky = player;
        for (const HunterBot& h : hunters_) {
            const scene::Entity* e = scene.find(h.id);
            if (e && h.active && h.which == Hunter::Blinky) blinky = e->transform.position;
        }
        for (size_t i = 0; i < hunters_.size(); ++i) {
            HunterBot& h = hunters_[i];
            if (!h.active) continue;  // Parked at home (held) for the whole run.
            const HunterMode mode = plan().mode(h.which, ticks_);
            if (mode != HunterMode::Home && !h.released) {
                h.released = true;
                robots::set_held(h.id, false);
            }
            const scene::Entity* e = scene.find(h.id);
            Sighting seen;
            seen.player = player;
            seen.player_forward = player_forward_;
            seen.blinky = blinky;
            seen.self = e ? e->transform.position : h.home;
            seen.home = h.home;
            (*targets_)[i] = hunter_target(h.which, mode, seen);
        }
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
    // glow. Sent every kMarkTicks ticks in play.
    void publish_marks(const scene::Scene& scene, const scene::Entity& player) {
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
    std::vector<ArtifactLook> artifacts_;  // Per pedestal: its model and glow as loaded.
    int offer_ = -1;          // The pedestal whose artifact the Take button offers, -1 = none.
    bool blocked_ = false;    // Parked at another artifact while carrying one.
    int notice_ = -1;         // The fake pedestal "A fake!" is about, -1 = none.
    int64_t notice_ticks_ = 0;
    std::optional<RailPaths> paths_;  // Rail distances for the hunter markers.
    std::vector<WallRect> walls_;     // What hides a hunter from the camera.
    std::vector<float> last_distance_;  // Each hunter's rail distance at the last marks.
    std::string player_;              // The player robot's entity.
    std::string player_name_;         // ...and its name (contacts name robots).
    float player_speed_ = 9.8f;       // Its top speed (hunter speeds are shares of it).
    glm::vec3 player_pos_{0.0f};      // Last tick's position...
    glm::vec3 player_forward_{0.0f, 0.0f, -1.0f};  // ...and the way it last moved.
    std::vector<HunterBot> hunters_;  // Blinky, Pinky, Inky, Clyde as found in the scene.
    std::vector<ExpeditionPlan> expeditions_;  // Never empty (load_expeditions).
    size_t expedition_ = 0;                    // The one being played / last played.
    std::shared_ptr<Targets> targets_;
    Phase phase_ = Phase::Menu;
    int64_t clock_ = 0;          // Ticks since the session started (the spawn's seed).
    uint32_t runs_ = 0;          // Runs started in this session.
    int64_t countdown_ = 0;      // Ticks left in the 3-2-1.
    int64_t ticks_ = 0;          // Play ticks this run (the hunters' release clock).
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
