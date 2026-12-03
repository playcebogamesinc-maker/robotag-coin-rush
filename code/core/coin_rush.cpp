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

// The platform prefab (content/prefabs/platform.prefab.json, the model from tools/platform.py,
// docs/platforms.md): the root is the stone and gold body, its child "Glow" the parts that light
// up; lighting a platform only changes the Glow's material. The platforms are placed in the
// editor (layer "platforms", tools/platform_layout.py; Vlad, Dec 1 2026): every instance of this
// prefab in the scene is one.
constexpr const char* kCoinPrefab = "prefabs/platform.prefab.json";

// The platform's look as the prefab has it (read from the first spawned platform); the built-in
// look when the prefab can't be loaded (a scene made in a test, with no content folder).
struct CoinLook {
    scene::Mesh body = [] {
        scene::Mesh m;
        m.mesh = "models/platform/platform.glb";
        m.material = "materials/platform.material.json";
        return m;
    }();
    scene::Mesh glow = [] {
        scene::Mesh m;
        m.mesh = "models/platform/platform_glow.glb";
        m.material = kPlatformOff;
        return m;
    }();
};

// A platform as drawn: the body, and the glow dark or lit in a level's colour.
// Only what changed is written (this runs for the near platforms every 0.1 s).
void show_coin(scene::Entity& body, scene::Entity* glow, const CoinLook& look, const Level* lit) {
    if (!body.mesh) body.mesh = look.body;
    if (!glow) return;
    const char* material = lit ? lit->material : kPlatformOff;
    if (!glow->mesh) glow->mesh = look.glow;
    if (glow->mesh->material != material) glow->mesh->material = material;
}

void hide_coin(scene::Entity& body, scene::Entity* glow) {
    body.mesh.reset();
    if (glow) glow->mesh.reset();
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
// The win orbit's radius: inside a 4 m corridor with the robot in the middle (docs/environment.md).
constexpr float kWinOrbitRadius = 1.6f;
// Platforms farther than this from the player aren't drawn: the fog has swallowed
// them (Look fog_end 34 m from the camera, which rides a few metres behind). They are instanced
// (one draw for all bodies), but every instance still costs vertices and outline work.
constexpr float kCoinDrawDistance = 30.0f;

// The way of the player's queued premove ("left early" -> "left"; "" = none).
std::string plan_way(const std::string& plan) {
    const size_t space = plan.find(' ');
    return space == std::string::npos ? plan : plan.substr(0, space);
}

// The wall boxes of the maze (tools/maze_layout.py: "Wall NN" cubes, not rotated), on the
// ground plane: what hides a hunter from the camera.
std::vector<WallRect> wall_rects(const scene::Scene& scene) {
    std::vector<WallRect> walls;
    for (const scene::Entity& e : scene.entities) {
        if (e.name.rfind("Wall ", 0) != 0 || !e.mesh || e.mesh->mesh != "cube") continue;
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

// Hunter markers are sent every this many ticks (30 a second).
constexpr int64_t kMarkTicks = 2;
// Hunters farther than this along the rails are left out of the markers (the UI shows badges
// within 42 m and fades them out beyond: by here they are gone) (docs/perf-plan.md P1).
constexpr float kMarkSendRadius = 50.0f;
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
            find_platforms(scene);
            board_.emplace(spots_);
            find_ceiling_lights(scene);
            light_ceiling(scene);
            start_hunters();
            paths_.emplace(maze_->graph);
            walls_ = wall_rects(scene);
        }
        robots::set_held("", true);  // The start screen: nothing moves until Play.
        publish();
    }

    void tick(scene::Scene& scene, float /*dt*/) override {
        RT_PERF_ZONE("coin_rush");  // Inside the frame's "game" zone (overlay, rt render --perf).
        ++clock_;
        if (!board_ || player_.empty()) return;
        if (clock_ % 6 == 0) draw_near_coins(scene);
        perf::set_counter("coins_drawn", coins_drawn_);  // Platforms with a mesh.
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
        const Level lit = board_->level_info();  // The colour these platforms light up in.
        const CoinBoard::Pickup pickup = board_->collect(player->transform.position);
        for (int i : pickup.taken) {
            const auto k = static_cast<size_t>(i);
            if (scene::Entity* coin = scene.find(coins_[k])) {
                show_coin(*coin, scene.find(glows_[k]), coin_look_, &lit);
                // The light-up burst in the level's colour and the pickup sound
                // (content/fx/platform_<colour>.fx.json, coin_pickup.fx.json; docs/platforms.md).
                runtime::play_effect(lit.effect, "", coin->transform.position);
                runtime::play_effect("coin_pickup", "", coin->transform.position);
            }
            changed = true;
        }
        if (pickup.level_cleared && board_->won()) {
            end_run(true);
            return;
        }
        if (pickup.level_cleared) {  // Every platform goes dark; the next colour.
            crash::breadcrumb("level " + std::to_string(board_->level()) + " started");
            crash::set_context("level", std::to_string(board_->level()));
            draw_near_coins(scene);
            light_ceiling(scene);
            set_hunter_speed();
            // The next colour washes out from the player (content/fx/round_<colour>.fx.json).
            runtime::play_effect(std::string("round_") + board_->level_info().colour, player_);
        }
        if (changed) publish();
    }

    // The UI's buttons: "play" (start screen, results), "pause", "resume", "menu".
    void ui_request(scene::Scene& scene, const std::string& name,
                    const std::string& /*json*/) override {
        if (name == "play" &&
            (phase_ == Phase::Menu || phase_ == Phase::Over || phase_ == Phase::Paused)) {
            new_run(scene);
        } else if (name == "pause" && phase_ == Phase::Playing) {
            pause(scene);
        } else if (name == "resume" && phase_ == Phase::Paused) {
            resume(scene);
        } else if (name == "menu" && (phase_ == Phase::Over || phase_ == Phase::Paused)) {
            phase_ = Phase::Menu;
            robots::set_held("", true);
            robots::show_follow(0.5f);
            publish();
        }
    }

    // Desktop shortcuts: Space / Enter = Play (Again), Escape / P = pause and resume.
    void key(scene::Scene& scene, const runtime::KeyEvent& event) override {
        if (event.key == "Space" || event.key == "Return") {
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

    // The platforms placed in the scene (prefab instances, in name order): one board spot each,
    // with its Glow child. All dark to start with.
    void find_platforms(scene::Scene& scene) {
        std::vector<const scene::Entity*> found;
        for (const scene::Entity& e : scene.entities) {
            if (e.prefab == kCoinPrefab) found.push_back(&e);
        }
        std::sort(found.begin(), found.end(),
                  [](const scene::Entity* a, const scene::Entity* b) { return a->name < b->name; });
        for (const scene::Entity* e : found) {
            CoinSpot spot;
            spot.position = e->transform.position;
            spots_.push_back(spot);
            coins_.push_back(e->id);
            std::string glow;
            for (const scene::Entity& c : scene.entities) {
                if (c.instance == e->id) glow = c.id;  // The prefab's only part.
            }
            glows_.push_back(std::move(glow));
        }
        if (!coins_.empty()) {  // The look as the prefab has it (edits in the editor count).
            const scene::Entity* first = scene.find(coins_.front());
            const scene::Entity* light = scene.find(glows_.front());
            if (first && first->mesh) coin_look_.body = *first->mesh;
            if (light && light->mesh) coin_look_.glow = *light->mesh;
        }
        for (size_t i = 0; i < coins_.size(); ++i) {
            if (scene::Entity* glow = scene.find(glows_[i])) {
                if (glow->mesh) glow->mesh->material = kPlatformOff;
            }
        }
    }

    // The ceiling lamp strips (Env Ceiling Lights, tools/environment.py): one or a few entities.
    void find_ceiling_lights(const scene::Scene& scene) {
        for (const scene::Entity& e : scene.entities) {
            if (e.mesh && e.mesh->mesh.starts_with(kCeilingLightsFolder)) ceiling_.push_back(e.id);
        }
    }

    // The strips glow in the current round's colour (only their material changes; the baked lamp
    // light stays white until the engine can tint it: docs/engine-requests/tinted-baked-lights.md).
    void light_ceiling(scene::Scene& scene) {
        const std::string material = ceiling_material(board_->level_info());
        for (const std::string& id : ceiling_) {
            scene::Entity* e = scene.find(id);
            if (e && e->mesh && e->mesh->material != material) e->mesh->material = material;
        }
    }

    // The platforms near the player get their meshes (lit or dark), the far ones lose them.
    // The start screen too: platforms past the fog can't be seen from any camera.
    void draw_near_coins(scene::Scene& scene) {
        const scene::Entity* player = scene.find(player_);
        if (!player) return;
        const glm::vec3 at = player->transform.position;
        const Level lit = board_->level_info();
        int drawn = 0;
        for (size_t i = 0; i < coins_.size(); ++i) {
            scene::Entity* coin = scene.find(coins_[i]);
            if (!coin) continue;
            scene::Entity* glow = scene.find(glows_[i]);
            const bool show = glm::length(coin->transform.position - at) < kCoinDrawDistance;
            if (show) {
                show_coin(*coin, glow, coin_look_,
                          board_->out(static_cast<int>(i)) ? nullptr : &lit);
            } else if (coin->mesh) {
                hide_coin(*coin, glow);
            }
            drawn += show ? 1 : 0;
        }
        coins_drawn_ = drawn;
    }

    // Play / Play Again: a fresh board on level 1, score 0, the hunters back home, the player on
    // a random central spawn, then the countdown. Everything is held until "go".
    void new_run(scene::Scene& scene) {
        if (!board_) return;
        board_.emplace(spots_);
        robots::show_follow(0.0f);  // Back behind the player after a win orbit or a punch-in.
        draw_near_coins(scene);  // Every platform dark again.
        light_ceiling(scene);    // The first round's colour on the ceiling.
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
        spawn_ = pick_spawn(*maze_, seed);
        if (!spawn_.empty()) {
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

    void pause(scene::Scene& /*scene*/) {
        phase_ = Phase::Paused;
        robots::set_held("", true);
        publish();
    }

    // Back to play: the player and the hunters already out start again (0.5 s launch).
    void resume(scene::Scene& /*scene*/) {
        phase_ = Phase::Playing;
        robots::set_held(player_, false);
        for (const HunterBot& h : hunters_) {
            if (h.released) robots::set_held(h.id, false);
        }
        publish();
    }

    // The win shot: robots::show_win's orbit, but tight enough for our 4 m corridors (its
    // 4 m radius would put the camera inside the walls).
    void show_win_orbit() {
        runtime::CameraShot shot;
        shot.kind = runtime::CameraShot::Kind::Orbit;
        shot.name = "win";
        shot.entity = player_;
        shot.blend = 1.0f;
        shot.distance = kWinOrbitRadius;
        shot.height = 1.2f;
        shot.speed = 25.0f;
        shot.look_height = 0.6f;
        shot.fov = 55.0f;
        runtime::show_camera_shot(shot);
    }

    // Caught! or Cleared!: everything stands still, the score stays, the best is updated.
    void end_run(bool cleared) {
        phase_ = Phase::Over;
        crash::breadcrumb(cleared ? std::string("run cleared")
                                  : "run over: caught by " + caught_by_);
        robots::set_held("", true);
        // The moment (docs/polish-plan.md S4; client only, the results show at once over it):
        // a win circles the player under a burst, a catch punches in (the hit itself is the
        // engine's "tag_hit" effect on the contact, content/fx/tag_hit.fx.json).
        if (cleared) {
            robots::trigger_robot_anim("victory", player_);
            show_win_orbit();
            runtime::play_effect("win_burst", player_);
        } else {
            robots::show_tag_punch(0.6f);
        }
        const int score = board_->score();
        new_best_ = score > g_best_score;
        if (new_best_) g_best_score = score;
        plan_.clear();
        publish();
    }

    // Releases hunters on time and points each at its target for this tick.
    void steer_hunters(const scene::Scene& scene, const glm::vec3& player) {
        RT_PERF_ZONE("hunters");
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
        const int platforms = board_ ? static_cast<int>(board_->spots().size()) : 0;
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
                       ",\"spawn\":\"" + spawn_ + "\"" +
                       ",\"platforms\":" + std::to_string(platforms) + "}");
    }

    // The hunter markers (docs/markers.md, content/ui/markers.tsx): for each hunter its
    // direction from the camera (degrees, + right), how far it is along the rails (metres),
    // whether a wall hides it and whether it's close and coming; `pulse` flips for the danger
    // glow. Sent every kMarkTicks ticks in play, only hunters within kMarkSendRadius (the
    // engine skips a model that didn't change) (docs/perf-plan.md P1).
    void publish_marks(const scene::Scene& scene, const scene::Entity& player) {
        RT_PERF_ZONE("marks");
        if (!paths_) return;
        const glm::vec2 at(player.transform.position.x, player.transform.position.z);
        const glm::vec2 forward = ground_heading(player);
        last_distance_.resize(hunters_.size(), -1.0f);
        // The badges follow the camera the game is drawn with (framing box, speed FOV, zones,
        // tall-phone FOV: engine M34), else the default rig behind the player.
        const std::optional<runtime::CameraView> cam = runtime::game_camera();
        const float fov = cam ? cam->fov_y_degrees : 60.0f;
        std::string out = "{\"pulse\":" + std::string((ticks_ / kPulseTicks) % 2 ? "true" : "false") +
                          ",\"fov\":" + number(fov, 1) + ",\"list\":[";
        bool first = true;
        for (size_t i = 0; i < hunters_.size(); ++i) {
            const scene::Entity* e = scene.find(hunters_[i].id);
            if (!e) continue;
            const glm::vec2 h(e->transform.position.x, e->transform.position.z);
            const HunterMark m = mark_hunter(*paths_, walls_, at, forward, h, last_distance_[i]);
            const glm::vec3 tag = e->transform.position + glm::vec3(0, kTagHeight, 0);
            const glm::vec3 v = cam ? view_space(cam->eye, cam->target, cam->up, tag)
                                    : view_space(player.transform.position, forward, tag);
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
    std::optional<CoinBoard> board_;
    std::optional<RailPaths> paths_;  // Rail distances for the hunter markers.
    std::vector<WallRect> walls_;     // What hides a hunter from the camera.
    std::vector<float> last_distance_;  // Each hunter's rail distance at the last marks.
    std::vector<CoinSpot> spots_;     // The placed platforms (board spots)...
    std::vector<std::string> coins_;  // ...their (body) entities...
    std::vector<std::string> glows_;  // ...and its Glow child.
    std::vector<std::string> ceiling_;  // The ceiling lamp strips (round colour).
    CoinLook coin_look_;              // The platform prefab's meshes.
    int coins_drawn_ = 0;             // Platforms drawn after the last draw_near_coins.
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
