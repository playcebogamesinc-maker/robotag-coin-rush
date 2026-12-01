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
#include <vector>

#include "all_modules.hpp"
#include "core/artifacts.hpp"
#include "core/chase.hpp"
#include "core/collection.hpp"
#include "core/expeditions.hpp"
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

// Presses Play on the start screen and waits out the 3-2-1: the run is on. `expedition` 1, 2
// picks one (the start screen's cards); 0 = the same as last time (Play Again).
std::string start_playing(runtime::Session& session, std::string model = "", int expedition = 0) {
    session.ui_request("play", expedition > 0
                                   ? "{\"expedition\":" + std::to_string(expedition) + "}"
                                   : std::string("{}"));
    for (int i = 0; i < 3 * 60 + 1; ++i) {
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

// The run opens on the start screen with the run model published; no coins in the maze (E3).
void test_run(const scene::Scene& scene, const std::string& content) {
    runtime::Session session;
    session.start(scene, content);
    for (int i = 0; i < 120; ++i) session.tick();
    const std::string model = run_model(session);
    int coins = 0;
    for (const scene::Entity& e : session.scene().entities) {
        if (e.name.starts_with("Coin")) ++coins;
    }
    session.stop();
    CHECK(field(model, "phase") == "menu" && field(model, "outcome").empty(), "run model: %s",
          model.c_str());
    CHECK(coins == 0, "%d coins in the running scene", coins);
}

// The start scene's maze keeps every layout rule (docs/expedition.md: one entrance, two exits,
// nine pedestals, five real artifacts and four fakes), and the player starts next to the
// entrance, facing into the maze.
void test_maze_rules(const coin_rush::Maze& maze, const scene::Scene& scene) {
    for (const std::string& problem : coin_rush::check_maze(maze)) {
        CHECK(false, "maze: %s", problem.c_str());
    }
    CHECK(maze.exits.size() == 2, "%zu exits", maze.exits.size());
    CHECK(maze.pedestals.size() == 9, "%zu pedestals", maze.pedestals.size());
    std::set<std::string> real;
    int fakes = 0;
    for (const coin_rush::Pedestal& p : maze.pedestals) {
        if (p.item.rfind("fake_", 0) == 0) ++fakes;
        else real.insert(p.item);
    }
    CHECK(real == std::set<std::string>({"vase", "scarab", "mask", "crown", "anubis"}) && fakes == 4,
          "%zu artifacts, %d fakes", real.size(), fakes);
    CHECK(rails::dead_end_nodes(maze.graph).size() == 12, "%zu dead ends",
          rails::dead_end_nodes(maze.graph).size());

    const std::optional<coin_rush::Start> start = coin_rush::entrance_start(maze);
    CHECK(start.has_value(), "no start next to the entrance");
    bool player_at_start = false;
    for (const scene::Entity& e : scene.entities) {
        for (const auto& box : e.module_components) {
            const robots::Robot* r = scene::module_component_as<robots::Robot>(*box);
            if (!r || !r->player || !start) continue;
            player_at_start = r->start_node == start->node && r->start_port == start->port;
        }
    }
    CHECK(player_at_start, "the player robot doesn't start next to the entrance");
    // Facing into the maze: going straight on from the start leads away from the entrance.
    if (start) {
        const coin_rush::ChaseMap chase(maze.graph);
        const int node = chase.node_index(start->node);
        const int up = chase.rails().resolve(node, start->port, robots::Swipe::Up);
        bool away = false;
        for (const coin_rush::ChaseMap::Move& m : chase.moves(node, start->port)) {
            if (m.exit == up) away = chase.node_id(m.node) != maze.entrance;
        }
        CHECK(up >= 0 && away, "straight on from the start goes back to the entrance");
    }
}

// The checks catch a broken layout: a removed rail, a dead end without a place.
void test_maze_check_catches_dead_end(coin_rush::Maze maze) {
    coin_rush::Maze no_pedestal = maze;
    no_pedestal.pedestals.pop_back();
    CHECK(!coin_rush::check_maze(no_pedestal).empty(), "a bare dead end wasn't reported");
    maze.graph.edges.pop_back();
    CHECK(!coin_rush::check_maze(maze).empty(), "a missing rail wasn't reported");
}

// Drives the whole maze from the player's start without premoves (stopping at every
// intersection), always heading for the nearest rail not driven yet. Every rail is reachable,
// corners are driven through (robots stop only at intersections and dead ends), and the tour
// stays a few minutes long (docs/expedition.md: an expedition is a few minutes).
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
                const auto& n = map.nodes()[static_cast<size_t>(rider.node)];
                stopped_on_corner |= !n.intersection() && !map.dead_end(rider.node);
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
    CHECK(seconds < 300.0f, "covering the maze took %.0f s", static_cast<double>(seconds));
}

// Hunter rules: release one by one, scatter (when an expedition asks for it) then chase, speed
// per level, names and catches (docs/hunters.md).
void test_hunter_rules() {
    using coin_rush::Hunter;
    using coin_rush::HunterMode;
    coin_rush::HunterRules rules;
    CHECK(rules.scatter_ticks == 0, "hunters scatter by default");
    rules.scatter_ticks = 300;
    const Hunter all[] = {Hunter::Blinky, Hunter::Pinky, Hunter::Inky, Hunter::Clyde};
    for (int i = 0; i < 4; ++i) {
        const int64_t release = rules.first_release_ticks + i * rules.release_gap_ticks;
        CHECK(coin_rush::hunter_mode(all[i], release - 1, rules) == HunterMode::Home, "hunter %d", i);
        CHECK(coin_rush::hunter_mode(all[i], release, rules) == HunterMode::Scatter, "hunter %d", i);
        CHECK(coin_rush::hunter_mode(all[i], release + rules.scatter_ticks, rules) == HunterMode::Chase,
              "hunter %d", i);
        CHECK(coin_rush::hunter_mode(all[i], release) == HunterMode::Chase, "no scatter: hunter %d", i);
        CHECK(coin_rush::hunter_from_name(coin_rush::hunter_name(all[i])) == all[i], "name %d", i);
    }
    CHECK(coin_rush::hunter_mode(Hunter::Clyde, 100000) == HunterMode::Chase, "late in a run");
    float last = 0.0f;
    for (int level = 1; level <= 5; ++level) {
        const float v = coin_rush::hunter_speed(level, 9.8f);
        CHECK(v > last, "level %d: %.2f m/s", level, static_cast<double>(v));
        last = v;
    }
    CHECK(coin_rush::is_catch("Player", "Inky", "Player"), "player vs hunter");
    CHECK(coin_rush::is_catch("Clyde", "Player", "Player"), "hunter vs player");
    CHECK(!coin_rush::is_catch("Blinky", "Pinky", "Player"), "hunter vs hunter");
    CHECK(!coin_rush::is_catch("Player", "Bot", "Player"), "player vs another robot");
}

// The rail routes (code/core/chase.hpp): at every intersection and way in, aiming at the next
// node of an exit takes that exit and never turns back; distances along a rail add up, from
// behind and head-on.
void test_chase_map(const coin_rush::Maze& maze) {
    const coin_rush::ChaseMap chase(maze.graph);
    const robots::RailMap& map = chase.rails();
    int checked = 0;
    for (int node = 0; node < chase.node_count(); ++node) {
        const robots::RailMap::NodeInfo& info = map.nodes()[static_cast<size_t>(node)];
        if (!info.intersection()) continue;
        for (int entry = 0; entry < static_cast<int>(info.node->ports.size()); ++entry) {
            for (const coin_rush::ChaseMap::Move& m : chase.moves(node, entry)) {
                const coin_rush::Goal goal{{m.node, m.entry, 0.0f}};
                const std::optional<robots::Swipe> s = chase.choose(node, entry, goal);
                CHECK(s && *s != robots::Swipe::Down, "node %d entry %d: no exit", node, entry);
                if (!s) continue;
                const int chosen = map.resolve(node, entry, *s);
                CHECK(chosen != entry, "node %d entry %d: turned back", node, entry);
                CHECK(chosen == m.exit, "node %d entry %d: aimed out of port %d, took %d", node,
                      entry, m.exit, chosen);
                CHECK(std::abs(chase.distance(node, entry, m.node, m.entry) - m.length) < 0.01f,
                      "node %d: the next node isn't one rail away", node);
                ++checked;
            }
        }
    }
    CHECK(checked > 20, "only %d choices checked", checked);

    // A long straight rail: a hunter 4 m behind the player, and one meeting it head-on.
    int track = -1;
    for (size_t t = 0; t < map.tracks().size(); ++t) {
        if (!map.tracks()[t].junction && chase.track_length(static_cast<int>(t)) > 10.0f) {
            track = static_cast<int>(t);
            break;
        }
    }
    CHECK(track >= 0, "no rail over 10 m");
    if (track < 0) return;
    const float length = chase.track_length(track);
    const coin_rush::RailSpot player = chase.locate(track, 5.0f, 1);
    const coin_rush::Goal touch = chase.reach(player);
    const float behind = chase.goal_distance(chase.locate(track, 1.0f, 1), touch);
    const float head_on = chase.goal_distance(chase.locate(track, length - 1.0f, -1), touch);
    CHECK(std::abs(behind - 4.0f) < 0.01f, "from behind: %.2f m", static_cast<double>(behind));
    CHECK(std::abs(head_on - (length - 6.0f)) < 0.01f, "head-on: %.2f m (rail %.1f m)",
          static_cast<double>(head_on), static_cast<double>(length));
}

// One simulated chase on the rails (no scene): hunters driven by plan_chase + choose like their
// robot drivers in a run, against a player that waits or flees.
struct ChaseRun {
    int caught_tick = -1;
    std::string caught_by;
    int stops = 0;     // A released hunter parked (it must never stop).
    int reverses = 0;  // A hunter turned back on a rail away from a dead end.
    std::set<std::string> roles;
};

ChaseRun simulate_chase(const coin_rush::Maze& maze, const coin_rush::ChaseMap& chase,
                        const std::vector<coin_rush::Hunter>& who, float share, float cunning,
                        bool flee, int seconds) {
    using coin_rush::ChaseMap;
    const robots::RailMap& map = chase.rails();
    constexpr float kPlayerSpeed = 9.8f;
    ChaseRun out;
    const std::optional<coin_rush::Start> start = coin_rush::entrance_start(maze);
    if (!start) return out;
    robots::Rider player =
        robots::park_rider(map, chase.node_index(start->node), start->port, kPlayerSpeed);
    struct Bot {
        coin_rush::Hunter who;
        robots::Rider rider;
        int release = 0;
        bool moved = false;
    };
    std::vector<Bot> bots;
    for (size_t i = 0; i < who.size(); ++i) {
        const int home = chase.node_index(maze.homes[static_cast<size_t>(who[i])]);
        bots.push_back({who[i], robots::park_rider(map, home, 0, share * kPlayerSpeed),
                        60 + static_cast<int>(i) * 120, false});
    }
    std::vector<int> exits;
    for (const std::string& x : maze.exits) exits.push_back(chase.node_index(x));
    std::vector<int> dead_ends;
    for (const std::string& id : rails::dead_end_nodes(maze.graph)) {
        dead_ends.push_back(chase.node_index(id));
    }
    // The engine's ask_driver for a game driver, with the run's "not yet" (kDecideAhead).
    const auto ask = [&](robots::Rider& r, const auto& decide) {
        if (r.held || r.plan || r.brake == robots::Rider::Brake::Reverse) return;
        int node = r.node, entry = r.entry;
        if (!r.parked) {
            const std::optional<robots::StopAhead> stop = robots::next_stop_ahead(map, r);
            if (!stop) return;
            const int64_t line = map.line_distance(stop->node, stop->entry);
            if (stop->distance < line ||
                stop->distance > line + robots::to_units(coin_rush::kDecideAhead)) {
                return;
            }
            node = stop->node;
            entry = stop->entry;
        }
        if (const std::optional<robots::Swipe> s = decide(node, entry)) robots::swipe(map, r, *s);
    };
    for (int t = 0; t < seconds * 60 && out.caught_tick < 0; ++t) {
        coin_rush::ChaseView view;
        view.player = chase.locate(player);
        if (player.plan && player.plan->node == view.player.node) view.player_exit = player.plan->exit;
        view.player_speed = kPlayerSpeed;
        view.player_goals = exits;
        view.ticks = t;
        std::vector<coin_rush::ChaseHunter> seen;
        for (const Bot& b : bots) {
            coin_rush::ChaseHunter c;
            c.who = b.who;
            c.spot = chase.locate(b.rider);
            c.speed = share * kPlayerSpeed;
            c.out = t >= b.release;
            c.cunning = cunning;
            seen.push_back(c);
        }
        const std::vector<coin_rush::ChaseOrder> orders = coin_rush::plan_chase(chase, view, seen);
        if (flee) {  // The exit that keeps the player the most seconds ahead of every hunter.
            ask(player, [&](int node, int entry) -> std::optional<robots::Swipe> {
                if (map.no_exit(node, entry)) return robots::Swipe::Up;
                std::optional<robots::Swipe> best;
                float best_margin = -1e9f;
                for (robots::Swipe way : {robots::Swipe::Up, robots::Swipe::Left, robots::Swipe::Right}) {
                    const int exit = map.resolve(node, entry, way);
                    if (exit < 0 || exit == entry) continue;
                    for (const ChaseMap::Move& m : chase.moves(node, entry)) {
                        if (m.exit != exit) continue;
                        float margin = 1e9f;
                        for (const coin_rush::ChaseHunter& h : seen) {
                            if (!h.out) continue;
                            margin = std::min(margin, chase.distance(h.spot, m.node) / h.speed -
                                                          m.length / kPlayerSpeed);
                        }
                        if (margin > best_margin) {
                            best_margin = margin;
                            best = way;
                        }
                    }
                }
                return best;
            });
        }
        for (size_t i = 0; i < bots.size(); ++i) {
            Bot& b = bots[i];
            if (!seen[i].out) continue;
            out.roles.insert(orders[i].role);
            ask(b.rider, [&](int node, int entry) {
                return chase.choose(node, entry, orders[i].goal);
            });
            const int dir = b.rider.dir, track = b.rider.track;
            const bool was_parked = b.rider.parked;
            robots::step(map, b.rider);
            b.moved |= !b.rider.parked;
            if (b.moved && b.rider.parked && !was_parked) ++out.stops;
            if (!b.rider.parked && !was_parked && b.rider.track == track && b.rider.dir != dir) {
                bool at_dead_end = false;
                const glm::vec3 at = robots::pose(map, b.rider).position;
                for (int n : dead_ends) {
                    at_dead_end |= glm::distance(at, map.nodes()[static_cast<size_t>(n)].node->data.position) < 2.0f;
                }
                if (!at_dead_end) ++out.reverses;
            }
        }
        robots::step(map, player);
        const glm::vec3 p = robots::pose(map, player).position;
        for (const Bot& b : bots) {
            if (glm::distance(robots::pose(map, b.rider).position, p) < 1.0f) {
                out.caught_tick = t;
                out.caught_by = coin_rush::hunter_name(b.who);
                break;
            }
        }
    }
    return out;
}

// What each hunter is told in one moment: everyone out has a goal; the ambusher, the cutter
// and the guard aim at different nodes; close to the player everyone just goes for it; without
// cunning they just chase.
void test_chase_roles(const coin_rush::Maze& maze) {
    using coin_rush::Hunter;
    const coin_rush::ChaseMap chase(maze.graph);
    const robots::RailMap& map = chase.rails();
    const std::optional<coin_rush::Start> start = coin_rush::entrance_start(maze);
    CHECK(start.has_value(), "no start");
    if (!start) return;
    // The player driving through the maze (left at every stop) until its likely route (to the
    // nearest exit) passes two nodes 10-38 m on that have a rail beside the route: Pinky and
    // Inky come down those rails, 3 m before the node, so both get there first.
    robots::Rider player = robots::park_rider(map, chase.node_index(start->node), start->port, 9.8f);
    coin_rush::ChaseView view;
    for (const std::string& x : maze.exits) view.player_goals.push_back(chase.node_index(x));
    std::vector<coin_rush::RailSpot> beside;
    for (int step = 0; step < 120 && beside.size() < 2; ++step) {
        if (player.parked) robots::swipe(map, player, step % 3 ? robots::Swipe::Up : robots::Swipe::Left);
        for (int t = 0; t < 20; ++t) robots::step(map, player);
        view.player = chase.locate(player);
        const std::vector<coin_rush::ChaseMap::Waypoint> likely =
            chase.route(view.player, -1, view.player_goals);
        beside.clear();
        for (const coin_rush::ChaseMap::Waypoint& w : likely) {
            if (w.distance < 10.0f || w.distance > 38.0f || beside.size() == 2) continue;
            const robots::RailMap::NodeInfo& info = map.nodes()[static_cast<size_t>(w.node)];
            for (const coin_rush::ChaseMap::Move& m : chase.moves(w.node, -1)) {
                const bool on_route = std::any_of(likely.begin(), likely.end(), [&](const auto& x) {
                    return x.node == m.node;
                });
                if (on_route) continue;
                const int track = info.port_track[static_cast<size_t>(m.exit)];
                const robots::RailMap::Track& tr = map.tracks()[static_cast<size_t>(track)];
                const bool w_at_start = tr.ends[0].node == w.node && tr.ends[0].port == m.exit;
                beside.push_back(chase.locate(
                    track, w_at_start ? 3.0f : chase.track_length(track) - 3.0f, w_at_start ? -1 : 1));
                break;
            }
        }
    }
    std::vector<coin_rush::ChaseHunter> hunters;
    for (int i = 0; i < 4; ++i) {
        coin_rush::ChaseHunter h;
        h.who = static_cast<Hunter>(i);
        h.spot = chase.locate(robots::park_rider(
            map, chase.node_index(maze.homes[static_cast<size_t>(i)]), 0, 6.0f));
        h.speed = 0.8f * 9.8f;
        h.out = true;
        hunters.push_back(h);
    }
    CHECK(beside.size() == 2, "no rails beside the route (%zu)", beside.size());
    if (beside.size() < 2) return;
    hunters[1].spot = beside[0];
    hunters[2].spot = beside[1];
    std::vector<coin_rush::ChaseOrder> orders = coin_rush::plan_chase(chase, view, hunters);
    std::set<int> aims;
    for (size_t i = 0; i < 4; ++i) {
        const char* name = coin_rush::hunter_name(hunters[i].who);
        std::printf("coin_rush_test: %s: %s %s\n", name, orders[i].role,
                    orders[i].aim >= 0 ? chase.node_id(orders[i].aim).c_str() : "(the player)");
        CHECK(!orders[i].goal.empty(), "%s has no goal", name);
        if (orders[i].aim >= 0) {
            CHECK(aims.insert(orders[i].aim).second, "%s aims where another hunter does", name);
        }
    }
    CHECK(std::string(orders[0].role) == "chase" && orders[0].aim < 0,
          "Blinky with company chases the player itself: %s", orders[0].role);
    CHECK(std::string(orders[1].role) == "ambush" && orders[1].aim >= 0,
          "Pinky beside the route: %s", orders[1].role);
    CHECK(std::string(orders[2].role) == "cut off" && orders[2].aim >= 0,
          "Inky beside the route: %s", orders[2].role);
    CHECK(std::string(orders[3].role) == "guard" && orders[3].aim >= 0, "Clyde: %s",
          orders[3].role);
    // Each ambushes at the node right in front of it; from there it goes head-on at the player.
    for (size_t i = 1; i <= 2; ++i) {
        CHECK(orders[i].aim == hunters[i].spot.node, "%s aims at %s, not the node in front",
              coin_rush::hunter_name(hunters[i].who), chase.node_id(orders[i].aim).c_str());
        CHECK(orders[i].goal.size() == chase.reach(view.player).size(),
              "%s doesn't go for the player from its node", coin_rush::hunter_name(hunters[i].who));
    }
    // Clyde guards a node further on: his goal is that node, entered against the player.
    for (const coin_rush::Target& t : orders[3].goal) {
        CHECK(t.node == orders[3].aim || orders[3].aim == hunters[3].spot.node,
              "Clyde's goal isn't his node");
    }

    // Right behind the player: straight for it.
    coin_rush::ChaseHunter close = hunters[3];
    close.spot = player.parked ? view.player
                               : chase.locate(player.track,
                                              std::max(0.0f, robots::to_meters(player.s) - 2.0f * player.dir),
                                              player.dir);
    orders = coin_rush::plan_chase(chase, view, {close});
    CHECK(std::string(orders[0].role) == "close", "a hunter right behind: %s", orders[0].role);
    // No cunning: plain chasing.
    for (coin_rush::ChaseHunter& h : hunters) h.cunning = 0.0f;
    orders = coin_rush::plan_chase(chase, view, hunters);
    for (size_t i = 0; i < 4; ++i) {
        CHECK(std::string(orders[i].role) == "plain", "cunning 0: %s", orders[i].role);
    }
}

// Hunters driven by their brains never stop and never turn back away from a dead end. Each one
// alone catches a player waiting at the start; all four together catch a player that flees
// (always taking the exit that keeps it furthest ahead of them), using all their roles.
void test_hunters_catch(const coin_rush::Maze& maze) {
    using coin_rush::Hunter;
    const coin_rush::ChaseMap chase(maze.graph);
    for (int i = 0; i < 4; ++i) {
        const auto who = static_cast<Hunter>(i);
        const ChaseRun r = simulate_chase(maze, chase, {who}, 0.8f, 1.0f, false, 60);
        const char* name = coin_rush::hunter_name(who);
        std::printf("coin_rush_test: %s alone vs a waiting player: %s after %.1f s\n", name,
                    r.caught_tick >= 0 ? "caught" : "not caught", r.caught_tick / 60.0);
        CHECK(r.caught_tick >= 0 && r.caught_tick < 45 * 60,
              "%s alone didn't catch a waiting player in 45 s", name);
        CHECK(r.stops == 0, "%s stopped %d times", name, r.stops);
        CHECK(r.reverses == 0, "%s turned back %d times", name, r.reverses);
    }
    const std::vector<Hunter> all = {Hunter::Blinky, Hunter::Pinky, Hunter::Inky, Hunter::Clyde};
    const ChaseRun smart = simulate_chase(maze, chase, all, 0.8f, 1.0f, true, 180);
    const ChaseRun plain = simulate_chase(maze, chase, all, 0.8f, 0.0f, true, 180);
    std::string roles;
    for (const std::string& r : smart.roles) roles += " " + r;
    std::printf("coin_rush_test: four hunters vs a fleeing player: caught by %s after %.1f s "
                "(roles:%s); only chasing: %s after %.1f s\n",
                smart.caught_by.c_str(), smart.caught_tick / 60.0, roles.c_str(),
                plain.caught_tick >= 0 ? plain.caught_by.c_str() : "not caught",
                plain.caught_tick / 60.0);
    CHECK(smart.caught_tick >= 0, "four hunters didn't catch a fleeing player in 180 s");
    CHECK(smart.roles.count("ambush") && smart.roles.count("cut off") && smart.roles.count("guard"),
          "roles used:%s", roles.c_str());
    CHECK(smart.stops == 0 && smart.reverses == 0, "%d stops, %d turns back", smart.stops,
          smart.reverses);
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
    const auto moved = [&](int i) { return glm::distance(where(names[i]), homes[i]) > 0.5f; };

    std::string model = start_playing(session, "", 2);  // Lost Treasure: all four hunters.
    int caught_tick = -1;
    bool held_early = true, blinky_first = false;
    for (int i = 0; i < 120 * 60 && caught_tick < 0; ++i) {
        session.tick();
        model = run_model(session, model);
        if (i == 50) held_early = !moved(0) && !moved(1) && !moved(2) && !moved(3);
        if (i == 120) blinky_first = moved(0) && !moved(1) && !moved(2) && !moved(3);
        if (model.find("\"caught\":true") != std::string::npos) caught_tick = i;
    }
    CHECK(model.find("\"hunters\":4") != std::string::npos, "run model: %s", model.c_str());
    CHECK(held_early, "a hunter left home before its release");
    CHECK(blinky_first, "Blinky isn't the only one out after 2 s");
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
        CHECK(field(model, "phase") == "over" && field(model, "outcome") == "lost",
              "results: %s", model.c_str());
        for (size_t i = 0; i < 4; ++i) {
            CHECK(glm::distance(where(names[i]), at_catch[i]) < 0.01f,
                  "%s kept moving after the catch", names[i]);
        }
        // Play Again: a fresh run.
        model = start_playing(session, model);
        CHECK(field(model, "phase") == "playing" &&
                  field(model, "caught") == "false" && field(model, "outcome").empty(),
              "Play Again: %s", model.c_str());
    }
    session.stop();
}

// The run flow (docs/run-flow.md): the session opens on the start screen with everything held
// (swipes do nothing); Play counts 3-2-1 with everything frozen, then the player is on a central
// spawn and drives; pause freezes everyone and resume goes on; Play from the pause menu starts
// over on a random spawn.
void test_run_flow(const scene::Scene& scene, const std::string& content,
                   const coin_rush::Maze& maze) {
    runtime::Session session;
    session.start(scene, content);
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
    const auto node_at = [&](const std::string& id) {
        for (const rails::Node& n : maze.graph.nodes) {
            if (n.id == id) return n.data.position;
        }
        return glm::vec3(1000.0f);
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

    std::string model;
    run_for(30, model);
    const glm::vec3 menu_at = player();
    swipe_up();
    run_for(120, model);
    CHECK(field(model, "phase") == "menu", "start: %s", model.c_str());
    CHECK(glm::distance(player(), menu_at) < 0.01f, "the player drove on the start screen");

    session.ui_request("play", "{}");
    run_for(1, model);
    CHECK(field(model, "phase") == "countdown" && field(model, "countdown") == "3",
          "after Play: %s", model.c_str());
    const std::string spawn = field(model, "spawn");
    CHECK(!spawn.empty(), "no spawn: %s", model.c_str());
    swipe_up();
    run_for(60, model);
    CHECK(field(model, "countdown") == "2", "1 s into the countdown: %s", model.c_str());
    const glm::vec3 counting_at = player();
    CHECK(flat(counting_at, node_at(spawn)) < 0.5f, "the player isn't on spawn %s", spawn.c_str());
    run_for(120, model);
    CHECK(field(model, "phase") == "playing", "after 3 s: %s", model.c_str());
    CHECK(glm::distance(player(), counting_at) < 0.01f, "the player moved in the countdown");

    swipe_up();
    run_for(60, model);
    CHECK(flat(player(), counting_at) > 1.0f, "the player didn't drive after the countdown");
    session.ui_request("pause", "{}");
    run_for(2, model);
    CHECK(std::atoi(field(model, "distance").c_str()) >= 1 &&
              std::atoi(field(model, "distance").c_str()) <= 12,
          "run log distance: %s (drove %.1f m)", model.c_str(), flat(player(), counting_at));
    CHECK(field(model, "phase") == "paused", "after pause: %s", model.c_str());
    const glm::vec3 paused_at = player();
    run_for(120, model);
    CHECK(glm::distance(player(), paused_at) < 0.01f, "the player moved while paused");
    session.ui_request("menu", "{}");  // The pause menu's Menu button.
    run_for(1, model);
    CHECK(field(model, "phase") == "menu", "pause -> menu: %s", model.c_str());

    std::set<std::string> spawns;
    for (int run = 0; run < 8; ++run) {
        session.ui_request("play", "{}");
        run_for(3 * 60 + 1 + run * 7, model);
        CHECK(field(model, "phase") == "playing" && field(model, "outcome").empty(), "run %d: %s",
              run, model.c_str());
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
    const std::optional<coin_rush::Start> start = coin_rush::entrance_start(maze);
    CHECK(start && spawns == std::set<std::string>({start->node}),
          "runs didn't all start next to the entrance (%zu starts)", spawns.size());
}

// Hunter markers' maths (docs/markers.md): rail distances, walls hiding hunters, directions.
void test_marker_math(const coin_rush::Maze& maze, const scene::Scene& scene) {
    const coin_rush::RailPaths paths(maze.graph);
    CHECK(!paths.empty(), "no rail paths");
    // Same rail: straight; the rail up from the start's west corner (x = -2.25) runs from
    // z = 29.25 to 56.25.
    CHECK(std::abs(paths.distance({-2.25f, 50}, {-2.25f, 40}) - 10.0f) < 0.05f, "same rail: %.2f",
          paths.distance({-2.25f, 50}, {-2.25f, 40}));
    // Round that corner at (-2.25, 56.25), now a 5 m arc between two nodes: 5 m to the arc,
    // its chord (5 x sqrt 2, node to node lines), 4 m on.
    const float corner = paths.distance({-2.25f, 46.25f}, {6.75f, 56.25f});
    CHECK(std::abs(corner - (9.0f + 5.0f * std::sqrt(2.0f))) < 0.05f, "corner: %.2f", corner);
    // Through the maze, never shorter than a straight line, symmetric.
    const float d = paths.distance({-29.25f, 0}, {24.75f, -20});
    CHECK(d >= glm::distance(glm::vec2(-29.25f, 0), glm::vec2(24.75f, -20)) && std::abs(d - paths.distance({24.75f, -20}, {-29.25f, 0})) < 0.05f,
          "across: %.2f", d);

    std::vector<coin_rush::WallRect> walls;
    for (const scene::Entity& e : scene.entities) {
        if (e.name.rfind("Wall ", 0) != 0) continue;
        const glm::vec3 c = e.transform.position, h = glm::abs(e.transform.scale);
        walls.push_back({c.x - h.x, c.z - h.z, c.x + h.x, c.z + h.z});
    }
    CHECK(!walls.empty(), "no wall boxes");
    // Down a corridor: seen; across the rock to the vase's dead end: hidden.
    CHECK(coin_rush::line_of_sight({-2.25f, 50}, {-2.25f, 33}, walls), "corridor blocked");
    CHECK(!coin_rush::line_of_sight({-2.25f, 45}, {11.25f, 45}, walls), "seen through a wall");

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
        return coin_rush::mark_hunter(paths, walls, {-2.25f, 50}, {0, -1}, h, last);
    };
    CHECK(mark({-2.25f, 42}, 9.0f).danger, "8 m and coming: no danger");
    CHECK(!mark({-2.25f, 42}, 7.0f).danger, "8 m and leaving: danger");
    CHECK(mark({-2.25f, 46}, 3.0f).danger, "4 m: no danger");
    CHECK(!mark({24.75f, -20}, 60.0f).danger, "far: danger");
}

// The "hunter_marks" model in play: the running hunters within kMarkSendRadius (50 m along the
// rails; docs/perf-plan.md P1), each with a direction, a distance and the flags; never idle ones.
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
    const auto check_listed = [&](const std::vector<std::string>& running, const char* what) {
        glm::vec2 player(0.0f);
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == "Player") player = {e.transform.position.x, e.transform.position.z};
        }
        for (const char* name : {"Blinky", "Pinky", "Inky", "Clyde"}) {
            const bool listed = marks.find(std::string("\"name\":\"") + name + "\"") != std::string::npos;
            const bool runs = std::find(running.begin(), running.end(), name) != running.end();
            float d = 1e9f;
            for (const scene::Entity& e : session.scene().entities) {
                if (e.name == name) d = paths.distance(player, {e.transform.position.x, e.transform.position.z});
            }
            if (!runs) {
                CHECK(!listed, "%s: idle %s listed: %s", what, name, marks.c_str());
            } else if (d < 48.0f) {
                CHECK(listed, "%s: %s at %.0f m missing: %s", what, name, static_cast<double>(d), marks.c_str());
            } else if (d > 52.0f) {
                CHECK(!listed, "%s: %s at %.0f m listed: %s", what, name, static_cast<double>(d), marks.c_str());
            }
        }
        int names = 0, fields = 0;
        for (size_t at = marks.find("\"name\":"); at != std::string::npos; at = marks.find("\"name\":", at + 1)) ++names;
        for (size_t at = marks.find("\"seen\":"); at != std::string::npos; at = marks.find("\"seen\":", at + 1)) ++fields;
        CHECK(fields == names && marks.find("\"pulse\":") != std::string::npos &&
                  (names == 0 || (marks.find("\"vz\":") != std::string::npos && marks.find("\"d\":") != std::string::npos)),
              "%s marks: %s", what, marks.c_str());
    };
    run_for(10);
    CHECK(marks.empty(), "marks sent on the start screen: %s", marks.c_str());
    session.ui_request("play", "{\"expedition\":2}");
    run_for(3 * 60 + 10);  // The countdown.
    for (int s = 0; s < 8; ++s) {  // Hunters leave home and come closer: judged every second.
        run_for(60);
        check_listed({"Blinky", "Pinky", "Inky", "Clyde"}, "Lost Treasure");
    }
    // First Discovery: only Blinky runs.
    session.ui_request("pause", "{}");
    run_for(1);
    session.ui_request("play", "{\"expedition\":1}");
    run_for(3 * 60 + 10);
    for (int s = 0; s < 6; ++s) {
        run_for(60);
        check_listed({"Blinky"}, "First Discovery");
    }
    session.stop();
}

}  // namespace

// The artifact table and the pedestal rules (docs/artifacts.md): take only while parked on a
// real artifact's node, one carried at a time; parked at another real one, swap (the carried
// one stays on that pedestal); a fake is revealed by stopping on it, never taken or swapped;
// the next run keeps the swapped places and the first pedestal gets what was carried.
void test_pedestal_rules(const coin_rush::Maze& maze) {
    using coin_rush::Rarity;
    CHECK(coin_rush::rarity_points(Rarity::Common) == 1 &&
              coin_rush::rarity_points(Rarity::Uncommon) == 2 &&
              coin_rush::rarity_points(Rarity::Rare) == 4 &&
              coin_rush::rarity_points(Rarity::Legendary) == 8,
          "rarity points aren't 1 / 2 / 4 / 8");
    for (const coin_rush::Pedestal& p : maze.pedestals) {
        const auto item = coin_rush::item_info(p.item);
        CHECK(item && item->looks, "pedestal %s: unknown item %s", p.node.c_str(), p.item.c_str());
        if (item && item->fake) {
            CHECK(p.item == "fake_" + std::string(coin_rush::rarity_id(item->rarity)) &&
                      item->looks->rarity == item->rarity,
                  "%s looks like %s", p.item.c_str(), std::string(item->looks->id).c_str());
        }
    }
    CHECK(!coin_rush::item_info("fake_shiny") && !coin_rush::item_info("rock"), "unknown items");

    coin_rush::Pedestals pedestals(maze.pedestals);
    auto node_of = [&](const std::string& item) {
        for (const coin_rush::Pedestal& p : maze.pedestals)
            if (p.item == item) return p.node;
        return std::string();
    };
    const std::string mask = node_of("mask"), crown = node_of("crown"), fake = node_of("fake_rare");
    CHECK(!pedestals.stop(mask, false).offer, "driving past offers the artifact");
    CHECK(!pedestals.take(mask, false), "taken while driving past");
    CHECK(!pedestals.take(maze.entrance, true), "taken where there is no pedestal");
    const auto stop = pedestals.stop(mask, true);
    CHECK(stop.offer && !stop.swap && !stop.revealed, "parked at the mask: no Take offered");
    CHECK(!pedestals.swap(mask, true), "swapped with nothing carried");
    CHECK(pedestals.take(mask, true), "the mask couldn't be taken");
    CHECK(pedestals.carrying() && pedestals.carried_id() == "mask", "the mask isn't carried");
    CHECK(!pedestals.stop(mask, true).offer && !pedestals.stop(mask, true).swap,
          "the empty pedestal still offers something");
    const auto other = pedestals.stop(crown, true);
    CHECK(!other.offer && other.swap, "no swap offered at the crown while carrying the mask");
    CHECK(!pedestals.take(crown, true), "took a second artifact");
    CHECK(!pedestals.swap(crown, false), "swapped while driving past");
    CHECK(pedestals.swap(crown, true), "couldn't swap the mask for the crown");
    CHECK(pedestals.carried_id() == "crown" && pedestals.item_id(pedestals.find(crown)) == "mask" &&
              pedestals.carried_item().looks->id == std::string_view("crown"),
          "after the swap: carrying %s", pedestals.carried_id().c_str());
    CHECK(pedestals.stop(crown, true).swap, "the mask on the crown's pedestal can't be swapped back");
    CHECK(pedestals.stop(fake, true).revealed, "stopping on a fake didn't reveal it");
    CHECK(!pedestals.stop(fake, true).revealed, "a fake was revealed twice");
    CHECK(!pedestals.stop(fake, true).offer && !pedestals.stop(fake, true).swap, "a fake is offered");
    CHECK(!pedestals.swap(fake, true), "swapped for a fake");
    pedestals.reset();
    CHECK(!pedestals.carrying() && !pedestals.taken(pedestals.find(mask)) &&
              !pedestals.revealed(pedestals.find(fake)),
          "a new run didn't put everything back");
    CHECK(pedestals.item_id(pedestals.find(mask)) == "crown" &&
              pedestals.item_id(pedestals.find(crown)) == "mask",
          "the swap wasn't kept: %s / %s", pedestals.item_id(pedestals.find(mask)).c_str(),
          pedestals.item_id(pedestals.find(crown)).c_str());
    CHECK(!pedestals.take(fake, true), "a fake was taken");
    CHECK(pedestals.take(crown, true) && pedestals.carried_id() == "mask",
          "the mask on the crown's old pedestal couldn't be taken");
    pedestals.reset();  // Carried without a swap: back where it was.
    CHECK(pedestals.item_id(pedestals.find(crown)) == "mask", "an unswapped take moved the mask");
}

// In a run: parked at a pedestal the run model offers its artifact; Take carries it (hidden, the
// HUD slot shows it) and puts out its glow; at a second one Swap trades them (the carried one
// appears on that pedestal); a fake turns dull and says so; Play Again keeps the swapped places
// (and a swap back restores them for the tests after this one).
void test_take_in_run(const scene::Scene& scene, const std::string& content,
                      const coin_rush::Maze& maze) {
    runtime::Session session;
    session.start(scene, content);
    std::string model = start_playing(session);
    std::string player;
    for (const scene::Entity& e : session.scene().entities) {
        if (e.name == "Player") player = e.id;
    }
    auto node_of = [&](const std::string& item) {
        for (const coin_rush::Pedestal& p : maze.pedestals)
            if (p.item == item) return p.node;
        return std::string();
    };
    auto entity = [&](const std::string& name) -> const scene::Entity* {
        for (const scene::Entity& e : session.scene().entities)
            if (e.name == name) return &e;
        return nullptr;
    };
    auto park = [&](const std::string& item) {
        robots::place_robot(player, node_of(item), 0);
        for (int i = 0; i < 10; ++i) {
            session.tick();
            model = run_model(session, model);
        }
    };
    CHECK(entity("Artifact mask") && entity("Artifact Glow mask") &&
              entity("Artifact Glow mask")->light_shaft,
          "the scene has no mask with its glow (tools/artifacts.py)");
    CHECK(field(model, "offer").empty() && field(model, "carried").empty(), "model: %s",
          model.c_str());
    park("mask");
    CHECK(field(model, "offer") == "Golden Mask" && field(model, "offer_rarity") == "uncommon",
          "parked at the mask: %s", model.c_str());
    session.ui_request("take", "{}");
    session.tick();
    model = run_model(session, model);
    CHECK(field(model, "carried") == "Golden Mask" && field(model, "carried_icon") == "mask" &&
              field(model, "offer").empty(),
          "after Take: %s", model.c_str());
    const glm::vec3 mask_spot = entity("Artifact mask")->transform.position;
    const glm::vec3 crown_spot = entity("Artifact crown")->transform.position;
    const scene::Entity* carried = entity("Artifact mask");
    CHECK(carried && !carried->mesh && carried->parent.empty(), "the carried mask is still drawn");
    CHECK(!entity("Artifact Glow mask")->light_shaft, "the empty pedestal still glows");
    park("crown");
    CHECK(field(model, "offer") == "Pharaoh's Crown" && field(model, "swap") == "true",
          "parked at the crown while carrying: %s", model.c_str());
    session.ui_request("swap", "{}");
    session.tick();
    model = run_model(session, model);
    // Still parked there: the mask can be swapped back.
    CHECK(field(model, "carried") == "Pharaoh's Crown" && field(model, "offer") == "Golden Mask",
          "swapped: %s", model.c_str());
    CHECK(!entity("Artifact crown")->mesh && entity("Artifact mask")->mesh &&
              glm::distance(entity("Artifact mask")->transform.position, crown_spot) < 0.01f &&
              entity("Artifact Glow mask")->light_shaft,
          "after the swap the mask isn't on the crown's pedestal");
    park("fake_legendary");
    CHECK(field(model, "fake") == "Anubis Relic", "parked at a fake: %s", model.c_str());
    const scene::Entity* fake = entity("Artifact fake_legendary");
    CHECK(fake && fake->mesh && fake->mesh->material == "materials/artifact_fake.material.json" &&
              !entity("Artifact Glow fake_legendary")->light_shaft,
          "the revealed fake still looks real");
    session.ui_request("pause", "{}");
    session.ui_request("play", "{}");
    session.tick();
    model = run_model(session, model);
    CHECK(field(model, "carried").empty(), "a new run starts carrying: %s", model.c_str());
    CHECK(entity("Artifact crown")->mesh && entity("Artifact Glow crown")->light_shaft &&
              glm::distance(entity("Artifact crown")->transform.position, mask_spot) < 0.01f &&
              glm::distance(entity("Artifact mask")->transform.position, crown_spot) < 0.01f &&
              entity("Artifact fake_legendary")->mesh->material ==
                  "materials/artifact.material.json",
          "a new run didn't keep the swapped places");
    for (int i = 0; i < 3 * 60; ++i) session.tick();
    park("mask");  // The mask's old pedestal: the crown now.
    CHECK(field(model, "offer") == "Pharaoh's Crown", "the crown isn't where the mask was: %s",
          model.c_str());
    // Swap back for the tests after this one.
    session.ui_request("take", "{}");
    park("crown");
    session.ui_request("swap", "{}");
    session.tick();
    session.ui_request("pause", "{}");
    session.ui_request("play", "{}");
    session.tick();
    CHECK(glm::distance(entity("Artifact mask")->transform.position, mask_spot) < 0.01f &&
              glm::distance(entity("Artifact crown")->transform.position, crown_spot) < 0.01f,
          "swapping back didn't restore the places");
    session.stop();
}

// Escaping (milestone E3, docs/run-flow.md): parked at an exit empty-handed the HUD asks
// first and "escape" ends the run as Escaped; with an artifact the expedition escapes at once and
// the artifact joins the collection ("New!" only the first time); caught while carrying = Lost,
// the artifact vanishes and the collection stays as it was.
void test_escape(const scene::Scene& scene, const std::string& content,
                 const coin_rush::Maze& maze) {
    runtime::Session session;
    session.start(scene, content);
    std::string player;
    for (const scene::Entity& e : session.scene().entities) {
        if (e.name == "Player") player = e.id;
    }
    std::string model;
    auto run_for = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            session.tick();
            model = run_model(session, model);
        }
    };
    auto node_of = [&](const std::string& item) {
        for (const coin_rush::Pedestal& p : maze.pedestals)
            if (p.item == item) return p.node;
        return std::string();
    };
    auto park = [&](const std::string& node) {
        robots::place_robot(player, node, 0);
        run_for(10);
    };
    CHECK(!maze.exits.empty(), "no exits");
    if (maze.exits.empty()) return;
    const std::string model0 = run_model(session);
    const int collection0 = std::atoi(field(model0, "collection").c_str());
    const int points0 = std::atoi(field(model0, "points").c_str());
    CHECK(field(model0, "unlock_points") == "4" &&
              model0.find("\"artifacts\":[{\"id\":\"vase\",\"name\":\"Ancient Vase\",\"rarity\":\"common\",\"points\":1,\"owned\":") != std::string::npos,
          "collection fields: %s", model0.c_str());

    // Empty-handed: the exit asks; leaving escapes.
    model = start_playing(session, model);
    run_for(30);
    park(maze.exits[0]);
    CHECK(field(model, "phase") == "playing" && field(model, "exit_offer") == "true",
          "parked at an exit empty-handed: %s", model.c_str());
    session.ui_request("escape", "{}");
    run_for(1);
    CHECK(field(model, "phase") == "over" && field(model, "outcome") == "escaped" &&
              field(model, "new_artifact") == "false" &&
              std::atoi(field(model, "collection").c_str()) == collection0,
          "left empty-handed: %s", model.c_str());

    // With the scarab: escapes at once, new in the collection.
    for (int round = 0; round < 2; ++round) {
        model = start_playing(session, model);
        park(node_of("scarab"));
        session.ui_request("take", "{}");
        run_for(1);
        CHECK(field(model, "carried") == "Golden Scarab", "round %d: %s", round, model.c_str());
        CHECK(field(model, "dead_ends") == "1" && field(model, "dead_ends_total") == "9",
              "run log, parked at the scarab: %s", model.c_str());
        park(maze.exits[maze.exits.size() - 1]);
        CHECK(field(model, "outcome") == "escaped" &&
                  field(model, "new_artifact") == (round == 0 ? "true" : "false") &&
                  std::atoi(field(model, "collection").c_str()) == collection0 + 1 &&
                  std::atoi(field(model, "points").c_str()) == points0 + 1,
              "round %d, escaped with the scarab: %s", round, model.c_str());
    }

    // Caught while carrying the mask: Lost, the mask gone, the collection unchanged.
    model = start_playing(session, model, 2);
    park(node_of("mask"));
    session.ui_request("take", "{}");
    run_for(1);
    for (int i = 0; i < 120 * 60 && field(model, "phase") == "playing"; ++i) run_for(1);
    CHECK(field(model, "outcome") == "lost" &&
              std::atoi(field(model, "collection").c_str()) == collection0 + 1 &&
              std::atoi(field(model, "points").c_str()) == points0 + 1 &&
              model.find("\"id\":\"mask\",\"name\":\"Golden Mask\",\"rarity\":\"uncommon\",\"points\":2,\"owned\":false") != std::string::npos,
          "caught carrying the mask: %s", model.c_str());
    for (const scene::Entity& e : session.scene().entities) {
        if (e.name == "Artifact mask") CHECK(!e.mesh, "the lost mask is still drawn");
    }
    session.stop();
}

// The expeditions (docs/expedition.md "Expeditions", code/core/expeditions.hpp): the scene has
// First Discovery (Blinky alone, slow) and Lost Treasure (all four). In each run only its hunters
// leave home, and none stands still once out (no hunter gets stuck); the others stay parked at
// home all run. In First Discovery Blinky follows a player waiting at the end of a dead end
// (the vase's pedestal) into it and catches them there.
void test_expeditions(const scene::Scene& scene, const std::string& content,
                      const coin_rush::Maze& maze) {
    using coin_rush::Hunter;
    std::vector<std::string> problems;
    const std::vector<coin_rush::ExpeditionPlan> plans = coin_rush::load_expeditions(scene, &problems);
    CHECK(problems.empty(), "%s", problems.empty() ? "" : problems[0].c_str());
    CHECK(plans.size() == 2, "%zu expeditions", plans.size());
    if (plans.size() != 2) return;
    CHECK(plans[0].title == "First Discovery" && plans[0].hunters == std::vector<Hunter>{Hunter::Blinky} &&
              plans[0].hunter_speed < plans[1].hunter_speed,
          "First Discovery: %s, %zu hunters", plans[0].title.c_str(), plans[0].hunters.size());
    CHECK(plans[1].title == "Lost Treasure" && plans[1].hunters.size() == 4, "Lost Treasure: %s",
          plans[1].title.c_str());
    // Release order and modes follow the plan.
    const coin_rush::ExpeditionPlan& all = plans[1];
    CHECK(all.release_tick(Hunter::Blinky) == all.first_release_ticks &&
              all.release_tick(Hunter::Clyde) == all.first_release_ticks + 3 * all.release_gap_ticks &&
              plans[0].release_tick(Hunter::Pinky) == -1,
          "release ticks");
    CHECK(plans[0].mode(Hunter::Pinky, 100000) == coin_rush::HunterMode::Home &&
              plans[0].mode(Hunter::Blinky, plans[0].first_release_ticks - 1) == coin_rush::HunterMode::Home &&
              plans[0].mode(Hunter::Blinky, plans[0].first_release_ticks) == coin_rush::HunterMode::Chase,
          "modes (no scatter: hunting at once)");
    CHECK(plans[0].cunning < plans[1].cunning && plans[1].cunning == 1.0f,
          "cunning %.2f, %.2f", static_cast<double>(plans[0].cunning),
          static_cast<double>(plans[1].cunning));
    // An empty scene falls back to the old chase: all four.
    CHECK(coin_rush::load_expeditions(scene::Scene{}).size() == 1 &&
              coin_rush::load_expeditions(scene::Scene{})[0].hunters.size() == 4,
          "fallback expedition");

    std::string vase;
    for (const coin_rush::Pedestal& p : maze.pedestals) {
        if (p.item == "vase") vase = p.node;
    }
    const char* names[] = {"Blinky", "Pinky", "Inky", "Clyde"};
    for (int expedition = 1; expedition <= 2; ++expedition) {
        const coin_rush::ExpeditionPlan& plan = plans[static_cast<size_t>(expedition - 1)];
        runtime::Session session;
        session.start(scene, content);
        std::string player;
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == "Player") player = e.id;
        }
        const auto where = [&](const char* name) {
            for (const scene::Entity& e : session.scene().entities) {
                if (e.name == name) return e.transform.position;
            }
            return glm::vec3(-1000.0f);
        };
        std::string model = start_playing(session, "", expedition);
        CHECK(field(model, "expedition") == std::to_string(expedition) &&
                  field(model, "hunters") == std::to_string(plan.hunters.size()) &&
                  model.find("\"expeditions\":[{\"title\":\"First Discovery\"") != std::string::npos,
              "expedition %d: %s", expedition, model.c_str());
        if (expedition == 1) robots::place_robot(player, vase, 0);  // Waits in the vase's dead end.
        std::vector<glm::vec3> homes, last;
        for (const char* n : names) homes.push_back(where(n));
        last = homes;
        std::vector<int> still(4, 0), longest_still(4, 0);
        std::vector<bool> left(4, false);
        int caught_tick = -1;
        for (int t = 0; t < 150 * 60 && caught_tick < 0; ++t) {
            session.tick();
            model = run_model(session, model);
            if (field(model, "phase") == "over") caught_tick = t;
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 at = where(names[i]);
                left[static_cast<size_t>(i)] =
                    left[static_cast<size_t>(i)] || glm::distance(at, homes[static_cast<size_t>(i)]) > 0.5f;
                const bool moved = glm::distance(at, last[static_cast<size_t>(i)]) > 1e-4f;
                last[static_cast<size_t>(i)] = at;
                int& s = still[static_cast<size_t>(i)];
                s = moved ? 0 : s + 1;
                if (left[static_cast<size_t>(i)] && caught_tick < 0)
                    longest_still[static_cast<size_t>(i)] = std::max(longest_still[static_cast<size_t>(i)], s);
            }
        }
        std::printf("coin_rush_test: %s: caught after %.1f s by %s\n", plan.title.c_str(),
                    caught_tick / 60.0, field(model, "caught_by").c_str());
        for (int i = 0; i < 4; ++i) {
            const bool runs = plan.runs(static_cast<Hunter>(i));
            CHECK(left[static_cast<size_t>(i)] == runs, "%s: %s %s home", plan.title.c_str(), names[i],
                  runs ? "never left" : "left");
            // A U-turn at a dead end stops the robot for a moment (0.3 s turn); never 1 s.
            CHECK(longest_still[static_cast<size_t>(i)] < 60, "%s: %s stood still %.1f s",
                  plan.title.c_str(), names[i], longest_still[static_cast<size_t>(i)] / 60.0);
        }
        CHECK(caught_tick >= 0 && field(model, "outcome") == "lost", "%s: nobody caught the player: %s",
              plan.title.c_str(), model.c_str());
        if (expedition == 1) {
            CHECK(field(model, "caught_by") == "Blinky", "First Discovery: caught by %s",
                  field(model, "caught_by").c_str());
            // Caught in there: the player is still at the end of the vase's dead end.
            const scene::Entity* p = session.scene().find(player);
            const rails::Node* end = maze.graph.find_node(vase);
            CHECK(p && end && glm::distance(p->transform.position, end->data.position) < 3.0f,
                  "the player left the dead end");
        }
        session.stop();
    }
}

// The collection (docs/expedition.md "Collection", "Unlocks"): only real artifacts, each once;
// rarity points; Location 2 unlocks at 4 points; the saved text round-trips.
void test_collection() {
    coin_rush::Collection c;
    CHECK(c.size() == 0 && c.points() == 0 && !c.location2_unlocked(), "empty collection");
    CHECK(c.add("scarab") && !c.add("scarab"), "the scarab is added once");
    CHECK(!c.add("fake_rare") && !c.add("coin") && c.size() == 1, "fakes and unknown ids aren't collected");
    CHECK(c.add("vase") && c.points() == 2 && !c.location2_unlocked(), "two commons: 2 points, locked");
    CHECK(c.add("mask") && c.points() == 4 && c.location2_unlocked(), "+ the mask: 4 points, unlocked");
    CHECK(c.to_text() == "vase scarab mask", "saved text: %s", c.to_text().c_str());
    const coin_rush::Collection back = coin_rush::Collection::from_text("anubis old_thing vase anubis");
    CHECK(back.ids() == std::vector<std::string>({"vase", "anubis"}) && back.points() == 9,
          "loaded: %s", back.to_text().c_str());
    coin_rush::Collection rare;
    rare.add("crown");
    CHECK(rare.points() == 4 && rare.location2_unlocked(), "one rare unlocks Location 2");
}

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
    test_collection();

    std::optional<coin_rush::Maze> maze = coin_rush::load_maze(*scene, project->content, error);
    CHECK(maze.has_value(), "%s", error.c_str());
    if (maze) {
        test_maze_rules(*maze, *scene);
        test_maze_check_catches_dead_end(*maze);
        test_pedestal_rules(*maze);
        test_take_in_run(*scene, project->content, *maze);
        test_escape(*scene, project->content, *maze);
        test_expeditions(*scene, project->content, *maze);
        test_run_flow(*scene, project->content, *maze);
        test_marker_math(*maze, *scene);
        test_marks_model(*scene, project->content, *maze);
        test_chase_map(*maze);
        test_chase_roles(*maze);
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
