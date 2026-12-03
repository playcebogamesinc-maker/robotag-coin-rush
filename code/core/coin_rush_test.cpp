// coin_rush_test: Coin Rush's start scene loads and plays with the game's code, and its maze
// keeps the layout rules (docs/gameplay.md "The arena", docs/maze.md). Exit code 0 = pass
// (ctest, label game:coin_rush).

#include "core/coin_rush.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "all_modules.hpp"
#include "core/coins.hpp"
#include "core/hunters.hpp"
#include "core/markers.hpp"
#include "core/maze.hpp"
#include "document/game.hpp"
#include "project/project.hpp"
#include "rails/core/rail_bake.hpp"
#include "robots/core/robot_motion.hpp"
#include "robots/core/robots_module.hpp"
#include "runtime/session.hpp"
#include "scene/scene.hpp"

namespace {

int failures = 0;

#define CHECK(cond, ...)                       \
    do {                                       \
        if (!(cond)) {                         \
            std::printf("FAILED %s: ", #cond); \
            std::printf(__VA_ARGS__);          \
            std::printf("\n");                 \
            ++failures;                        \
        }                                      \
    } while (0)

// The latest "run" model a session published ("" = none).
std::string run_model(runtime::Session& session, std::string last = "") {
    for (const auto& [name, json] : session.take_ui_models()) {
        if (name == "run") last = json;
    }
    return last;
}

std::string field(const std::string& json, const std::string& name);

// Taps Play: the run is on at once (Dec 3 2026: no intro); a few ticks for good measure.
std::string start_playing(runtime::Session& session, std::string model = "") {
    session.ui_request("play", "{}");
    for (int i = 0; i < 2; ++i) {
        session.tick();
        model = run_model(session, model);
    }
    return model;
}

// A JSON field's text in a flat model ("" = missing): "score" -> "12", "phase" -> "playing".
std::string field(const std::string& json, const std::string& name) {
    const std::string key = "\"" + name + "\":";
    const size_t at = json.find(key);
    if (at == std::string::npos) return "";
    size_t begin = at + key.size();
    if (json[begin] == '"') {
        ++begin;
        return json.substr(begin, json.find('"', begin) - begin);
    }
    return json.substr(begin, json.find_first_of(",}", begin) - begin);
}

// The run starts on level 1 with a score of 0 and puts its platforms (the coins, docs/platforms.md)
// in the scene, all dark.
void test_run(const scene::Scene& scene, const std::string& content) {
    runtime::Session session;
    session.start(scene, content);
    for (int i = 0; i < 120; ++i) session.tick();
    const std::string model = run_model(session);
    int coins = 0, drawn = 0, instances = 0, lit = 0, ceiling = 0, ceiling_white = 0;
    int lights = 0, lights_on = 0, round_lights = 0, round_white = 0;
    const coin_rush::Level& first = coin_rush::kLevels[0];
    for (const scene::Entity& e : session.scene().entities) {
        if (e.mesh && e.mesh->mesh.starts_with(coin_rush::kCeilingLightsFolder)) {
            ++ceiling;
            ceiling_white +=
                e.mesh->material == "materials/env/ceiling_light_white.material.json" ? 1 : 0;
        }
        if (e.name == "Glow" && e.mesh && e.mesh->material != coin_rush::kPlatformOff) ++lit;
        if (e.name == "Light" && e.point_light) {
            ++lights;
            lights_on += e.point_light->intensity > 0.0f ? 1 : 0;
        }
        if (e.name == "Round Light" && e.point_light) {
            ++round_lights;
            round_white += e.point_light->mode == "realtime" &&
                                   glm::distance(e.point_light->color, glm::vec3(1.0f)) < 1e-3f
                               ? 1
                               : 0;
        }
        if (!e.name.starts_with("Platform ")) continue;
        ++coins;
        drawn += e.mesh ? 1 : 0;
        instances += e.prefab == "prefabs/platform.prefab.json" ? 1 : 0;
    }
    session.stop();
    CHECK(model.starts_with("{\"score\":0,\"level\":1,"), "run model: %s", model.c_str());
    CHECK(coins > 30, "only %d platforms in the running scene", coins);  // 46 (Dec 1 2026).
    // Platform prefab instances (content/prefabs/platform.prefab.json); only the near ones drawn.
    CHECK(instances == coins, "%d of %d platforms are prefab instances", instances, coins);
    CHECK(drawn > 0 && drawn < coins, "%d of %d platforms drawn on the start screen", drawn, coins);
    CHECK(lit == 0, "%d platforms lit before the run", lit);
    // Each platform has its real-time light, off while it's dark (Dec 3 2026).
    CHECK(lights == coins && lights_on == 0, "%d platform lights (%d on) for %d platforms", lights,
          lights_on, coins);
    // On the menu every ceiling lamp's real-time light and strip is white (Vlad, Dec 3 2026)...
    CHECK(round_lights > 50 && round_white == round_lights, "%d of %d lamp round lights white on the menu",
          round_white, round_lights);
    CHECK(ceiling > 0 && ceiling_white == ceiling, "%d of %d ceiling strips white on the menu",
          ceiling_white, ceiling);
    // ...and the first round's colour comes on when you tap to play (tools/environment.py).
    runtime::Session play;
    play.start(scene, content);
    for (int i = 0; i < 30; ++i) play.tick();
    play.ui_request("play", "{}");
    for (int i = 0; i < 5; ++i) play.tick();
    int round_yellow = 0, ceiling_lit = 0;
    for (const scene::Entity& e : play.scene().entities) {
        if (e.mesh && e.mesh->mesh.starts_with(coin_rush::kCeilingLightsFolder)) {
            ceiling_lit += e.mesh->material == coin_rush::ceiling_material(first) ? 1 : 0;
        }
        if (e.name == "Round Light" && e.point_light) {
            const glm::vec3 c = e.point_light->color;
            round_yellow += e.point_light->mode == "realtime" &&
                                    glm::distance(c, glm::vec3(first.light[0], first.light[1], first.light[2])) < 1e-3f
                                ? 1
                                : 0;
        }
    }
    play.stop();
    CHECK(round_yellow == round_lights, "%d of %d lamp round lights yellow in play", round_yellow,
          round_lights);
    CHECK(ceiling_lit == ceiling, "%d of %d ceiling strips in the round colour in play", ceiling_lit,
          ceiling);
}

// Platforms line every rail at even spacing, off the nodes, one rail's in a row, on the track
// and turned along it.
void test_coin_spots(const coin_rush::Maze& maze) {
    const std::vector<coin_rush::CoinSpot> spots = coin_rush::coin_spots(maze.graph);
    rails::BakeCache bakes;
    bakes.update(maze.graph);
    std::map<std::string, std::vector<float>> per_rail;
    for (const coin_rush::CoinSpot& c : spots) per_rail[c.rail].push_back(c.s);
    CHECK(per_rail.size() == maze.graph.edges.size(), "coins on %zu of %zu rails", per_rail.size(),
          maze.graph.edges.size());
    for (const auto& [rail, s] : per_rail) {
        const rails::EdgeBake* bake = bakes.find(rail);
        if (!bake) continue;
        for (size_t i = 1; i < s.size(); ++i) {
            const float gap = s[i] - s[i - 1];
            CHECK(gap > 0.6f * coin_rush::kCoinSpacing && gap < 1.5f * coin_rush::kCoinSpacing,
                  "rail %s: platforms %.2f m apart", rail.c_str(), static_cast<double>(gap));
        }
        // Not on a junction or its entrance: past the curves (junction_radius) + half a platform.
        const rails::Edge* edge = nullptr;
        for (const rails::Edge& e : maze.graph.edges) {
            if (e.id == rail) edge = &e;
        }
        if (!edge) continue;
        for (const auto& [end, at] : {std::pair{edge->from.node, s.front()},
                                      std::pair{edge->to.node, bake->length - s.back()}}) {
            const rails::Node* node = maze.graph.find_node(end);
            CHECK(node && at >= node->data.junction_radius + 0.5f,
                  "rail %s: a platform %.2f m from junction %s", rail.c_str(),
                  static_cast<double>(at), end.c_str());
        }
    }
    for (const rails::Node& n : maze.graph.nodes) {  // Nothing sits on a node (spawns).
        for (const coin_rush::CoinSpot& c : spots) {
            const glm::vec2 d(c.position.x - n.data.position.x, c.position.z - n.data.position.z);
            CHECK(glm::length(d) > coin_rush::kPickupRadius,
                  "coin on rail %s within reach of node %s", c.rail.c_str(), n.id.c_str());
        }
    }
    for (const coin_rush::CoinSpot& c : spots) {
        const rails::EdgeBake* bake = bakes.find(c.rail);
        if (!bake) continue;
        const rails::RailFrame f = bake->at(c.s);
        CHECK(glm::length(c.position - f.position) < 0.01f, "platform on rail %s is off the track",
              c.rail.c_str());
        CHECK(glm::dot(c.forward, f.tangent) > 0.99f, "platform on rail %s isn't along it",
              c.rail.c_str());
    }
    std::printf("coin_rush_test: %zu platforms on %zu rails\n", spots.size(), per_rail.size());
}

// The platforms placed in the editor (layer "platforms", tools/platform_layout.py): plenty of
// them, on the rails' height, none on a junction or its entrance (past the junction curves +
// half a platform).
void test_placed_platforms(const coin_rush::Maze& maze, const scene::Scene& scene) {
    int placed = 0;
    for (const scene::Entity& e : scene.entities) {
        if (e.prefab != "prefabs/platform.prefab.json") continue;
        ++placed;
        const glm::vec3 p = e.transform.position;
        for (const rails::Node& n : maze.graph.nodes) {
            const glm::vec2 d(p.x - n.data.position.x, p.z - n.data.position.z);
            CHECK(glm::length(d) >= n.data.junction_radius + 0.38f,
                  "%s is %.2f m from junction %s", e.name.c_str(),
                  static_cast<double>(glm::length(d)), n.id.c_str());
        }
    }
    CHECK(placed > 100, "only %d platforms placed in the scene", placed);
    std::printf("coin_rush_test: %d platforms placed in the scene\n", placed);
}

// Levels: clearing the board brings every coin back worth double, level 5 wins, a coin is
// picked up only once.
void test_levels(const coin_rush::Maze& maze) {
    coin_rush::CoinBoard board(coin_rush::coin_spots(maze.graph));
    const int n = static_cast<int>(board.spots().size());
    const glm::vec3 first = board.spots()[0].position;
    CHECK(board.collect(first).points == 1, "the first coin isn't worth 1");
    CHECK(board.collect(first).points == 0, "a coin was picked up twice");
    CHECK(board.collect(glm::vec3(1000.0f)).taken.empty(), "a coin out of reach was picked up");
    int expected = 0;
    for (int level = 1; level <= 5; ++level) {
        CHECK(board.level() == level, "level %d, expected %d", board.level(), level);
        CHECK(board.level_info().points == 1 << (level - 1), "level %d is worth %d", level,
              board.level_info().points);
        expected += n << (level - 1);
        bool cleared = false;
        for (int i = 0; i < n; ++i) {
            if (board.out(i))
                cleared |=
                    board.collect(board.spots()[static_cast<size_t>(i)].position).level_cleared;
        }
        CHECK(cleared, "level %d didn't clear", level);
        CHECK(board.score() == expected, "score %d after level %d, expected %d", board.score(),
              level, expected);
        if (level < 5)
            CHECK(board.left() == n, "level %d: %d coins back of %d", level + 1, board.left(), n);
    }
    CHECK(board.won(), "clearing level 5 didn't win the run");
    CHECK(board.collect(first).points == 0, "a coin was picked up after the win");
}

// Driving lights platforms up: the player swipes away from the spawn, the score goes up and the
// platforms it drove over glow in the level's colour.
void test_drive_picks_up_coins(const scene::Scene& scene, const std::string& content) {
    int best = 0;
    for (const float dy : {-300.0f, 300.0f}) {
        runtime::Session session;
        session.start(scene, content);
        start_playing(session);
        const float w = 540.0f, h = 1170.0f;
        session.pointer({runtime::PointerEvent::Type::Down, 270.0f, 600.0f, w, h});
        session.pointer({runtime::PointerEvent::Type::Move, 270.0f, 600.0f + dy * 0.5f, w, h});
        session.pointer({runtime::PointerEvent::Type::Up, 270.0f, 600.0f + dy, w, h});
        std::string model;
        for (int i = 0; i < 4 * 60; ++i) {
            session.tick();
            model = run_model(session, model);
        }
        // Platforms far from the player aren't drawn (fog), so count only the ones nearby: a 4 s
        // drive stays well inside that distance. A Glow's place is its platform's (its instance).
        glm::vec3 player{0.0f};
        std::map<std::string, glm::vec3> platforms;
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == "Player") player = e.transform.position;
            if (e.name.starts_with("Platform ")) platforms[e.id] = e.transform.position;
        }
        int lit = 0, shining = 0;
        for (const scene::Entity& e : session.scene().entities) {
            const auto p = platforms.find(e.instance);
            if (e.name == "Light" && p != platforms.end() && e.point_light &&
                e.point_light->intensity > 0.0f && glm::length(p->second - player) < 25.0f) {
                ++shining;
            }
            if (e.name == "Glow" && p != platforms.end() && e.mesh &&
                e.mesh->material == std::string(coin_rush::kLevels[0].material) &&
                glm::length(p->second - player) < 25.0f) {
                ++lit;
            }
        }
        session.stop();
        int score = 0;
        std::sscanf(model.c_str(), "{\"score\":%d", &score);
        CHECK(score == lit, "score %d but %d platforms lit", score, lit);
        CHECK(shining == lit, "%d lit platforms but %d of their lights on", lit, shining);
        best = score > best ? score : best;
    }
    std::printf("coin_rush_test: a 4 s drive lit %d platforms\n", best);
    CHECK(best >= 2, "driving from the spawn lit %d platforms", best);
}

// The start scene's maze keeps every layout rule, and the player starts on a spawn.
// Every junction and corner turns with radius 2 (Vlad, Dec 1 2026).
void test_maze_rules(const coin_rush::Maze& maze, const scene::Scene& scene) {
    for (const std::string& problem : coin_rush::check_maze(maze)) {
        CHECK(false, "maze: %s", problem.c_str());
    }
    for (const rails::Node& n : maze.graph.nodes) {
        CHECK(std::abs(n.data.junction_radius - 2.0f) < 0.001f, "node %s: junction radius %.1f",
              n.id.c_str(), static_cast<double>(n.data.junction_radius));
    }
    CHECK(maze.spawns.size() >= 2, "only %zu spawns", maze.spawns.size());
    std::set<std::string> picked;
    for (uint32_t seed = 0; seed < 64; ++seed) picked.insert(coin_rush::pick_spawn(maze, seed));
    CHECK(picked.size() == maze.spawns.size(), "64 seeds picked %zu of %zu spawns", picked.size(),
          maze.spawns.size());
    bool player_on_spawn = false;
    for (const scene::Entity& e : scene.entities) {
        for (const auto& box : e.module_components) {
            const robots::Robot* r = scene::module_component_as<robots::Robot>(*box);
            if (!r || !r->player) continue;
            for (const std::string& s : maze.spawns) player_on_spawn |= r->start_node == s;
        }
    }
    CHECK(player_on_spawn, "the player robot doesn't start on a spawn");
}

// The checks catch a broken layout: a removed rail leaves dead ends.
void test_maze_check_catches_dead_end(coin_rush::Maze maze) {
    maze.graph.edges.pop_back();
    CHECK(!coin_rush::check_maze(maze).empty(), "a missing rail wasn't reported");
}

// Drives the whole maze from the player's start without premoves (stopping at every
// intersection), always heading for the nearest rail not driven yet. Every rail is reachable,
// corners are driven through, and the tour fits the "about a minute per level" goal.
void test_drive_every_rail(const coin_rush::Maze& maze, const std::string& start) {
    robots::RailMap map;
    map.build(maze.graph);
    const int start_node = map.find_node(start);
    CHECK(start_node >= 0, "no start node");
    if (start_node < 0) return;
    std::set<std::string> todo;
    for (const rails::Edge& e : maze.graph.edges) todo.insert(e.id);

    // Drives from a parked state after a swipe until parked again (or 20 s); returns the
    // rails driven, or nullopt if it doesn't leave.
    auto leg = [&](robots::Rider& rider, robots::Swipe s, int& ticks,
                   bool& stopped_on_corner) -> std::optional<std::set<std::string>> {
        robots::swipe(map, rider, s);
        std::set<std::string> rails;
        for (int i = 0; i < 20 * 60; ++i) {
            robots::step(map, rider);
            ++ticks;
            if (!rider.parked) {
                const robots::RailMap::Track& t = map.tracks()[static_cast<size_t>(rider.track)];
                if (!t.junction) rails.insert(t.id);
            } else if (i > 0) {
                stopped_on_corner |= !map.nodes()[static_cast<size_t>(rider.node)].intersection();
                return rails;
            }
        }
        return rails.empty() ? std::nullopt : std::optional(rails);
    };

    robots::Rider rider = robots::park_rider(map, start_node, 0, 9.8f);
    int ticks = 0;
    bool stopped_on_corner = false;
    const robots::Swipe swipes[] = {robots::Swipe::Up, robots::Swipe::Left, robots::Swipe::Right,
                                    robots::Swipe::Down};
    for (int legs = 0; !todo.empty() && legs < 200; ++legs) {
        // Each option: how many new rails it drives, else how close it ends to one (BFS).
        int best = -1;
        int best_score = -1000000;
        for (int k = 0; k < 4; ++k) {
            robots::Rider trial = rider;
            int t = 0;
            bool corner = false;
            const std::optional<std::set<std::string>> rails = leg(trial, swipes[k], t, corner);
            if (!rails || !trial.parked) continue;
            int fresh = 0;
            for (const std::string& r : *rails) fresh += todo.count(r) ? 1 : 0;
            int score = fresh * 1000;
            if (fresh == 0) {  // Hops (through nodes) to the nearest rail not driven yet.
                std::map<int, int> hops{{trial.node, 0}};
                std::queue<int> q;
                q.push(trial.node);
                int found = 999;
                while (!q.empty() && found == 999) {
                    const int n = q.front();
                    q.pop();
                    for (int track : map.nodes()[static_cast<size_t>(n)].port_track) {
                        if (track < 0) continue;
                        const auto& tr = map.tracks()[static_cast<size_t>(track)];
                        if (todo.count(tr.id)) {
                            found = hops[n];
                            break;
                        }
                        const int next = tr.ends[0].node == n ? tr.ends[1].node : tr.ends[0].node;
                        if (!hops.count(next)) {
                            hops[next] = hops[n] + 1;
                            q.push(next);
                        }
                    }
                }
                score = -found;
            }
            if (score > best_score) {
                best_score = score;
                best = k;
            }
        }
        CHECK(best >= 0, "stuck at node %d", rider.node);
        if (best < 0) return;
        const std::optional<std::set<std::string>> rails =
            leg(rider, swipes[best], ticks, stopped_on_corner);
        for (const std::string& r : *rails) todo.erase(r);
    }
    const float seconds = static_cast<float>(ticks) / 60.0f;
    std::printf(
        "coin_rush_test: drove every rail in %.0f s (no premoves, stops at every "
        "intersection)\n",
        static_cast<double>(seconds));
    CHECK(todo.empty(), "%zu rails never driven", todo.size());
    CHECK(!stopped_on_corner, "the robot stopped on a corner (two-port) node");
    CHECK(seconds < 120.0f, "covering the maze took %.0f s", static_cast<double>(seconds));
}

// Hunter rules: release one by one, scatter then chase, speed per level, each personality's
// target, names and catches (docs/hunters.md).
void test_hunter_rules() {
    using coin_rush::Hunter;
    using coin_rush::HunterMode;
    const coin_rush::HunterRules rules;
    const Hunter all[] = {Hunter::Blinky, Hunter::Pinky, Hunter::Inky, Hunter::Clyde};
    for (int i = 0; i < 4; ++i) {
        const int64_t release = rules.first_release_ticks + i * rules.release_gap_ticks;
        CHECK(coin_rush::hunter_mode(all[i], release - 1) == HunterMode::Home, "hunter %d", i);
        CHECK(coin_rush::hunter_mode(all[i], release) == HunterMode::Scatter, "hunter %d", i);
        CHECK(coin_rush::hunter_mode(all[i], release + rules.scatter_ticks) == HunterMode::Chase,
              "hunter %d", i);
        CHECK(coin_rush::hunter_from_name(coin_rush::hunter_name(all[i])) == all[i], "name %d", i);
    }
    CHECK(coin_rush::hunter_mode(Hunter::Clyde, 100000) == HunterMode::Chase, "late in a run");
    float last = 0.0f;
    for (int level = 1; level <= 5; ++level) {
        const float v = coin_rush::hunter_speed(level, 9.8f);
        CHECK(v > last, "level %d: %.2f m/s", level, static_cast<double>(v));
        last = v;
    }
    CHECK(coin_rush::hunter_speed(1, 9.8f) < 0.7f * 9.8f, "level 1 isn't well below the player");
    CHECK(std::abs(coin_rush::hunter_speed(5, 9.8f) - 9.8f) < 0.01f, "level 5 isn't player speed");

    coin_rush::Sighting seen;
    seen.player = {0.0f, 0.0f, 0.0f};
    seen.player_forward = {1.0f, 0.0f, 0.0f};  // Heading +x.
    seen.blinky = {-6.0f, 0.0f, 0.0f};
    seen.self = {0.0f, 0.0f, 30.0f};
    seen.home = {27.0f, 0.0f, 27.0f};
    const auto target = [&](Hunter h, HunterMode m = HunterMode::Chase) {
        return coin_rush::hunter_target(h, m, seen, rules);
    };
    const auto near = [](glm::vec3 a, glm::vec3 b) { return glm::distance(a, b) < 0.01f; };
    CHECK(near(target(Hunter::Blinky), seen.player), "Blinky aims at the player");
    CHECK(near(target(Hunter::Pinky), {12.0f, 0.0f, 0.0f}), "Pinky aims 4 tiles ahead");
    CHECK(near(target(Hunter::Inky), {18.0f, 0.0f, 0.0f}), "Inky: (ahead 2 tiles) x 2 - Blinky");
    CHECK(near(target(Hunter::Clyde), seen.player), "Clyde far away hunts");
    CHECK(near(target(Hunter::Pinky, HunterMode::Scatter), seen.home), "scatter goes home");
    CHECK(near(target(Hunter::Blinky, HunterMode::Home), seen.home), "home stays home");
    seen.self = {0.0f, 0.0f, 10.0f};
    CHECK(near(target(Hunter::Clyde), seen.home), "Clyde up close goes home");
    seen.self = {0.0f, 0.0f, 3.0f};
    CHECK(near(target(Hunter::Pinky), seen.player), "close range: everyone aims at the player");
    CHECK(near(target(Hunter::Clyde), seen.player), "close range beats Clyde's shyness");

    CHECK(coin_rush::is_catch("Player", "Inky", "Player"), "player vs hunter");
    CHECK(coin_rush::is_catch("Clyde", "Player", "Player"), "hunter vs player");
    CHECK(!coin_rush::is_catch("Blinky", "Pinky", "Player"), "hunter vs hunter");
    CHECK(!coin_rush::is_catch("Player", "Bot", "Player"), "player vs another robot");
}

// At every intersection and every way in, a hunter takes a real exit, never back the way it
// came, and the one that leads closest to its target.
void test_choose_swipe(const coin_rush::Maze& maze) {
    robots::RailMap map;
    map.build(maze.graph);
    int checked = 0;
    for (size_t n = 0; n < map.nodes().size(); ++n) {
        const robots::RailMap::NodeInfo& info = map.nodes()[n];
        if (!info.intersection()) continue;
        const int node = static_cast<int>(n);
        for (int entry = 0; entry < static_cast<int>(info.node->ports.size()); ++entry) {
            if (info.turns[static_cast<size_t>(entry)].empty()) continue;
            // Aim at each exit's next intersection in turn: that exit must win.
            for (int exit : info.turns[static_cast<size_t>(entry)]) {
                const coin_rush::Stop stop = coin_rush::next_stop(map, node, exit);
                CHECK(stop.node >= 0 && stop.node != node, "node %d port %d leads nowhere", node,
                      exit);
                if (stop.node < 0) continue;
                const glm::vec3 target =
                    map.nodes()[static_cast<size_t>(stop.node)].node->data.position;
                const std::optional<robots::Swipe> s =
                    coin_rush::choose_swipe(map, node, entry, target);
                CHECK(s && *s != robots::Swipe::Down, "node %d entry %d: no exit", node, entry);
                if (!s) continue;
                const int chosen = map.resolve(node, entry, *s);
                CHECK(chosen != entry, "node %d entry %d: turned back", node, entry);
                const coin_rush::Stop got = coin_rush::next_stop(map, node, chosen);
                CHECK(got.node == stop.node, "node %d entry %d: aimed at node %d, went to %d", node,
                      entry, stop.node, got.node);
                ++checked;
            }
        }
    }
    CHECK(checked > 20, "only %d choices checked", checked);
}

// A hunter driven by its brain (as its robot driver does in a run) leaves home after
// its release, never stops and never turns back; Blinky catches a player waiting on a spawn.
// (Pinky, Inky and Clyde aim around a player who doesn't move: in a run, Blinky is the one who
// punishes standing still.)
void test_hunters_catch(const coin_rush::Maze& maze) {
    robots::RailMap map;
    map.build(maze.graph);
    const coin_rush::HunterRules rules;
    const int spawn = map.find_node(maze.spawns.front());
    const robots::Rider player = robots::park_rider(map, spawn, 0, 9.8f);
    const robots::Pose player_pose = robots::pose(map, player);
    for (size_t h = 0; h < 4; ++h) {
        const auto hunter = static_cast<coin_rush::Hunter>(h);
        const int home = map.find_node(maze.homes[h]);
        CHECK(home >= 0, "%s has no home", coin_rush::hunter_name(hunter));
        if (home < 0) continue;
        const glm::vec3 home_pos = map.nodes()[static_cast<size_t>(home)].node->data.position;
        robots::Rider rider = robots::park_rider(map, home, 0, coin_rush::hunter_speed(3, 9.8f));
        int caught_at = -1, stops = 0, reverses = 0;
        float closest = 1e9f;
        bool left_home = false;
        for (int t = 0; t < 90 * 60 && caught_at < 0; ++t) {
            const coin_rush::HunterMode mode = coin_rush::hunter_mode(hunter, t, rules);
            if (mode != coin_rush::HunterMode::Home) {
                const bool deciding =
                    rider.parked || (!rider.plan && rider.brake == robots::Rider::Brake::None &&
                                     !map.tracks()[static_cast<size_t>(rider.track)].junction);
                if (deciding) {
                    coin_rush::Sighting seen;
                    seen.player = player_pose.position;
                    seen.player_forward = player_pose.forward;
                    seen.blinky = seen.player;  // Inky: as if Blinky sat on the player.
                    seen.self = robots::pose(map, rider).position;
                    seen.home = home_pos;
                    const glm::vec3 target = coin_rush::hunter_target(hunter, mode, seen, rules);
                    const coin_rush::Stop at = coin_rush::decision_point(map, rider);
                    if (std::optional<robots::Swipe> s =
                            coin_rush::choose_swipe(map, at.node, at.entry, target)) {
                        robots::swipe(map, rider, *s);
                    }
                }
            }
            const int dir = rider.dir;
            const int track = rider.track;
            const bool was_parked = rider.parked;
            robots::step(map, rider);
            left_home |= !rider.parked;
            if (left_home && rider.parked && !was_parked) ++stops;
            if (!rider.parked && !was_parked && rider.track == track && rider.dir != dir) {
                ++reverses;
            }
            const float d = glm::distance(robots::pose(map, rider).position, player_pose.position);
            closest = std::min(closest, d);
            if (d < 1.0f) caught_at = t;
        }
        const char* name = coin_rush::hunter_name(hunter);
        std::printf("coin_rush_test: %s vs a waiting player: %s after %.1f s (closest %.1f m)\n",
                    name, caught_at >= 0 ? "caught" : "not caught",
                    static_cast<double>(caught_at) / 60.0, static_cast<double>(closest));
        CHECK(left_home, "%s never left home", name);
        CHECK(stops == 0, "%s stopped %d times", name, stops);
        CHECK(reverses == 0, "%s turned back %d times", name, reverses);
        if (hunter == coin_rush::Hunter::Blinky) {
            CHECK(caught_at >= 0 && caught_at < 30 * 60,
                  "Blinky didn't catch a player waiting on a spawn in 30 s");
        }
    }
}

// The start scene has the four hunters. In a run each waits at home until its release, then
// drives with its brain; hunters pass through each other; a hunter touching the player ends the
// run: everything stands still, the score stays and the model says who caught the player.
void test_run_with_hunters(const scene::Scene& scene, const std::string& content) {
    runtime::Session session;
    session.start(scene, content);
    const char* names[] = {"Blinky", "Pinky", "Inky", "Clyde"};
    const auto where = [&](const char* name) {
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == name) return e.transform.position;
        }
        return glm::vec3(-1000.0f);
    };
    std::vector<glm::vec3> homes;
    for (const char* n : names) homes.push_back(where(n));

    std::string model = start_playing(session);
    CHECK(field(model, "phase") == "playing", "Play didn't start a run: %s", model.c_str());
    int caught_tick = -1;
    bool near_home = true;
    for (int i = 0; i < 120 * 60 && caught_tick < 0; ++i) {
        session.tick();
        model = run_model(session, model);
        // Before its release a hunter waits at home.
        for (int k = 0; k < 4 && i < 50; ++k) near_home = near_home && glm::distance(where(names[k]), homes[k]) < 30.0f;
        if (model.find("\"caught\":true") != std::string::npos) caught_tick = i;
    }
    CHECK(model.find("\"hunters\":4") != std::string::npos, "run model: %s", model.c_str());
    CHECK(near_home, "a hunter left home before its release");
    for (const robots::ContactEvent& c : robots::contact_log()) {
        CHECK(!(coin_rush::hunter_from_name(c.a) && coin_rush::hunter_from_name(c.b)),
              "%s touched %s: hunters must pass through each other", c.a.c_str(), c.b.c_str());
    }
    CHECK(caught_tick >= 0, "no hunter caught a player standing still in 120 s");
    if (caught_tick >= 0) {
        std::printf("coin_rush_test: a player standing still was caught after %.1f s (%s)\n",
                    caught_tick / 60.0, model.c_str());
        session.tick();  // The hold lands on the next tick.
        std::vector<glm::vec3> at_catch;
        for (const char* n : names) at_catch.push_back(where(n));
        const std::string model_at_catch = model;
        for (int i = 0; i < 120; ++i) {
            session.tick();
            model = run_model(session, model);
        }
        CHECK(model == model_at_catch, "the run changed after the catch: %s", model.c_str());
        CHECK(field(model, "phase") == "over" && field(model, "best") == field(model, "score"),
              "results: %s", model.c_str());
        for (size_t i = 0; i < 4; ++i) {
            CHECK(glm::distance(where(names[i]), at_catch[i]) < 0.01f,
                  "%s kept moving after the catch", names[i]);
        }
        // Play Again: a fresh run on level 1 with score 0; the best stays.
        const std::string best = field(model, "best");
        model = start_playing(session, model);
        CHECK(field(model, "phase") == "playing" && field(model, "score") == "0" &&
                  field(model, "caught") == "false" && field(model, "best") == best,
              "Play Again: %s", model.c_str());
    }
    session.stop();
}

// The run flow (docs/run-flow.md): the session opens on the menu with every robot invisible,
// the hunters and your robot held, and a hidden menu bot driving round under the follow camera
// (swipes do nothing); Play takes the bot away and starts your robot behind it, driving off,
// and the hunters appear; pause freezes everyone and resume goes on; Menu hides the
// robots again; Play from the pause menu starts over on a spawn.
void test_run_flow(const scene::Scene& scene, const std::string& content,
                   const coin_rush::Maze& maze) {
    runtime::Session session;
    session.start(scene, content);
    const auto entity = [&](const std::string& name) -> const scene::Entity* {
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == name) return &e;
        }
        return nullptr;
    };
    const auto player = [&]() -> glm::vec3 {
        for (const scene::Entity& e : session.scene().entities) {
            for (const auto& box : e.module_components) {
                if (const auto* r = scene::module_component_as<robots::Robot>(*box)) {
                    if (r->player) return e.transform.position;
                }
            }
        }
        return glm::vec3(-1000.0f);
    };
    const auto hidden = [&](const std::string& name) {
        const scene::Entity* e = entity(name);
        return e && e->material_effect && e->material_effect->dissolve >= 0.99f;
    };
    const auto shown = [&](const std::string& name) {
        const scene::Entity* e = entity(name);
        return e && (!e->material_effect || e->material_effect->dissolve <= 0.01f);
    };
    const auto flat = [](glm::vec3 a, glm::vec3 b) {
        return glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z));
    };
    const auto swipe_up = [&]() {
        const float w = 540.0f, h = 1170.0f;
        session.pointer({runtime::PointerEvent::Type::Down, 270.0f, 700.0f, w, h});
        session.pointer({runtime::PointerEvent::Type::Move, 270.0f, 550.0f, w, h});
        session.pointer({runtime::PointerEvent::Type::Up, 270.0f, 400.0f, w, h});
    };
    const auto run_for = [&](int ticks, std::string& model) {
        for (int i = 0; i < ticks; ++i) {
            session.tick();
            model = run_model(session, model);
        }
    };

    // Robot.model: hidden robots wear the no-shadow model (a triangle under the floor).
    const auto model_of = [&](const std::string& name) -> std::string {
        const scene::Entity* e = entity(name);
        if (!e) return "?";
        for (const auto& box : e->module_components) {
            if (const auto* r = scene::module_component_as<robots::Robot>(*box)) return r->model;
        }
        return "?";
    };
    const auto bot = [&]() -> glm::vec3 {
        const scene::Entity* e = entity("Menu Bot");
        return e ? e->transform.position : glm::vec3(-1000.0f);
    };

    // The follow camera behind a robot: over the rails (a corridor, never off to the side in a
    // wall), a few metres back, with the robot near the middle of the view. `what` names it in
    // failures.
    std::vector<glm::vec3> rail_points;  // Every rail, a point each 25 cm.
    {
        rails::BakeCache bakes;
        bakes.update(maze.graph);
        for (const rails::Edge& e : maze.graph.edges) {
            const rails::EdgeBake* bake = bakes.find(e.id);
            if (!bake) continue;
            for (float d = 0.0f; d <= bake->length; d += 0.25f) rail_points.push_back(bake->at(d).position);
        }
    }
    int camera_fails = 0;
    // `path`: where the robot drove (nullptr = not checked): the eye stays over it too.
    const auto check_camera = [&](const glm::vec3& robot, const std::vector<glm::vec3>* path,
                                  const char* what, int tick) {
        const std::optional<runtime::CameraView> view = session.camera();
        if (!view) {
            if (camera_fails++ == 0) CHECK(false, "%s: no game camera", what);
            return;
        }
        float off = 1e9f;  // How far the eye is (seen from above) from the nearest rail.
        for (const glm::vec3& p : rail_points) off = std::min(off, flat(view->eye, p));
        if (path) {  // And from the path driven (a rail nearby isn't enough).
            float path_off = 1e9f;
            for (const glm::vec3& p : *path) path_off = std::min(path_off, flat(view->eye, p));
            off = std::max(off, path_off);
        }
        const float back = flat(view->eye, robot);
        const glm::vec3 look = glm::normalize(view->target - view->eye);
        const glm::vec3 to = glm::normalize(robot + glm::vec3(0.0f, 0.6f, 0.0f) - view->eye);
        const float angle = glm::degrees(std::acos(std::clamp(glm::dot(look, to), -1.0f, 1.0f)));
        if (off > 1.2f || back < 3.0f || back > 9.0f || angle > 35.0f) {
            if (camera_fails++ < 3) {
                CHECK(false,
                      "%s, tick %d: camera eye (%.1f, %.1f, %.1f) is %.1f m off the rails (or its path), the "
                      "robot at (%.1f, %.1f, %.1f), %.1f m from it, robot %.0f degrees off the "
                      "view's middle",
                      what, tick, static_cast<double>(view->eye.x), static_cast<double>(view->eye.y),
                      static_cast<double>(view->eye.z), static_cast<double>(off),
                      static_cast<double>(robot.x), static_cast<double>(robot.y),
                      static_cast<double>(robot.z), static_cast<double>(back),
                      static_cast<double>(angle));
            }
        }
    };

    std::string model;
    run_for(30, model);
    const glm::vec3 menu_at = player();
    const glm::vec3 bot_at = bot();
    const glm::vec3 blinky_at = entity("Blinky") ? entity("Blinky")->transform.position : glm::vec3(0.0f);
    swipe_up();
    // 10 s of menu: the camera follows the menu bot like it follows you, through its turns.
    std::vector<glm::vec3> bot_path{bot_at};
    for (int i = 0; i < 600; ++i) {
        run_for(1, model);
        bot_path.push_back(bot());
        if (i >= 60) check_camera(bot(), &bot_path, "menu", i);
    }
    CHECK(field(model, "phase") == "menu", "start: %s", model.c_str());
    CHECK(hidden("Player") && hidden("Blinky") && hidden("Clyde") && hidden("Menu Bot"),
          "robots seen on the menu");
    for (const char* name : {"Player", "Blinky", "Menu Bot"}) {  // No shadow under them either.
        CHECK(model_of(name) == "robots/menu_bot.gltf", "%s on the menu has model \"%s\"", name,
              model_of(name).c_str());
    }
    // The menu bot drives round (7 m/s) and the camera follows it; your robot
    // and the hunters wait.
    CHECK(entity("Menu Bot") && flat(bot(), bot_at) > 4.0f, "the menu bot didn't roam");
    CHECK(glm::distance(player(), menu_at) < 0.01f, "your robot moved on the menu");
    CHECK(entity("Blinky") && glm::distance(entity("Blinky")->transform.position, blinky_at) < 0.01f,
          "a hunter moved on the menu");

    const glm::vec3 bot_at_tap = bot();
    session.ui_request("play", "{}");
    // The camera blends from behind the bot to behind you (0.5 s), never a jump: the app draws
    // every frame (Session::camera), so the blend starts from the last view drawn.
    std::optional<runtime::CameraView> last_view = session.camera();
    float biggest_step = 0.0f;
    const auto camera_step = [&]() {
        const std::optional<runtime::CameraView> v = session.camera();
        if (v && last_view) biggest_step = std::max(biggest_step, glm::distance(v->eye, last_view->eye));
        last_view = v;
    };
    run_for(1, model);
    camera_step();
    CHECK(field(model, "phase") == "playing", "after Play: %s", model.c_str());
    for (int i = 0; i < 10; ++i) {
        run_for(1, model);
        camera_step();
    }
    const glm::vec3 start_at = player();
    CHECK(!entity("Menu Bot"), "the menu bot is still there in play");
    // Your robot starts behind where the menu bot was (behind the camera) and drives off.
    CHECK(flat(start_at, bot_at_tap) > 3.0f, "your robot started %.1f m from the menu bot",
          static_cast<double>(flat(start_at, bot_at_tap)));
    for (int i = 0; i < 50; ++i) {  // The 0.5 s blend from the bot ends: behind you.
        run_for(1, model);
        if (i < 20) camera_step();
        if (i >= 30) check_camera(player(), nullptr, "after the tap", i);
    }
    CHECK(biggest_step < 1.2f, "the camera jumped %.1f m in a tick after the tap (no blend)",
          static_cast<double>(biggest_step));
    CHECK(shown("Player"), "the player still hidden after 1 s");
    CHECK(model_of("Player").empty() && model_of("Blinky").empty(),
          "in play your robot / Blinky have models \"%s\" / \"%s\" (Olly expected)",
          model_of("Player").c_str(), model_of("Blinky").c_str());
    CHECK(shown("Blinky") && shown("Pinky") && shown("Inky") && shown("Clyde"), "hunters hidden in play");
    CHECK(flat(player(), start_at) > 1.0f, "your robot didn't drive off after the tap");

    swipe_up();
    run_for(60, model);
    session.ui_request("pause", "{}");
    run_for(2, model);
    CHECK(field(model, "phase") == "paused", "after pause: %s", model.c_str());
    const glm::vec3 paused_at = player();
    run_for(120, model);
    CHECK(glm::distance(player(), paused_at) < 0.01f, "the player moved while paused");
    session.ui_request("menu", "{}");  // The pause menu's Menu button.
    run_for(2, model);
    CHECK(field(model, "phase") == "menu", "pause -> menu: %s", model.c_str());
    CHECK(hidden("Player") && hidden("Inky"), "robots seen on the menu after a run");

    std::set<std::string> spawns;
    for (int run = 0; run < 8; ++run) {
        run_for(run * 7, model);
        model = start_playing(session, model);
        CHECK(field(model, "phase") == "playing" && field(model, "score") == "0", "run %d: %s", run,
              model.c_str());
        spawns.insert(field(model, "spawn"));
        session.ui_request("pause", "{}");
        run_for(1, model);
        if (run == 0) {
            session.ui_request("resume", "{}");
            run_for(1, model);
            CHECK(field(model, "phase") == "playing", "resume: %s", model.c_str());
            session.ui_request("pause", "{}");
            run_for(1, model);
        }
    }
    session.stop();
    std::printf("coin_rush_test: 8 runs started on %zu different spawns\n", spawns.size());
    CHECK(spawns.size() >= 2, "every run started on the same spawn");
}

// Hunter markers' maths (docs/markers.md): rail distances, walls hiding hunters, directions.
void test_marker_math(const coin_rush::Maze& maze, const scene::Scene& scene) {
    const coin_rush::RailPaths paths(maze.graph);
    CHECK(!paths.empty(), "no rail paths");
    // Same rail: straight; the maze's west column (x = -27) runs from z = -27 to 27.
    CHECK(std::abs(paths.distance({-27, 20}, {-27, 10}) - 10.0f) < 0.01f, "same rail: %.2f",
          paths.distance({-27, 20}, {-27, 10}));
    // Round a corner: (-27, 25) to (-20, 27) = 2 m to the corner node + 7 m.
    CHECK(std::abs(paths.distance({-27, 25}, {-20, 27}) - 9.0f) < 0.01f, "corner: %.2f",
          paths.distance({-27, 25}, {-20, 27}));
    // Through the maze, never shorter than a straight line, symmetric.
    const float d = paths.distance({-9, 14}, {9, -20});
    CHECK(d >= glm::distance(glm::vec2(-9, 14), glm::vec2(9, -20)) && std::abs(d - paths.distance({9, -20}, {-9, 14})) < 0.01f,
          "across: %.2f", d);

    std::vector<coin_rush::WallRect> walls;
    for (const scene::Entity& e : scene.entities) {
        if (e.name.rfind("Wall ", 0) != 0 || !e.mesh) continue;
        const glm::vec3 c = e.transform.position, h = glm::abs(e.transform.scale);
        walls.push_back({c.x - h.x, c.z - h.z, c.x + h.x, c.z + h.z});
    }
    CHECK(!walls.empty(), "no wall boxes");
    // Down a corridor: seen; round the corner behind the middle block: hidden.
    CHECK(coin_rush::line_of_sight({-9, 20}, {-9, 2}, walls), "corridor blocked");
    CHECK(!coin_rush::line_of_sight({-9, 20}, {-5, -3}, walls), "seen through a wall");

    // Directions: facing north (-z), east is right (+90), behind is +-180.
    CHECK(std::abs(coin_rush::bearing_degrees({0, 0}, {0, -1}, {0, -5})) < 0.01f, "ahead");
    CHECK(std::abs(coin_rush::bearing_degrees({0, 0}, {0, -1}, {5, 0}) - 90.0f) < 0.01f, "right");
    CHECK(std::abs(coin_rush::bearing_degrees({0, 0}, {0, -1}, {-5, 0}) + 90.0f) < 0.01f, "left");
    CHECK(std::abs(std::abs(coin_rush::bearing_degrees({0, 0}, {0, -1}, {0, 5})) - 180.0f) < 0.01f, "behind");

    // View space: the follow camera 6 m behind, 3.2 m up, looking 5 m ahead.
    {
        const glm::vec3 ahead = coin_rush::view_space({0, 0, 0}, {0, -1}, {0, 0.8f, -5});
        CHECK(std::abs(ahead.x) < 1e-4f && std::abs(ahead.y) < 1e-4f && ahead.z > 11.0f, "look point not centred");
        CHECK(coin_rush::view_space({0, 0, 0}, {0, -1}, {4, 0, -5}).x > 3.9f, "east not right");
        CHECK(coin_rush::view_space({0, 0, 0}, {0, -1}, {0, 0, 10}).z < 0.0f, "behind not behind");
    }

    // Danger: close and coming, or very close.
    const auto mark = [&](glm::vec2 h, float last) {
        return coin_rush::mark_hunter(paths, walls, {-9, 14}, {0, -1}, h, last);
    };
    CHECK(mark({-9, 6}, 9.0f).danger, "8 m and coming: no danger");
    CHECK(!mark({-9, 6}, 7.0f).danger, "8 m and leaving: danger");
    CHECK(mark({-9, 10}, 3.0f).danger, "4 m: no danger");
    CHECK(!mark({9, -20}, 60.0f).danger, "far: danger");
}

// The "hunter_marks" model in play: the hunters within kMarkSendRadius (50 m along the rails;
// docs/perf-plan.md P1), each with a direction, a distance and the flags.
void test_marks_model(const scene::Scene& scene, const std::string& content,
                      const coin_rush::Maze& maze) {
    const coin_rush::RailPaths paths(maze.graph);
    runtime::Session session;
    session.start(scene, content);
    std::string marks;
    const auto run_for = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            session.tick();
            for (const auto& [name, json] : session.take_ui_models()) {
                if (name == "hunter_marks") marks = json;
            }
        }
    };
    // Each hunter's rail distance from the player now (the model is at most 2 ticks old, so
    // hunters near the 50 m line aren't judged).
    const auto check_listed = [&]() {
        glm::vec2 player(0.0f);
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == "Player") player = {e.transform.position.x, e.transform.position.z};
        }
        for (const char* name : {"Blinky", "Pinky", "Inky", "Clyde"}) {
            const bool listed = marks.find(std::string("\"name\":\"") + name + "\"") != std::string::npos;
            float d = 1e9f;
            for (const scene::Entity& e : session.scene().entities) {
                if (e.name == name) d = paths.distance(player, {e.transform.position.x, e.transform.position.z});
            }
            if (d < 48.0f) {
                CHECK(listed, "%s at %.0f m missing: %s", name, static_cast<double>(d), marks.c_str());
            } else if (d > 52.0f) {
                CHECK(!listed, "%s at %.0f m listed: %s", name, static_cast<double>(d), marks.c_str());
            }
        }
        int names = 0, fields = 0;
        for (size_t at = marks.find("\"name\":"); at != std::string::npos; at = marks.find("\"name\":", at + 1)) ++names;
        for (size_t at = marks.find("\"seen\":"); at != std::string::npos; at = marks.find("\"seen\":", at + 1)) ++fields;
        CHECK(fields == names && marks.find("\"pulse\":") != std::string::npos &&
                  (names == 0 || (marks.find("\"vz\":") != std::string::npos && marks.find("\"d\":") != std::string::npos)),
              "marks: %s", marks.c_str());
    };
    run_for(10);
    CHECK(marks.empty(), "marks sent on the start screen: %s", marks.c_str());
    start_playing(session);
    for (int s = 0; s < 8; ++s) {  // Hunters leave home and come closer: judged every second.
        run_for(60);
        check_listed();
    }
    session.stop();
}

}  // namespace

int main() {
    doc::Registry registry;
    modules::register_all_modules(registry);
    {
        const doc::GameScope scope("coin_rush");  // What the engine's game list does.
        coin_rush::register_game(registry);
    }

    std::string error;
    std::optional<project::OpenProject> project = project::load_project(RT_GAME_DIR, error);
    std::optional<scene::Scene> scene;
    if (project && project::activate_game(*project, error)) {
        scene = scene::load_scene(project->content_path(project->info.start_scene), error);
    }
    if (!scene) {
        std::printf("FAILED: %s\n", error.c_str());
        return EXIT_FAILURE;
    }
    test_run(*scene, project->content);
    test_run_with_hunters(*scene, project->content);
    test_hunter_rules();

    std::optional<coin_rush::Maze> maze = coin_rush::load_maze(*scene, project->content, error);
    CHECK(maze.has_value(), "%s", error.c_str());
    if (maze) {
        test_maze_rules(*maze, *scene);
        test_maze_check_catches_dead_end(*maze);
        test_coin_spots(*maze);
        test_placed_platforms(*maze, *scene);
        test_levels(*maze);
        test_drive_picks_up_coins(*scene, project->content);
        test_run_flow(*scene, project->content, *maze);
        test_marker_math(*maze, *scene);
        test_marks_model(*scene, project->content, *maze);
        test_choose_swipe(*maze);
        test_hunters_catch(*maze);
        std::string start;
        for (const scene::Entity& e : scene->entities) {
            for (const auto& box : e.module_components) {
                if (const auto* r = scene::module_component_as<robots::Robot>(*box)) {
                    if (r->player) start = r->start_node;
                }
            }
        }
        test_drive_every_rail(*maze, start);
    }

    if (failures) return EXIT_FAILURE;
    std::printf("coin_rush_test: all passed\n");
    return EXIT_SUCCESS;
}
