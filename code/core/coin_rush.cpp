#include "core/coin_rush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/bot.hpp"
#include "core/coins.hpp"
#include "core/markers.hpp"
#include "core/maze.hpp"
#include "crash/crash.hpp"
#include "perf/perf.hpp"
#include "robots/core/robot_motion.hpp"
#include "robots/core/robots_module.hpp"
#include "runtime/save_data.hpp"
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

// The coin prefab (content/prefabs/coin.prefab.json: the coin model from tools/coin.py,
// spinning). The coins are placed in the editor (layer "coins", tools/coin_layout.py): every
// instance of this prefab in the scene is one.
constexpr const char* kCoinPrefab = "prefabs/coin.prefab.json";
// The opponent: the robot of this name in the scene (layer "robots", prefab bot.prefab.json).
constexpr const char* kBotName = "Bot";
// The pickup: a burst and the coin sound (content/fx/platform_yellow.fx.json, coin_pickup_<n>.fx.json
// from tools/coin_sound.py). Your coins taken in quick succession climb a scale (a combo): the
// next one within kComboTicks plays one step higher, up to kComboSteps; a pause starts it again.
// The bot's coins: its own softer, lower sound, heard from where it is, and an orange burst.
constexpr const char* kPickupBurst = "platform_yellow";
constexpr const char* kPickupSound = "coin_pickup_";  // + 1 .. kComboSteps.
constexpr const char* kBotPickupSound = "coin_pickup_bot";
constexpr int64_t kComboTicks = 36;  // 0.6 s: coins are 2.5 m apart, 0.26 s at full speed.
constexpr int kComboSteps = 8;
// The race's last stretch (docs/feel.md "Moments"): when this many coins are left the HUD says so,
// the music changes to the faster track and the coins-left count pulses.
constexpr int kFinalStretch = 20;
// A lead change ("You take the lead" / "Bot takes the lead"): a callout under the next-turn
// arrow for kCalloutTicks and a stinger; at most one every kLeadCueGap ticks (a close race
// flips back and forth), and none in the first kLeadCueStart ticks (the first coins).
constexpr int64_t kCalloutTicks = 100;
constexpr int64_t kLeadCueGap = 150;
constexpr int64_t kLeadCueStart = 180;
// You count as standing in the bot's way below this speed (m/s): parked at an intersection or
// stopped after a bounce. The bot then avoids the legs that lead into you (bot.hpp Blocked).
constexpr float kParkedSpeed = 0.5f;
// Wins in a row, kept on the device (engine save data, M38): {"streak": n, "best": m}.
constexpr const char* kStreakSave = "race";

// The run flow (docs/run-flow.md): the menu (a hidden robot drives round the maze under the
// follow camera), the race, pause, and the results with Play Again.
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

// The menu (Vlad, Dec 3 2026): a hidden robot of its own, the "Menu Bot"
// (content/prefabs/menu_bot.prefab.json: dissolved, silent, in your robot's contact group),
// drives round the maze taking random exits, and the engine's follow camera follows it. Not
// slower than 6.5 m/s: the follow camera's trail only grows at 10 cm a tick (engine request #20,
// docs/engine-requests/follow-camera-slow-robots.md).
constexpr const char* kMenuBotPrefab = "prefabs/menu_bot.prefab.json";
constexpr float kMenuSpeed = 6.6f;
// No shadow under a hidden robot (engine request #19): this model (tools/menu_bot_model.py) is
// one tiny triangle 3 m under the robot, so the engine's contact shadow lands under the floor.
constexpr const char* kNoShadowModel = "robots/menu_bot.gltf";
// The menu bot keeps to the middle of the maze: past this many metres from the spawns' centre it
// only takes exits that head back in.
constexpr float kAttractRadius = 14.0f;
// Tap to play: your robot appears on an intersection the menu bot went through at least this far
// behind it (behind the camera), and drives off the way the bot went (straight on if it can,
// up to kBehindStraight back); the camera blends from the bot to you in kMenuToFollow seconds.
constexpr float kBehindCamera = 7.5f;
constexpr float kBehindStraight = 20.0f;
constexpr float kMenuToFollow = 0.5f;
// ... or longer when you start far behind it (the free-flowing track's long rails): the camera
// moves at most about this fast on average, up to kMenuToFollowMax seconds.
constexpr float kFollowBlendSpeed = 24.0f;
constexpr float kMenuToFollowMax = 1.5f;
// Your robot and the bot fade in (dissolve) over these many ticks when a race starts.
constexpr int64_t kPlayerFadeTicks = 15;  // 0.25 s.
constexpr int64_t kBotFadeTicks = 36;     // 0.6 s.
// The win orbit's radius: inside a 4 m corridor with the robot in the middle.
constexpr float kWinOrbitRadius = 1.6f;
// Coins farther than this from the camera's robot aren't drawn: the far side of the park
// (the open level shows most of the maze; coins are cheap instanced draws).
constexpr float kCoinDrawDistance = 60.0f;
// The bot's badge (content/ui/markers.tsx) is sent every this many ticks, within this distance.
constexpr int64_t kMarkTicks = 2;
constexpr float kMarkSendRadius = 80.0f;

// The way of the player's queued premove ("left early" -> "left"; "" = none).
std::string plan_way(const std::string& plan) {
    const size_t space = plan.find(' ');
    return space == std::string::npos ? plan : plan.substr(0, space);
}

// The wall boxes of the maze ("Wall NN" cubes, not rotated) on the ground plane that hide the
// bot from the camera: only boxes taller than kHidingHeight. In the Park circuit (Dec 8 2026)
// the boxes are 0.1 m lawns, so nothing hides it; a level with real walls gets the check back.
constexpr float kHidingHeight = 1.5f;
std::vector<WallRect> wall_rects(const scene::Scene& scene) {
    std::vector<WallRect> walls;
    for (const scene::Entity& e : scene.entities) {
        if (e.name.rfind("Wall ", 0) != 0 || !e.mesh || e.mesh->mesh != "cube") continue;
        if (2.0f * std::abs(e.transform.scale.y) < kHidingHeight) continue;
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

// A whole number field of a small flat JSON object ({"streak":3,"best":5}); 0 when missing.
int json_int(const std::string& json, const std::string& key) {
    const size_t at = json.find("\"" + key + "\"");
    if (at == std::string::npos) return 0;
    const size_t colon = json.find(':', at);
    if (colon == std::string::npos) return 0;
    return std::atoi(json.c_str() + colon + 1);
}

// What the bot's driver sees (written by the Run each tick, read in the Robots tick): which
// coins are still out and where you are.
struct Sight {
    std::vector<bool> out;
    glm::vec3 you{0.0f};
    Blocked blocked;  // Where you stand still in its way.
};

// Coin Rush (docs/gameplay.md): you and the bot race round the maze for its coins; whoever
// reaches a coin first takes it. When the last coin is gone the race is over: more coins wins.
// The session opens on the menu (no robots to be seen, the follow camera roams behind a hidden
// robot). Tap to play: your robot appears behind the camera and keeps rolling, the bot appears
// on the spawn farthest from you and goes for the coins.
class Run : public runtime::Instance {
public:
    Run(scene::Scene& scene, std::optional<Maze> maze) : maze_(std::move(maze)) {
        for (const scene::Entity& e : scene.entities) {
            const robots::Robot* robot = find_component<robots::Robot>(e);
            if (!robot) continue;
            if (robot->player && player_.empty()) {
                player_ = e.id;
                player_speed_ = robot->top_speed;
                player_group_ = robot->contact_group;
            } else if (!robot->player && e.name == kBotName && bot_.empty()) {
                bot_ = e.id;
                bot_port_ = robot->start_port;
                bot_group_ = robot->contact_group;
            }
        }
        // In one contact group the bot drives through you: nothing to go round.
        bot_passes_you_ = !player_group_.empty() && player_group_ == bot_group_;
        load_streak();
        if (maze_) {
            map_.build(maze_->graph);
            find_coins(scene);
            board_.emplace(spots_);
            paths_.emplace(maze_->graph);
            walls_ = wall_rects(scene);
            int found = 0;
            for (const std::string& id : maze_->spawns) {
                if (const rails::Node* n = maze_->graph.find_node(id)) {
                    centre_ += glm::vec2(n->data.position.x, n->data.position.z);
                    ++found;
                }
            }
            if (found > 0) centre_ /= static_cast<float>(found);
            start_bot();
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
        perf::set_counter("coins_drawn", coins_drawn_);
        perf::set_counter("coins_left", board_->left());
        if (follow_cut_) {  // Shots are shown from ticks (the constructor is too early).
            follow_cut_ = false;
            robots::show_follow(0.0f);
        }
        if (phase_ == Phase::Menu) {
            if (spawn_bot_) spawn_menu_bot(scene);
            return;
        }
        if (appear_ < kBotFadeTicks) appear(scene);
        if (phase_ != Phase::Playing) return;
        ++ticks_;
        if (launching_) {  // Your robot is off the way the menu bot went: swipes steer it now.
            const scene::Entity* p = scene.find(player_);
            const robots::RailRider* rr = p ? find_component<robots::RailRider>(*p) : nullptr;
            if ((rr && rr->node.empty()) || ticks_ > 120) {
                robots::set_driver(player_, {});
                launching_ = false;
            }
        }
        const scene::Entity* player = scene.find(player_);
        if (!player) return;
        const scene::Entity* bot = scene.find(bot_);
        if (ticks_ % kMarkTicks == 0) publish_marks(*player, bot);
        const robots::RailRider* rider = find_component<robots::RailRider>(*player);
        std::string plan = rider ? plan_way(rider->plan) : "";
        bool changed = plan != plan_;
        plan_ = std::move(plan);
        // You first: a coin both reach on the same tick is yours.
        const bool took = take_coins(scene, board_->collect(player->transform.position), true);
        const bool bot_took = bot && take_coins(scene, board_->collect(bot->transform.position), false);
        changed |= took || bot_took;
        sight_->out = board_->out_flags();
        sight_->you = player->transform.position;
        sight_->blocked = rider ? blocked_by(*rider) : Blocked{};
        if (board_->done()) {
            end_race(you_win(your_coins_, bot_coins_));
            return;
        }
        if (took || bot_took) changed |= race_moments();
        if (!callout_.empty() && ticks_ >= callout_until_) {
            callout_.clear();
            changed = true;
        }
        if (changed) publish();
    }

    // The UI's buttons: "play" (start screen, results, pause), "pause", "resume", "menu".
    void ui_request(scene::Scene& scene, const std::string& name,
                    const std::string& /*json*/) override {
        if (name == "play" &&
            (phase_ == Phase::Menu || phase_ == Phase::Over || phase_ == Phase::Paused)) {
            new_race(scene);
        } else if (name == "pause" && phase_ == Phase::Playing) {
            pause();
        } else if (name == "resume" && phase_ == Phase::Paused) {
            resume();
        } else if (name == "menu" && (phase_ == Phase::Over || phase_ == Phase::Paused)) {
            enter_menu(scene);
            publish();
        }
    }

    // Desktop shortcuts: Space / Enter = Play (Again), Escape / P = pause and resume.
    void key(scene::Scene& scene, const runtime::KeyEvent& event) override {
        if (event.key == "Space" || event.key == "Return") {
            if (phase_ == Phase::Menu || phase_ == Phase::Over) new_race(scene);
        } else if (event.key == "Escape" || event.key == "P") {
            if (phase_ == Phase::Playing) {
                pause();
            } else if (phase_ == Phase::Paused) {
                resume();
            }
        }
    }

private:
    // The bot's brain as its driver (bot.hpp): at each intersection the exit with the most coins
    // ahead. Its speed: a share of yours.
    void start_bot() {
        sight_ = std::make_shared<Sight>();
        sight_->out = board_->out_flags();
        if (bot_.empty()) return;
        routes_ = std::make_shared<const CoinRoutes>(map_, spots_);
        const std::shared_ptr<const Sight> sight = sight_;
        const std::shared_ptr<const CoinRoutes> routes = routes_;
        robots::set_driver(bot_, [sight, routes](const robots::DriveRequest& r) {
            return choose_bot_swipe(*r.map, *routes, r.node, r.entry, sight->out, sight->you, {},
                                    sight->blocked);
        });
        robots::set_top_speed(bot_, player_speed_ * kBotSpeedShare);
    }

    // The coins placed in the scene (prefab instances, in name order): one board spot each.
    void find_coins(scene::Scene& scene) {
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
            if (e->mesh && !coin_mesh_) coin_mesh_ = *e->mesh;  // The look as the prefab has it.
        }
        if (!coin_mesh_) {  // A scene made in a test, with no content folder.
            scene::Mesh m;
            m.mesh = "models/coin/coin.glb";
            m.material = "materials/coin_yellow.material.json";
            coin_mesh_ = m;
        }
    }

    // Coins just taken: gone from the scene, a burst and the pickup sound, counted for whoever
    // took them. Yours climb the combo scale; the bot's sound softer, from where it is. True when
    // there were any.
    bool take_coins(scene::Scene& scene, const std::vector<int>& taken, bool yours) {
        for (int i : taken) {
            scene::Entity* coin = scene.find(coins_[static_cast<size_t>(i)]);
            if (!coin) continue;
            coin->mesh.reset();
            const glm::vec3 at = coin->transform.position;
            if (yours) {
                combo_ = last_pickup_ >= 0 && ticks_ - last_pickup_ <= kComboTicks
                             ? std::min(combo_ + 1, kComboSteps - 1)
                             : 0;
                last_pickup_ = ticks_;
                runtime::play_effect(kPickupBurst, "", at);
                runtime::play_effect(kPickupSound + std::to_string(combo_ + 1), "", at);
            } else {
                runtime::EffectParams orange;
                orange.tint = glm::vec4(1.0f, 0.55f, 0.25f, 1.0f);
                runtime::play_effect(kPickupBurst, "", at, orange);
                runtime::play_effect(kBotPickupSound, "", at);
            }
        }
        (yours ? your_coins_ : bot_coins_) += static_cast<int>(taken.size());
        return !taken.empty();
    }

    // Where you stand in the bot's way: parked on a node, or stopped on a rail (a bounce).
    Blocked blocked_by(const robots::RailRider& rider) const {
        Blocked b;
        if (bot_passes_you_ || std::abs(rider.speed) >= kParkedSpeed) return b;
        if (!rider.node.empty()) {
            b.node = map_.find_node(rider.node);
        } else {
            b.rail = rider.rail;
        }
        return b;
    }

    // After coins were taken: the final stretch starts, the lead changes hands. True when the
    // model changed.
    bool race_moments() {
        bool changed = false;
        bool final_now = false;
        if (!final_ && board_->left() <= kFinalStretch) {
            final_ = final_now = changed = true;
            callout("Final " + std::to_string(board_->left()) + " coins");
        }
        const int leader = your_coins_ > bot_coins_ ? 1 : bot_coins_ > your_coins_ ? 2 : leader_;
        if (leader != leader_) {
            const bool cue = leader_ != 0 && ticks_ >= kLeadCueStart &&
                             (last_lead_cue_ < 0 || ticks_ - last_lead_cue_ >= kLeadCueGap);
            leader_ = leader;
            changed = true;
            if (cue) {
                last_lead_cue_ = ticks_;
                ++lead_cues_;
                if (!final_now) callout(leader == 1 ? "You take the lead" : "Bot takes the lead");
            }
        }
        return changed;
    }

    void callout(const std::string& text) {
        callout_ = text;
        callout_until_ = ticks_ + kCalloutTicks;
    }

    // The coins still out near the robot the camera follows (on the menu: the menu bot) get
    // their mesh, taken and far ones lose it.
    void draw_near_coins(scene::Scene& scene) {
        const scene::Entity* player = scene.find(player_);
        if (!player) return;
        glm::vec3 at = player->transform.position;
        if (phase_ == Phase::Menu) {
            if (const scene::Entity* bot = scene.find(menu_bot_)) at = bot->transform.position;
        }
        int drawn = 0;
        for (size_t i = 0; i < coins_.size(); ++i) {
            scene::Entity* coin = scene.find(coins_[i]);
            if (!coin) continue;
            const bool show = board_->out(static_cast<int>(i)) &&
                              glm::length(coin->transform.position - at) < kCoinDrawDistance;
            if (show && !coin->mesh) coin->mesh = coin_mesh_;
            if (!show && coin->mesh) coin->mesh.reset();
            drawn += show ? 1 : 0;
        }
        coins_drawn_ = drawn;
    }

    // The menu: no robots to be seen, the camera roams behind the menu bot (spawned on the next
    // tick). Your robot and the bot are held and invisible (dissolved), the bot at its home
    // corner (its Robot.start_node), every coin out again.
    void enter_menu(scene::Scene& scene) {
        phase_ = Phase::Menu;
        robots::set_held("", true);
        if (!bot_.empty()) {
            robots::place_robot(bot_, "", bot_port_);
            set_dissolve(scene, bot_, 1.0f);
            set_shadowless(scene, bot_, true);
        }
        set_dissolve(scene, player_, 1.0f);
        set_shadowless(scene, player_, true);
        robots::set_driver(player_, {});
        robots::set_top_speed(player_, player_speed_);
        launching_ = false;
        plan_.clear();
        reset_board();
        rng_ = static_cast<uint32_t>(clock_ * 2654435761u) ^ (++menus_ * 40503u) ^ 0x9e3779b9u;
        spawn_ = place_player();
        spawn_bot_ = true;
        if (board_) draw_near_coins(scene);
    }

    void reset_board() {
        if (!board_) return;
        board_.emplace(spots_);
        your_coins_ = 0;
        bot_coins_ = 0;
        if (sight_) sight_->out = board_->out_flags();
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

    // The bot parked on the spawn farthest from `you` (a node id), facing a random way.
    void place_bot(const std::string& you) {
        if (bot_.empty() || !maze_) return;
        glm::vec3 at(0.0f);
        if (const rails::Node* n = maze_->graph.find_node(you)) at = n->data.position;
        std::string best;
        float far = -1.0f;
        for (const std::string& id : maze_->spawns) {
            const rails::Node* n = maze_->graph.find_node(id);
            if (!n || id == you) continue;
            const float d = glm::distance(glm::vec2(n->data.position.x, n->data.position.z),
                                          glm::vec2(at.x, at.z));
            if (d > far) {
                far = d;
                best = id;
            }
        }
        const int node = map_.find_node(best);
        if (node < 0) {
            robots::place_robot(bot_, "", bot_port_);  // Its home corner.
            return;
        }
        const int ports = static_cast<int>(map_.nodes()[static_cast<size_t>(node)].node->ports.size());
        robots::place_robot(bot_, best, static_cast<int>(next_random() % std::max(ports, 1)));
        bot_spawn_ = best;
    }

    // Dissolve a robot (1 = invisible; its MaterialEffect covers its rig, engine M27). While
    // hidden its model is kNoShadowModel, so no contact shadow shows under it.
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

    // Tap to play: every coin out, 0 : 0. From the menu your robot appears behind the camera
    // and drives off after the menu bot (start_behind_menu_bot); Play Again starts on a random
    // central spawn, parked (swipe to go). The bot appears on the spawn farthest from you and
    // goes at once.
    void new_race(scene::Scene& scene) {
        if (!board_) return;
        const bool from_menu = phase_ == Phase::Menu;
        reset_board();
        robots::set_held("", true);
        set_shadowless(scene, player_, false);
        ++runs_;
        robots::set_driver(player_, {});
        robots::set_top_speed(player_, player_speed_);
        launching_ = false;
        if (from_menu) start_behind_menu_bot(scene);
        if (!from_menu) {
            rng_ ^= static_cast<uint32_t>(clock_ * 2246822519u) ^ (runs_ * 3266489917u);
            spawn_ = place_player();
            set_dissolve(scene, player_, 1.0f);
            follow_cut_ = true;  // Back from the pause or the win orbit.
        }
        place_bot(spawn_);
        if (!bot_.empty()) {
            set_dissolve(scene, bot_, 1.0f);
            set_shadowless(scene, bot_, false);
            robots::set_top_speed(bot_, player_speed_ * kBotSpeedShare);
            robots::set_held(bot_, false);
        }
        robots::set_held(player_, false);
        draw_near_coins(scene);
        ticks_ = 0;
        appear_ = 0;
        combo_ = 0;
        last_pickup_ = -1;
        leader_ = 0;
        last_lead_cue_ = -1;
        final_ = false;
        callout_.clear();
        if (sight_) sight_->blocked = {};
        won_ = false;
        new_best_ = false;
        plan_.clear();
        phase_ = Phase::Playing;
        crash::breadcrumb("race " + std::to_string(runs_) + " started at " + spawn_);
        publish();
    }

    // Tap to play from the menu: your robot on an intersection the menu bot went through at
    // least kBehindCamera metres behind it (one it went straight over if there is one within
    // kBehindStraight, else the newest; else the oldest it remembers), arriving the same way,
    // launched the way the bot went; the menu bot goes and the camera blends to you.
    void start_behind_menu_bot(scene::Scene& scene) {
        const scene::Entity* bot = scene.find(menu_bot_);
        const Roam::Step* from = nullptr;
        float blend = kMenuToFollow;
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
            float path = 0.0f;
            glm::vec3 prev = at;
            const Roam::Step* first = nullptr;
            const Roam::Step* straight = nullptr;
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
            if (bot) {  // Long rails put you far behind: a longer blend, never a jump.
                const glm::vec3 d = from->position - bot->transform.position;
                blend = std::clamp(glm::length(glm::vec2(d.x, d.z)) / kFollowBlendSpeed, kMenuToFollow,
                                   kMenuToFollowMax);
            }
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
        robots::show_follow(blend);
    }

    // The first ticks of a race: your robot (0.25 s) and the bot (0.6 s) fade in.
    void appear(scene::Scene& scene) {
        ++appear_;
        const auto fade = [&](int64_t ticks) {
            return 1.0f - std::min(1.0f, static_cast<float>(appear_) / static_cast<float>(ticks));
        };
        set_dissolve(scene, player_, fade(kPlayerFadeTicks));
        if (!bot_.empty()) set_dissolve(scene, bot_, fade(kBotFadeTicks));
    }

    void pause() {
        phase_ = Phase::Paused;
        robots::set_held("", true);
        publish();
    }

    void resume() {
        phase_ = Phase::Playing;
        robots::set_held(player_, false);
        if (!bot_.empty()) robots::set_held(bot_, false);
        publish();
    }

    // The end shot: an orbit tight enough for our 4 m corridors, round the winner.
    void show_win_orbit(const std::string& winner) {
        runtime::CameraShot shot;
        shot.kind = runtime::CameraShot::Kind::Orbit;
        shot.name = "win";
        shot.entity = winner;
        shot.blend = 1.0f;
        shot.distance = kWinOrbitRadius;
        shot.height = 1.2f;
        shot.speed = 25.0f;
        shot.look_height = 0.6f;
        shot.fov = 55.0f;
        runtime::show_camera_shot(shot);
    }

    // The last coin is gone: everything stands still, the winner does its victory spin under
    // the camera's orbit, wins in a row are counted and saved.
    void end_race(bool you_won) {
        phase_ = Phase::Over;
        won_ = you_won;
        crash::breadcrumb(std::string("race over: ") + (you_won ? "won " : "lost ") +
                          std::to_string(your_coins_) + "-" + std::to_string(bot_coins_));
        robots::set_held("", true);
        const std::string winner = you_won || bot_.empty() ? player_ : bot_;
        robots::trigger_robot_anim("victory", winner);
        show_win_orbit(winner);
        // Win: bursts over you (and the win stinger, audio.tsx). Lose: the picture drains of
        // colour for a moment while the camera circles the bot (and the lose stinger).
        runtime::play_effect(you_won ? "win_burst" : "race_lost", player_);
        callout_.clear();
        streak_ = you_won ? streak_ + 1 : 0;
        new_best_ = you_won && streak_ > best_streak_;
        best_streak_ = std::max(best_streak_, streak_);
        save_streak();
        plan_.clear();
        publish();
    }

    void load_streak() {
        if (const std::optional<std::string> json = runtime::load_data(kStreakSave)) {
            streak_ = std::max(0, json_int(*json, "streak"));
            best_streak_ = std::max(streak_, json_int(*json, "best"));
        }
    }

    void save_streak() const {
        if (runtime::save_folder().empty()) return;  // Tests, rt: nowhere to keep it.
        runtime::save_data(kStreakSave, "{\"streak\":" + std::to_string(streak_) +
                                            ",\"best\":" + std::to_string(best_streak_) + "}");
    }

    void publish() const {
        const int total = board_ ? board_->total() : 0;
        const int left = board_ ? board_->left() : 0;
        const auto flag = [](bool b) { return b ? "true" : "false"; };
        runtime::set_ui_model(
            "run", "{\"phase\":\"" + std::string(phase_name(phase_)) + "\"" +
                       ",\"you\":" + std::to_string(your_coins_) +
                       ",\"bot\":" + std::to_string(bot_coins_) +
                       ",\"coins\":" + std::to_string(total) +
                       ",\"coins_left\":" + std::to_string(left) + ",\"won\":" + flag(won_) +
                       ",\"has_bot\":" + flag(!bot_.empty()) +
                       ",\"streak\":" + std::to_string(streak_) +
                       ",\"best_streak\":" + std::to_string(best_streak_) +
                       ",\"new_best\":" + flag(new_best_) + ",\"plan\":\"" + plan_ + "\"" +
                       ",\"final\":" + flag(final_) +
                       ",\"lead\":\"" + (leader_ == 1 ? "you" : leader_ == 2 ? "bot" : "") + "\"" +
                       ",\"lead_cues\":" + std::to_string(lead_cues_) +
                       ",\"callout\":\"" + callout_ + "\"" +
                       ",\"spawn\":\"" + spawn_ + "\"" + ",\"bot_spawn\":\"" + bot_spawn_ +
                       "\"}");
    }

    // The bot's badge (docs/markers.md, content/ui/markers.tsx): its place in the camera's view,
    // how far it is along the rails and whether a wall hides it. Model "hunter_marks" (name kept).
    void publish_marks(const scene::Entity& player, const scene::Entity* bot) {
        RT_PERF_ZONE("marks");
        if (!paths_) return;
        std::string out = "{\"pulse\":false";
        const std::optional<runtime::CameraView> cam = runtime::game_camera();
        out += ",\"fov\":" + number(cam ? cam->fov_y_degrees : 60.0f, 1) + ",\"list\":[";
        if (bot) {
            const glm::vec2 at(player.transform.position.x, player.transform.position.z);
            const glm::vec2 forward = ground_heading(player);
            const glm::vec2 b(bot->transform.position.x, bot->transform.position.z);
            const HunterMark m = mark_hunter(*paths_, walls_, at, forward, b, bot_distance_);
            bot_distance_ = m.distance;
            const glm::vec3 tag = bot->transform.position + glm::vec3(0, kTagHeight, 0);
            const glm::vec3 v = cam ? view_space(cam->eye, cam->target, cam->up, tag)
                                    : view_space(player.transform.position, forward, tag);
            if (m.distance <= kMarkSendRadius) {
                out += "{\"name\":\"" + bot->name + "\",\"vx\":" + number(v.x, 2) +
                       ",\"vy\":" + number(v.y, 2) + ",\"vz\":" + number(v.z, 2) +
                       ",\"d\":" + number(m.distance, 0) + ",\"seen\":" + (m.seen ? "true" : "false") +
                       ",\"danger\":false}";
            }
        }
        out += "]}";
        runtime::set_ui_model("hunter_marks", out);
    }

    std::optional<Maze> maze_;
    std::optional<CoinBoard> board_;
    std::optional<RailPaths> paths_;  // Rail distances for the bot's badge.
    std::vector<WallRect> walls_;     // What hides the bot from the camera.
    float bot_distance_ = -1.0f;      // The bot's rail distance at the last badge.
    std::vector<CoinSpot> spots_;     // The placed coins (board spots)...
    std::vector<std::string> coins_;  // ...and their entities.
    std::optional<scene::Mesh> coin_mesh_;  // The coin prefab's mesh.
    int coins_drawn_ = 0;
    std::string player_;          // Your robot's entity.
    float player_speed_ = 9.8f;   // Its top speed (the bot's is a share of it).
    std::string bot_;             // The bot's entity ("" = none in the scene).
    int bot_port_ = 0;            // Its Robot.start_port (parked at home on the menu).
    std::string bot_spawn_;       // Where it started this race.
    std::string player_group_, bot_group_;  // Their Robot.contact_group...
    bool bot_passes_you_ = false;           // ...the same one: no contacts between you.
    std::shared_ptr<Sight> sight_;                 // What its driver sees...
    std::shared_ptr<const CoinRoutes> routes_;     // ...and the coins on each rail.
    int your_coins_ = 0;
    int bot_coins_ = 0;
    int streak_ = 0;       // Races won in a row (saved).
    int best_streak_ = 0;  // The most ever (saved).
    bool won_ = false;
    bool new_best_ = false;
    Phase phase_ = Phase::Menu;
    int64_t clock_ = 0;  // Ticks since the session started (the spawn's seed).
    uint32_t runs_ = 0;  // Races started in this session.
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
    robots::RailMap map_;           // The maze's rails.
    glm::vec2 centre_{0.0f};        // The middle of the spawns (x, z): the menu keeps near it.
    bool follow_cut_ = false;       // Cut to the follow camera on the next tick.
    std::string menu_bot_;          // The menu bot's entity ("" = none).
    std::shared_ptr<Roam> roam_;    // Its driver's state (the way it went).
    std::map<std::string, std::string> own_models_;  // Robot.model of the robots made shadowless.
    bool spawn_bot_ = false;        // Spawn the menu bot on the next tick.
    bool launching_ = false;        // Your robot drives off after the menu bot's way.
    uint32_t rng_ = 1;
    uint32_t menus_ = 0;
    int64_t appear_ = 0;  // Ticks since the race started (the fade-in).
    int64_t ticks_ = 0;   // Race ticks.
    std::string plan_;    // Your queued premove: up / left / right / down.
    int combo_ = 0;              // Your pickup combo: 0 .. kComboSteps - 1 (the sound's step).
    int64_t last_pickup_ = -1;   // The race tick of your last coin.
    int leader_ = 0;             // Who leads: 0 nobody yet, 1 you, 2 the bot (ties keep it).
    int64_t last_lead_cue_ = -1; // The race tick of the last lead-change cue.
    int lead_cues_ = 0;          // Lead-change cues in this session (the UI plays one per new).
    bool final_ = false;         // The final stretch (kFinalStretch coins left) has begun.
    std::string callout_;        // The HUD's callout under the arrow ("" = none)...
    int64_t callout_until_ = 0;  // ...until this race tick.
    std::string spawn_;   // The node you started this race on.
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
