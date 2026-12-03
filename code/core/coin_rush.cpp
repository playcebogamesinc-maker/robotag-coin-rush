#include "core/coin_rush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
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
#include "robots/core/robot_motion.hpp"
#include "robots/core/robots_module.hpp"
#include "runtime/session.hpp"
#include "scene/hierarchy.hpp"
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
// The ceiling lamp prefabs' real-time light in the round's colour (tools/environment.py).
constexpr const char* kRoundLight = "Round Light";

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

// A lit platform's light (the prefab's "Light", real-time; Vlad, Dec 3 2026): this bright in
// the round's colour, off (0: not drawn at all) while the platform is dark or far.
constexpr float kPlatformLight = 0.3f;

void set_light(scene::Entity* light, const Level* lit) {
    if (!light || !light->point_light) return;
    const float intensity = lit ? kPlatformLight : 0.0f;
    if (light->point_light->intensity != intensity) light->point_light->intensity = intensity;
    if (lit) light->point_light->color = glm::vec3(lit->light[0], lit->light[1], lit->light[2]);
}

// A platform as drawn: the body, and the glow dark or lit in a level's colour with its light.
// Only what changed is written (this runs for the near platforms every 0.1 s).
void show_coin(scene::Entity& body, scene::Entity* glow, scene::Entity* light, const CoinLook& look,
               const Level* lit) {
    if (!body.mesh) body.mesh = look.body;
    set_light(light, lit);
    if (!glow) return;
    const char* material = lit ? lit->material : kPlatformOff;
    if (!glow->mesh) glow->mesh = look.glow;
    if (glow->mesh->material != material) glow->mesh->material = material;
}

void hide_coin(scene::Entity& body, scene::Entity* glow, scene::Entity* light) {
    body.mesh.reset();
    if (glow) glow->mesh.reset();
    set_light(light, nullptr);
}

// The best score so far. Kept while the app runs (Play Again, the editor's Play / Stop); saving
// it on the phone waits for the engine's save data (docs/engine-requests/save-data.md).
int g_best_score = 0;

// The run flow (docs/run-flow.md): the menu (your robot drives round the deck by itself,
// invisible, under the follow camera), play, pause, and the results screen with Play Again.
enum class Phase { Menu, Playing, Paused, Over };

const char* phase_name(Phase phase) {
    switch (phase) {
        case Phase::Menu:
            return "menu";
        case Phase::Playing:
            return "playing";
        case Phase::Paused:
            return "paused";
        case Phase::Over:
            return "over";
    }
    return "menu";
}

// The menu (Vlad, Dec 3 2026: "spawn an invisible robot that will move around the level and
// camera will follow him"): a hidden robot of its own, the "Menu Bot"
// (content/prefabs/menu_bot.prefab.json: dissolved, silent, in your robot's contact group so the
// two pass through each other), drives round the deck at this speed taking random exits, and the
// engine's follow camera follows it (a Follow shot naming it), so the camera moves exactly as
// it does behind you in play: over the rails, through the junction curves, the robot's place
// in the middle of the screen. Calmer than play (Vlad): 7 m/s instead of your 9.8, and its own
// camera document (robots/menu.camera.json: softer smoothing, no turn toward junctions, no
// widening with speed, no framing box). Not slower: the follow camera's trail over the rails
// only grows when a robot drives at least 10 cm a tick (6 m/s), so a slower menu bot (it had
// 4 m/s) left the camera on a line to its spawn, through the walls (engine request #20,
// docs/engine-requests/follow-camera-slow-robots.md).
constexpr const char* kMenuBotPrefab = "prefabs/menu_bot.prefab.json";
constexpr float kMenuSpeed = 6.6f;  // m/s; not below 6.5 until engine request #20.
// No shadow under a hidden robot (Vlad: "I see the shadow from the menu robot"). The engine draws
// a contact shadow under every robot, even a dissolved one (engine request #19), at the bottom
// of its first draw; this model (tools/menu_bot_model.py) is one tiny triangle 3 m under the
// robot, so that shadow lands under the floor. The menu bot always has it; your robot and the
// hunters get it while the menu hides them.
constexpr const char* kNoShadowModel = "robots/menu_bot.gltf";
// It keeps to the middle of the maze: past this many metres from the spawns' centre it only
// takes exits that head back in, so a run starts central, far from the hunters' corners.
constexpr float kAttractRadius = 14.0f;
// Tap to play: your robot appears on an intersection the menu bot went through at least this
// far behind it along its path (behind the camera, which rides 6 m back), arriving the same way,
// and drives off the way the bot went (straight on if it can: kBehindStraight); the camera
// blends from the bot to you in kMenuToFollow seconds.
constexpr float kBehindCamera = 7.5f;
constexpr float kBehindStraight = 20.0f;  // Up to here an intersection it went straight over wins.
constexpr float kMenuToFollow = 0.5f;
// Your robot and the hunters fade in (dissolve) over these many ticks when a run starts.
constexpr int64_t kPlayerFadeTicks = 15;   // 0.25 s.
constexpr int64_t kHunterFadeTicks = 36;   // 0.6 s.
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

// Coin Rush: the maze (milestone 2), its platforms (the coins, names kept), the round and the
// score (milestone 3), the hunters (milestone 4, docs/hunters.md), the run flow (docs/run-flow.md)
// and the hunter markers (docs/markers.md). The session opens on the menu: no robots to be seen,
// the follow camera roams the deck behind your invisible robot driving itself. Tap to play
// and the robot is yours where it is (it fades in and keeps rolling), the hunters appear at
// home and their release clock starts: each hunter waits at home until its release, scatters to its corner and hunts with its own brain,
// faster each round. A touch from one ("Caught!") or the last platform of round 5 ("Cleared!")
// ends the run: everything stands still and the results show the score and the best.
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
            map_.build(maze_->graph);
            int found = 0;
            for (const std::string& id : maze_->spawns) {
                if (const rails::Node* n = maze_->graph.find_node(id)) {
                    centre_ += glm::vec2(n->data.position.x, n->data.position.z);
                    ++found;
                }
            }
            if (found > 0) centre_ /= static_cast<float>(found);
        }
        runtime::preload_prefab(scene, kMenuBotPrefab);
        enter_menu(scene);
        publish();
    }

    void tick(scene::Scene& scene, float /*dt*/) override {
        RT_PERF_ZONE("coin_rush");  // Inside the frame's "game" zone (overlay, rt render --perf).
        ++clock_;
        if (!board_ || player_.empty()) return;
        if (clock_ % 6 == 0) draw_near_coins(scene);
        perf::set_counter("coins_drawn", coins_drawn_);  // Platforms with a mesh.
        perf::set_counter("coins_left", board_->left());
        if (follow_cut_) {  // Shots are shown from ticks (the constructor is too early).
            follow_cut_ = false;
            robots::show_follow(0.0f);
        }
        if (phase_ == Phase::Menu) {
            if (spawn_bot_) spawn_menu_bot(scene);
            return;
        }
        if (appear_ < kHunterFadeTicks) appear(scene);
        if (phase_ != Phase::Playing) return;
        if (launching_) {  // Your robot is off the way the menu bot went: swipes steer it now.
            const scene::Entity* p = scene.find(player_);
            const robots::RailRider* rr = p ? find_component<robots::RailRider>(*p) : nullptr;
            if ((rr && rr->node.empty()) || ticks_ > 120) {
                robots::set_driver(player_, {});
                launching_ = false;
            }
        }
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
                show_coin(*coin, scene.find(glows_[k]), scene.find(lights_[k]), coin_look_, &lit);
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
            enter_menu(scene);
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
            std::string glow, light;
            for (const scene::Entity& c : scene.entities) {
                if (c.instance != e->id) continue;  // The prefab's parts: the glow and its light.
                if (c.point_light) {
                    light = c.id;
                } else if (c.mesh) {
                    glow = c.id;
                }
            }
            glows_.push_back(std::move(glow));
            lights_.push_back(std::move(light));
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
            set_light(scene.find(lights_[i]), nullptr);
        }
    }

    // The ceiling lamp strips (Env Ceiling Lights, tools/environment.py): one or a few entities;
    // and each lamp's real-time "Round Light" (the lamp prefabs' child).
    void find_ceiling_lights(const scene::Scene& scene) {
        for (const scene::Entity& e : scene.entities) {
            if (e.mesh && e.mesh->mesh.starts_with(kCeilingLightsFolder)) ceiling_.push_back(e.id);
            if (e.point_light && e.name == kRoundLight) round_lights_.push_back(e.id);
        }
    }

    // The strips glow in the current round's colour and the lamps' round lights shine in it (the
    // baked lamp light stays white until the engine can tint it:
    // docs/engine-requests/tinted-baked-lights.md).
    // The ceiling strips and the lamps' real-time lights in the round's colour; `neutral` = white
    // (the menu, Vlad Dec 3 2026: the first round's colour comes on when you tap to play).
    void light_ceiling(scene::Scene& scene, bool neutral = false) {
        const Level& level = board_->level_info();
        const std::string material =
            neutral ? std::string("materials/env/ceiling_light_white.material.json")
                    : ceiling_material(level);
        for (const std::string& id : ceiling_) {
            scene::Entity* e = scene.find(id);
            if (e && e->mesh && e->mesh->material != material) e->mesh->material = material;
        }
        const glm::vec3 colour = neutral ? glm::vec3(1.0f)
                                         : glm::vec3(level.light[0], level.light[1], level.light[2]);
        for (const std::string& id : round_lights_) {
            if (scene::Entity* e = scene.find(id); e && e->point_light) e->point_light->color = colour;
        }
    }

    // The platforms near the player (on the menu: the menu bot) get their meshes (lit or dark),
    // the far ones lose them. Platforms past the fog can't be seen.
    void draw_near_coins(scene::Scene& scene) {
        const scene::Entity* player = scene.find(player_);
        if (!player) return;
        glm::vec3 at = player->transform.position;
        if (phase_ == Phase::Menu) {
            if (const scene::Entity* bot = scene.find(menu_bot_)) at = bot->transform.position;
        }
        const Level lit = board_->level_info();
        int drawn = 0;
        for (size_t i = 0; i < coins_.size(); ++i) {
            scene::Entity* coin = scene.find(coins_[i]);
            if (!coin) continue;
            scene::Entity* glow = scene.find(glows_[i]);
            const bool show = glm::length(coin->transform.position - at) < kCoinDrawDistance;
            if (show) {
                show_coin(*coin, glow, scene.find(lights_[i]), coin_look_,
                          board_->out(static_cast<int>(i)) ? nullptr : &lit);
            } else if (coin->mesh) {
                hide_coin(*coin, glow, scene.find(lights_[i]));
            }
            drawn += show ? 1 : 0;
        }
        coins_drawn_ = drawn;
    }

    // The menu (Vlad, Dec 3 2026): no robots to be seen, the camera roams the deck behind the
    // menu bot (spawned on the next tick). The hunters wait at home and your robot on a central
    // spawn, held and invisible (dissolved).
    void enter_menu(scene::Scene& scene) {
        phase_ = Phase::Menu;
        robots::set_held("", true);
        for (size_t i = 0; i < hunters_.size(); ++i) {
            robots::place_robot(hunters_[i].id, "", hunters_[i].home_port);
            hunters_[i].released = false;
            if (targets_ && i < targets_->size()) (*targets_)[i] = hunters_[i].home;
            set_dissolve(scene, hunters_[i].id, 1.0f);
            set_shadowless(scene, hunters_[i].id, true);
        }
        set_dissolve(scene, player_, 1.0f);
        set_shadowless(scene, player_, true);
        robots::set_driver(player_, {});
        robots::set_top_speed(player_, player_speed_);
        launching_ = false;
        plan_.clear();
        rng_ = static_cast<uint32_t>(clock_ * 2654435761u) ^ (++menus_ * 40503u) ^ 0x9e3779b9u;
        spawn_ = place_player();
        spawn_bot_ = true;
        if (board_) light_ceiling(scene, true);  // White until you tap to play.
    }

    // The menu bot (kMenuBotPrefab) on a random central spawn, driving off with random exits,
    // and the camera following it. Spawned from a tick: spawning moves scene.entities.
    void spawn_menu_bot(scene::Scene& scene) {
        spawn_bot_ = false;
        remove_menu_bot(scene);
        if (!maze_) return;
        const std::string spawn = pick_spawn(*maze_, next_random());
        const int node = map_.find_node(spawn);
        if (node < 0) return;
        const rails::Node& n = *map_.nodes()[static_cast<size_t>(node)].node;
        menu_bot_ = runtime::spawn_prefab(scene, kMenuBotPrefab, n.data.position);
        if (menu_bot_.empty()) return;
        const int ports = static_cast<int>(n.ports.size());
        // Steering for it lands on the Robots system's next tick, after it has found the robot.
        robots::place_robot(menu_bot_, spawn, static_cast<int>(next_random() % std::max(ports, 1)));
        robots::set_top_speed(menu_bot_, kMenuSpeed);
        robots::set_held(menu_bot_, false);  // After any "hold everyone" still on its way.
        roam_ = std::make_shared<Roam>();
        roam_->rng = rng_ ^ 0x5bd1e995u;
        roam_->centre = centre_;
        const std::shared_ptr<Roam> roam = roam_;
        robots::set_driver(menu_bot_, [roam](const robots::DriveRequest& r) {
            return roam->choose(*r.map, r.node, r.entry);
        });
        runtime::CameraShot shot;  // Follow (the default kind), this robot, a cut.
        shot.entity = menu_bot_;
        shot.blend = 0.0f;
        shot.name = "menu";
        runtime::show_camera_shot(shot);
    }

    void remove_menu_bot(scene::Scene& scene) {
        if (!menu_bot_.empty()) runtime::despawn(scene, menu_bot_);
        menu_bot_.clear();
    }

    uint32_t next_random() {
        rng_ = rng_ * 1664525u + 1013904223u;
        return rng_ >> 8;
    }

    // Your robot parked on a random central spawn, facing a random way; the spawn's id.
    std::string place_player() {
        if (!maze_) return "";
        const std::string spawn = pick_spawn(*maze_, next_random());
        const int node = map_.find_node(spawn);
        if (node < 0) return "";
        const int ports = static_cast<int>(map_.nodes()[static_cast<size_t>(node)].node->ports.size());
        robots::place_robot(player_, spawn, static_cast<int>(next_random() % std::max(ports, 1)));
        return spawn;
    }

    // Dissolve a robot (1 = invisible; its MaterialEffect covers its rig, engine M27). Hidden
    // robots still leave the engine's contact shadow under them: engine request #19.
    // While hidden (the menu): the robot's model is kNoShadowModel, so no shadow shows under it;
    // shown: its own model again.
    void set_shadowless(scene::Scene& scene, const std::string& id, bool hidden) {
        scene::Entity* e = scene.find(id);
        if (!e) return;
        for (auto& box : e->module_components) {
            robots::Robot* r = scene::module_component_as<robots::Robot>(*box);
            if (!r) continue;
            if (hidden && r->model != kNoShadowModel) {
                own_models_[id] = r->model;
                r->model = kNoShadowModel;
            } else if (!hidden && r->model == kNoShadowModel) {
                r->model = own_models_[id];
            }
        }
    }

    static void set_dissolve(scene::Scene& scene, const std::string& id, float amount) {
        scene::Entity* e = scene.find(id);
        if (!e) return;
        if (!e->material_effect) e->material_effect = scene::MaterialEffect{};
        e->material_effect->dissolve = std::clamp(amount, 0.0f, 1.0f);
        e->material_effect->dissolve_color = glm::vec3(0.75f, 0.85f, 1.0f);  // A cool white edge.
        e->material_effect->dissolve_edge = 0.04f;
    }

    // Tap to play (Vlad, Dec 3 2026: fast, the robot yours at once): a fresh board on level 1,
    // score 0, the hunters at home with their release clock starting now. From the menu your
    // robot appears behind the camera and drives off after the menu bot, which is taken away,
    // and the camera blends back behind you (start_behind_menu_bot). Restart / Play Again start
    // on a random central spawn, parked (swipe to go).
    void new_run(scene::Scene& scene) {
        if (!board_) return;
        const bool from_menu = phase_ == Phase::Menu;
        board_.emplace(spots_);
        light_ceiling(scene);    // The first round's colour on the ceiling.
        robots::set_held("", true);
        for (size_t i = 0; i < hunters_.size(); ++i) {
            HunterBot& h = hunters_[i];
            h.released = false;  // Held at home until its release (the clock starts now).
            robots::place_robot(h.id, "", h.home_port);
            (*targets_)[i] = h.home;
            set_dissolve(scene, h.id, 1.0f);
            set_shadowless(scene, h.id, false);
        }
        set_shadowless(scene, player_, false);
        set_hunter_speed();
        for (float& d : last_distance_) d = -1.0f;
        ++runs_;
        robots::set_driver(player_, {});
        robots::set_top_speed(player_, player_speed_);
        launching_ = false;
        if (from_menu) start_behind_menu_bot(scene);
        if (!from_menu) {
            rng_ ^= static_cast<uint32_t>(clock_ * 2246822519u) ^ (runs_ * 3266489917u);
            spawn_ = place_player();
            set_dissolve(scene, player_, 1.0f);
            follow_cut_ = true;  // Back from the pause, the catch or the win orbit.
        }
        robots::set_held(player_, false);
        draw_near_coins(scene);  // Every platform dark again.
        ticks_ = 0;
        appear_ = 0;
        caught_ = false;
        caught_by_.clear();
        new_best_ = false;
        plan_.clear();
        player_forward_ = {0.0f, 0.0f, -1.0f};
        last_contact_ = newest_contact();  // Touches from before the run don't count.
        phase_ = Phase::Playing;
        // Crash reports (engine crash/): what the player was doing before a crash.
        crash::breadcrumb("run " + std::to_string(runs_) + " started at " + spawn_);
        crash::set_context("level", "1");
        publish();
    }

    // Tap to play from the menu: your robot on an intersection the menu bot went through at
    // least kBehindCamera metres behind it along its path (one it went straight over if there is
    // one within kBehindStraight, else the newest; else the oldest it remembers), arriving the
    // same way, launched the way the bot went (a driver for that one intersection, dropped once
    // it rolls: then swipes steer it); the bot goes and the camera blends to you.
    void start_behind_menu_bot(scene::Scene& scene) {
        const scene::Entity* bot = scene.find(menu_bot_);
        const Roam::Step* from = nullptr;
        if (bot && roam_ && !roam_->steps.empty()) {
            const auto flat = [](const glm::vec3& a, const glm::vec3& b) {
                return glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z));
            };
            const glm::vec3 at = bot->transform.position;
            const glm::vec3 ahead = -glm::vec3(scene::world_matrix(scene, *bot)[2]);
            const std::deque<Roam::Step>& steps = roam_->steps;
            size_t newest = steps.size();  // One past the newest step behind the bot.
            {  // The driver is asked before an intersection: the newest step can be ahead.
                const glm::vec3 to = steps.back().position - at;
                if (steps.size() > 1 && flat(steps.back().position, at) > 0.5f &&
                    glm::dot(glm::vec2(to.x, to.z), glm::vec2(ahead.x, ahead.z)) > 0.0f) {
                    --newest;
                }
            }
            float path = 0.0f;  // Metres back along the way it drove.
            glm::vec3 prev = at;
            const Roam::Step* first = nullptr;     // The newest far enough back.
            const Roam::Step* straight = nullptr;  // The newest far enough back it went straight over.
            for (size_t i = newest; i-- > 0;) {
                path += flat(prev, steps[i].position);
                prev = steps[i].position;
                if (path < kBehindCamera) continue;
                if (!first) first = &steps[i];
                if (path <= kBehindStraight && steps[i].swipe == robots::Swipe::Up) {
                    straight = &steps[i];
                    break;
                }
            }
            from = straight ? straight : first ? first : &steps.front();
        }
        if (from) {
            spawn_ = from->node;
            robots::place_robot(player_, from->node, from->entry);
            const std::string node = from->node;
            const robots::Swipe way = from->swipe;
            robots::set_driver(player_, [node, way](const robots::DriveRequest& r) -> std::optional<robots::Swipe> {
                if (r.node >= 0 && r.map->nodes()[static_cast<size_t>(r.node)].node->id == node) return way;
                return std::nullopt;
            });
            launching_ = true;
        } else {
            spawn_ = place_player();  // No path yet (tapped at once): a spawn, parked.
        }
        set_dissolve(scene, player_, 1.0f);
        remove_menu_bot(scene);
        robots::show_follow(kMenuToFollow);  // From behind the bot back to behind you.
    }

    // The first ticks of a run: your robot (0.25 s) and the hunters (0.6 s) fade in.
    void appear(scene::Scene& scene) {
        ++appear_;
        const auto fade = [&](int64_t ticks) {
            return 1.0f - std::min(1.0f, static_cast<float>(appear_) / static_cast<float>(ticks));
        };
        set_dissolve(scene, player_, fade(kPlayerFadeTicks));
        for (const HunterBot& h : hunters_) set_dissolve(scene, h.id, fade(kHunterFadeTicks));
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
        const auto flag = [](bool b) { return b ? "true" : "false"; };
        runtime::set_ui_model(
            "run", "{\"score\":" + std::to_string(score) + ",\"level\":" + std::to_string(level) +
                       ",\"coins_left\":" + std::to_string(left) + ",\"won\":" + flag(won) +
                       ",\"caught\":" + flag(caught_) + ",\"caught_by\":\"" + caught_by_ + "\"" +
                       ",\"hunters\":" + std::to_string(hunters_.size()) + ",\"phase\":\"" +
                       phase_name(phase_) + "\"" +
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
    std::vector<std::string> glows_;  // ...its Glow child...
    std::vector<std::string> lights_;  // ...and its Light child ("" = none).
    std::vector<std::string> ceiling_;  // The ceiling lamp strips (round colour)...
    std::vector<std::string> round_lights_;  // ...and the lamps' real-time lights.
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
    // The menu's driver for your invisible robot: random exits (never back), heading back
    // towards the middle once past kAttractRadius from it.
    struct Roam {
        struct Step {  // An intersection it was asked about and the way it chose there.
            std::string node;
            int entry = -1;
            robots::Swipe swipe = robots::Swipe::Up;
            glm::vec3 position{0.0f};
        };
        uint32_t rng = 1;
        glm::vec2 centre{0.0f};
        std::deque<Step> steps;  // Oldest first, the last few.
        std::optional<robots::Swipe> choose(const robots::RailMap& map, int node, int entry) {
            const std::optional<robots::Swipe> w = pick(map, node, entry);
            if (w) {
                const rails::Node& n = *map.nodes()[static_cast<size_t>(node)].node;
                if (!steps.empty() && steps.back().node == n.id && steps.back().entry == entry) steps.pop_back();
                steps.push_back({n.id, entry, *w, n.data.position});
                while (steps.size() > 8) steps.pop_front();
            }
            return w;
        }
        std::optional<robots::Swipe> pick(const robots::RailMap& map, int node, int entry) {
            if (node < 0) return std::nullopt;
            rng = rng * 1664525u + 1013904223u;
            const uint32_t r = rng >> 8;
            robots::Swipe order[3] = {robots::Swipe::Up, robots::Swipe::Left, robots::Swipe::Right};
            std::swap(order[0], order[r % 3]);
            std::swap(order[1], order[1 + (r / 3) % 2]);
            const rails::Node& n = *map.nodes()[static_cast<size_t>(node)].node;
            const glm::vec2 at(n.data.position.x, n.data.position.z);
            const bool far = glm::distance(at, centre) > kAttractRadius;
            for (int pass = 0; pass < 2; ++pass) {
                for (robots::Swipe w : order) {
                    const int exit = map.resolve(node, entry, w);
                    if (exit < 0) continue;
                    if (pass == 0 && far) {
                        const glm::vec3 dir = rails::port_direction(n, exit);
                        if (glm::dot(glm::vec2(dir.x, dir.z), centre - at) <= 0.0f) continue;
                    }
                    return w;
                }
            }
            return robots::Swipe::Up;
        }
    };
    robots::RailMap map_;           // The maze's rails (spawn ports).
    glm::vec2 centre_{0.0f};        // The middle of the spawns (x, z): the menu keeps near it.
    bool follow_cut_ = false;       // Cut to the follow camera on the next tick.
    std::string menu_bot_;          // The menu bot's entity ("" = none).
    std::shared_ptr<Roam> roam_;    // Its driver's state (the way it went).
    std::map<std::string, std::string> own_models_;  // Robot.model of the robots made shadowless.
    bool spawn_bot_ = false;        // Spawn the menu bot on the next tick.
    bool launching_ = false;        // Your robot drives off after the menu bot's way.
    uint32_t rng_ = 1;
    uint32_t menus_ = 0;
    int64_t appear_ = 0;         // Ticks since the run started (the fade-in).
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
