#include "core/coin_rush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/artifacts.hpp"
#include "core/coins.hpp"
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

// The coin prefab (content/prefabs/coin.prefab.json, the model from tools/coin.py): its root's
// Mesh and Spin are the coin's look; the level only changes the material. Spawned with
// runtime::spawn_prefab when a run starts.
constexpr const char* kCoinPrefab = "prefabs/coin.prefab.json";

// The coin's look as the prefab has it (read from the first spawned coin); the built-in look
// when the prefab can't be loaded (a scene made in a test, with no content folder).
struct CoinLook {
    scene::Mesh mesh = [] {
        scene::Mesh m;
        m.mesh = "models/coin/coin.glb";
        return m;
    }();
    scene::Spin spin = [] {
        scene::Spin s;
        s.speed = {0.0f, 120.0f, 0.0f};
        return s;
    }();
};

// A coin as drawn: the prefab's mesh in the level's material.
void show_coin(scene::Entity& e, const CoinLook& look, const Level& level) {
    e.mesh = look.mesh;
    e.mesh->material = level.material;
}

// The best score so far. Kept while the app runs (Play Again, the editor's Play / Stop); saving
// it on the phone waits for the engine's save data (docs/engine-requests/save-data.md).
int g_best_score = 0;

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
// Coins farther than this from the player aren't drawn: the fog has swallowed
// them (Look fog_end 34 m from the camera, which rides a few metres behind), and each coin is a
// draw call of its own (the engine's frustum culling only skips coins off screen, not the ones
// down a corridor in front).
constexpr float kCoinDrawDistance = 30.0f;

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

// Coin Rush: the maze (milestone 2), its coins, the level and the score the HUD shows
// (milestone 3), the hunters (milestone 4, docs/hunters.md), the run flow (milestone 5,
// docs/run-flow.md) and the hunter markers (docs/markers.md). The session opens on the
// start screen with everything held. Play (or Play Again) resets the board and the hunters, parks
// the player on a random central spawn and counts 3-2-1; then each hunter waits at home until its
// release, scatters to its corner and hunts with its own brain, faster on each level. A touch from
// one ("Caught!") or the last coin of level 5 ("Cleared!") ends the run: everything stands still
// and the results show the score and the best.
class Run : public runtime::Instance {
public:
    Run(scene::Scene& scene, std::optional<Maze> maze) : maze_(std::move(maze)) {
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
            board_.emplace(coin_spots(maze_->graph, maze_->ride_height));
            spawn_coins(scene);
            start_hunters();
            paths_.emplace(maze_->graph);
            walls_ = wall_rects(scene);
            find_artifacts(scene);
        }
        robots::set_held("", true);  // The start screen: nothing moves until Play.
        spin_coins(scene, true);
        publish();
    }

    void tick(scene::Scene& scene, float /*dt*/) override {
        RT_PERF_ZONE("coin_rush");  // Inside the frame's "game" zone (overlay, rt render --perf).
        ++clock_;
        if (!board_ || player_.empty()) return;
        if (clock_ % 6 == 0) draw_near_coins(scene);
        perf::set_counter("coins_drawn", coins_drawn_);  // Coins with a mesh (draws).
        perf::set_counter("coins_left", board_->left());
        if (phase_ == Phase::Countdown) {
            if (--countdown_ <= 0) go();
            publish();
            return;
        }
        if (phase_ != Phase::Playing) return;
        if (check_catch()) {
            end_run(false);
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
        const CoinBoard::Pickup pickup = board_->collect(player->transform.position);
        for (int i : pickup.taken) {
            if (scene::Entity* coin = scene.find(coins_[static_cast<size_t>(i)])) {
                coin->mesh.reset();  // Gone at once (Vlad, Nov 30 2026: no pickup animation).
                // The pickup sound (content/fx/coin_pickup.fx.json, docs/coins.md "Pickup").
                runtime::play_effect("coin_pickup", "", coin->transform.position);
            }
            changed = true;
        }
        if (pickup.level_cleared && board_->won()) {
            end_run(true);
            return;
        }
        if (pickup.level_cleared) {  // Every coin back, next colour.
            crash::breadcrumb("level " + std::to_string(board_->level()) + " started");
            crash::set_context("level", std::to_string(board_->level()));
            for (const std::string& id : coins_) {
                if (scene::Entity* coin = scene.find(id))
                    show_coin(*coin, coin_look_, board_->level_info());
            }
            set_hunter_speed();
        }
        if (changed) publish();
    }

    // The UI's buttons: "play" (start screen, results), "pause", "resume", "menu", "take" (the
    // artifact the player is parked at).
    void ui_request(scene::Scene& scene, const std::string& name,
                    const std::string& /*json*/) override {
        if (name == "take" && phase_ == Phase::Playing) {
            take_artifact(scene);
        } else if (name == "play" &&
            (phase_ == Phase::Menu || phase_ == Phase::Over || phase_ == Phase::Paused)) {
            new_run(scene);
        } else if (name == "pause" && phase_ == Phase::Playing) {
            pause(scene);
        } else if (name == "resume" && phase_ == Phase::Paused) {
            resume(scene);
        } else if (name == "menu" && (phase_ == Phase::Over || phase_ == Phase::Paused)) {
            phase_ = Phase::Menu;
            robots::set_held("", true);
            spin_coins(scene, true);
            publish();
        }
    }

    // Desktop shortcuts: Space / Enter = Play (Again), Escape / P = pause and resume, T = Take.
    void key(scene::Scene& scene, const runtime::KeyEvent& event) override {
        if (event.key == "T" && phase_ == Phase::Playing) {
            take_artifact(scene);
        } else if (event.key == "Space" || event.key == "Return") {
            if (phase_ == Phase::Menu || phase_ == Phase::Over) new_run(scene);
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

    void set_hunter_speed() {
        const float speed = hunter_speed(board_ ? board_->level() : 1, player_speed_);
        for (const HunterBot& h : hunters_) robots::set_top_speed(h.id, speed);
    }

    // One coin prefab instance per board spot. Without the prefab (a scene with no content
    // folder) plain entities with the built-in look stand in.
    void spawn_coins(scene::Scene& scene) {
        const bool prefab = runtime::preload_prefab(scene, kCoinPrefab);
        for (size_t i = 0; i < board_->spots().size(); ++i) {
            const glm::vec3 at = board_->spots()[i].position;
            std::string id = prefab ? runtime::spawn_prefab(scene, kCoinPrefab, at) : "";
            if (id.empty()) {
                scene::Entity& coin = scene.add_entity("Coin " + std::to_string(i + 1));
                coin.transform.position = at;
                id = coin.id;
            } else if (i == 0) {
                const scene::Entity* first = scene.find(id);
                if (first && first->mesh) coin_look_.mesh = *first->mesh;
                if (first && first->spin) coin_look_.spin = *first->spin;
            }
            if (scene::Entity* coin = scene.find(id)) {
                coin->name = "Coin " + std::to_string(i + 1);
                show_coin(*coin, coin_look_, board_->level_info());
            }
            coins_.push_back(std::move(id));
        }
    }

    // The coins still out near the player get their mesh, the far ones lose it (fewer draws).
    // The start screen too: coins past the fog can't be seen from any camera.
    void draw_near_coins(scene::Scene& scene) {
        const scene::Entity* player = scene.find(player_);
        if (!player) return;
        const glm::vec3 at = player->transform.position;
        int drawn = 0;
        for (size_t i = 0; i < coins_.size(); ++i) {
            scene::Entity* coin = scene.find(coins_[i]);
            if (!coin) continue;
            const bool show = board_->out(static_cast<int>(i)) &&
                              glm::length(coin->transform.position - at) < kCoinDrawDistance;
            if (show && !coin->mesh) show_coin(*coin, coin_look_, board_->level_info());
            if (!show && coin->mesh) coin->mesh.reset();
            drawn += show ? 1 : 0;
        }
        coins_drawn_ = drawn;
    }

    // Coins turn on the menu, in play and on the results; they stop while paused.
    void spin_coins(scene::Scene& scene, bool on) {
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
        for (const std::string& id : coins_) {
            scene::Entity* coin = scene.find(id);
            if (!coin) continue;
            if (on) {
                coin->spin = coin_look_.spin;
            } else {
                coin->spin.reset();
            }
        }
    }

    // Play / Play Again: a fresh board on level 1, score 0, the hunters back home, the player at
    // the entrance (or on a random spawn), then the countdown. Everything is held until "go".
    void new_run(scene::Scene& scene) {
        if (!board_) return;
        board_.emplace(coin_spots(maze_->graph, maze_->ride_height));
        for (const std::string& id : coins_) {
            if (scene::Entity* coin = scene.find(id))
                show_coin(*coin, coin_look_, board_->level_info());
        }
        spin_coins(scene, true);
        reset_artifacts(scene);
        robots::set_held("", true);
        for (HunterBot& h : hunters_) {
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
        new_best_ = false;
        plan_.clear();
        player_forward_ = {0.0f, 0.0f, -1.0f};
        countdown_ = kCountdownTicks;
        phase_ = Phase::Countdown;
        // Crash reports (engine crash/): what the player was doing before a crash.
        crash::breadcrumb("run " + std::to_string(runs_) + " started at " + spawn_);
        crash::set_context("level", "1");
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
        spin_coins(scene, false);
        publish();
    }

    // Back to play: the player and the hunters already out start again (0.5 s launch).
    void resume(scene::Scene& scene) {
        phase_ = Phase::Playing;
        robots::set_held(player_, false);
        for (const HunterBot& h : hunters_) {
            if (h.released) robots::set_held(h.id, false);
        }
        spin_coins(scene, true);
        publish();
    }

    // Caught! or Cleared!: everything stands still, the score stays, the best is updated.
    void end_run(bool cleared) {
        phase_ = Phase::Over;
        crash::breadcrumb(cleared ? std::string("run cleared")
                                  : "run over: caught by " + caught_by_);
        robots::set_held("", true);
        if (cleared) robots::trigger_robot_anim("victory", player_);
        const int score = board_->score();
        new_best_ = score > g_best_score;
        if (new_best_) g_best_score = score;
        plan_.clear();
        publish();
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
            if (e && h.which == Hunter::Blinky) blinky = e->transform.position;
        }
        for (size_t i = 0; i < hunters_.size(); ++i) {
            HunterBot& h = hunters_[i];
            const HunterMode mode = hunter_mode(h.which, ticks_);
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
            if (!caught_ && is_catch(c.a, c.b, player_name_)) {
                caught_ = true;
                caught_by_ = c.a == player_name_ ? c.b : c.a;
            }
        }
        last_contact_ = newest;
        return caught_;
    }

    void publish() const {
        const int score = board_ ? board_->score() : 0;
        const int level = board_ ? board_->level() : 1;
        const int left = board_ ? board_->left() : 0;
        const bool won = board_ && board_->won();
        const int count = phase_ == Phase::Countdown
                              ? static_cast<int>((countdown_ + 59) / 60)  // 3, 2, 1.
                              : 0;
        const auto flag = [](bool b) { return b ? "true" : "false"; };
        runtime::set_ui_model(
            "run", "{\"score\":" + std::to_string(score) + ",\"level\":" + std::to_string(level) +
                       ",\"coins_left\":" + std::to_string(left) + ",\"won\":" + flag(won) +
                       ",\"caught\":" + flag(caught_) + ",\"caught_by\":\"" + caught_by_ + "\"" +
                       ",\"hunters\":" + std::to_string(hunters_.size()) + ",\"phase\":\"" +
                       phase_name(phase_) + "\",\"countdown\":" + std::to_string(count) +
                       ",\"best\":" + std::to_string(g_best_score) +
                       ",\"new_best\":" + flag(new_best_) + ",\"plan\":\"" + plan_ + "\"" +
                       ",\"spawn\":\"" + spawn_ + "\"" + artifact_fields() + "}");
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
    std::optional<CoinBoard> board_;
    std::optional<Pedestals> pedestals_;  // The artifacts' rules (code/core/artifacts.hpp).
    std::vector<ArtifactLook> artifacts_;  // Per pedestal: its model and glow as loaded.
    int offer_ = -1;          // The pedestal whose artifact the Take button offers, -1 = none.
    bool blocked_ = false;    // Parked at another artifact while carrying one.
    int notice_ = -1;         // The fake pedestal "A fake!" is about, -1 = none.
    int64_t notice_ticks_ = 0;
    std::optional<RailPaths> paths_;  // Rail distances for the hunter markers.
    std::vector<WallRect> walls_;     // What hides a hunter from the camera.
    std::vector<float> last_distance_;  // Each hunter's rail distance at the last marks.
    std::vector<std::string> coins_;  // Coin entity per board spot.
    CoinLook coin_look_;              // The coin prefab's mesh and spin.
    int coins_drawn_ = 0;             // Coins drawn after the last draw_near_coins.
    std::string player_;              // The player robot's entity.
    std::string player_name_;         // ...and its name (contacts name robots).
    float player_speed_ = 9.8f;       // Its top speed (hunter speeds are shares of it).
    glm::vec3 player_pos_{0.0f};      // Last tick's position...
    glm::vec3 player_forward_{0.0f, 0.0f, -1.0f};  // ...and the way it last moved.
    std::vector<HunterBot> hunters_;  // Blinky, Pinky, Inky, Clyde as found in the scene.
    std::shared_ptr<Targets> targets_;
    Phase phase_ = Phase::Menu;
    int64_t clock_ = 0;          // Ticks since the session started (the spawn's seed).
    uint32_t runs_ = 0;          // Runs started in this session.
    int64_t countdown_ = 0;      // Ticks left in the 3-2-1.
    int64_t ticks_ = 0;          // Play ticks this run (the hunters' release clock).
    int64_t last_contact_ = -1;  // Newest contact tick looked at.
    bool caught_ = false;
    bool new_best_ = false;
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
    runtime::add_system({"CoinRushRun", nullptr, start_run});
}

}  // namespace coin_rush
