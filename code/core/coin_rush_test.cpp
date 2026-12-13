// coin_rush_test: Coin Rush's start scene loads and plays with the game's code: the coin race
// against the bot (docs/gameplay.md), the run flow (docs/run-flow.md), the maze's layout rules
// (docs/maze.md) and the bot's badge (docs/markers.md). Exit code 0 = pass (ctest, label
// game:coin_rush).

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
#include "core/bot.hpp"
#include "core/coins.hpp"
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

constexpr const char* kCoinPrefab = "prefabs/coin.prefab.json";

// The latest "run" model a session published ("" = none).
std::string run_model(runtime::Session& session, std::string last = "") {
    for (const auto& [name, json] : session.take_ui_models()) {
        if (name == "run") last = json;
    }
    return last;
}

// Taps Play: the race is on at once; a few ticks for good measure.
std::string start_playing(runtime::Session& session, std::string model = "") {
    session.ui_request("play", "{}");
    for (int i = 0; i < 2; ++i) {
        session.tick();
        model = run_model(session, model);
    }
    return model;
}

// A JSON field's text in a flat model ("" = missing): "you" -> "12", "phase" -> "playing".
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

int number_field(const std::string& json, const std::string& name) {
    return std::atoi(field(json, name).c_str());
}

// The menu: 0 : 0, every coin out (an odd number: no draw), the near ones drawn.
void test_run(const scene::Scene& scene, const std::string& content) {
    runtime::Session session;
    session.start(scene, content);
    for (int i = 0; i < 120; ++i) session.tick();
    const std::string model = run_model(session);
    int coins = 0, drawn = 0;
    for (const scene::Entity& e : session.scene().entities) {
        if (e.prefab != kCoinPrefab) continue;
        ++coins;
        drawn += e.mesh ? 1 : 0;
    }
    session.stop();
    CHECK(field(model, "phase") == "menu" && field(model, "you") == "0" &&
              field(model, "bot") == "0" && field(model, "has_bot") == "true",
          "run model: %s", model.c_str());
    CHECK(number_field(model, "coins") == coins && number_field(model, "coins_left") == coins,
          "%d coins in the scene, model: %s", coins, model.c_str());
    CHECK(coins > 100 && coins % 2 == 1, "%d coins in the race (odd, over 100 expected)", coins);
    CHECK(drawn > 0, "%d of %d coins drawn on the menu", drawn, coins);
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
                  "rail %s: coins %.2f m apart", rail.c_str(), static_cast<double>(gap));
        }
        // Not on a junction or its entrance: past the curves (junction_radius) + half a coin.
        const rails::Edge* edge = nullptr;
        for (const rails::Edge& e : maze.graph.edges) {
            if (e.id == rail) edge = &e;
        }
        if (!edge) continue;
        for (const auto& [end, at] : {std::pair{edge->from.node, s.front()},
                                      std::pair{edge->to.node, bake->length - s.back()}}) {
            const rails::Node* node = maze.graph.find_node(end);
            CHECK(node && at >= node->data.junction_radius + 0.5f,
                  "rail %s: a coin %.2f m from junction %s", rail.c_str(),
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
        // Over the track: kCoinHeight up from the rail's centre line (ride height 0 here).
        CHECK(glm::length(c.position - (f.position + f.up * coin_rush::kCoinHeight)) < 0.01f,
              "coin on rail %s is off the track",
              c.rail.c_str());
        CHECK(glm::dot(c.forward, f.tangent) > 0.99f, "coin on rail %s isn't along it",
              c.rail.c_str());
    }
    std::printf("coin_rush_test: %zu coin spots on %zu rails\n", spots.size(), per_rail.size());
}

// The start scene's maze keeps every layout rule, and the player starts on a spawn.
// Every junction turns with the engine's default radius 4 (the free-flowing track, Dec 8 2026).
void test_maze_rules(const coin_rush::Maze& maze, const scene::Scene& scene) {
    for (const std::string& problem : coin_rush::check_maze(maze)) {
        CHECK(false, "maze: %s", problem.c_str());
    }
    for (const rails::Node& n : maze.graph.nodes) {
        CHECK(std::abs(n.data.junction_radius - 4.0f) < 0.001f, "node %s: junction radius %.1f",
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
    CHECK(seconds < 150.0f, "covering the maze took %.0f s", static_cast<double>(seconds));
}

// The coins placed in the editor (layer "coins", tools/coin_layout.py): an odd number, hovering
// over the rails, none on a junction or its entrance.
void test_placed_coins(const coin_rush::Maze& maze, const scene::Scene& scene) {
    int placed = 0;
    for (const scene::Entity& e : scene.entities) {
        if (e.prefab != kCoinPrefab) continue;
        ++placed;
        const glm::vec3 p = e.transform.position;
        float nearest = 1e9f;
        for (const rails::Node& n : maze.graph.nodes) {
            const glm::vec2 d(p.x - n.data.position.x, p.z - n.data.position.z);
            nearest = std::min(nearest, glm::length(d));
            CHECK(glm::length(d) >= n.data.junction_radius + 0.38f,
                  "%s is %.2f m from junction %s", e.name.c_str(),
                  static_cast<double>(glm::length(d)), n.id.c_str());
        }
        // Over the track (some rails run up on pillars): 0.4-0.6 m over the nearest rail point.
        float hover = 1e9f;
        for (const coin_rush::CoinSpot& s : coin_rush::coin_spots(maze.graph, 0.0f, 0.5f)) {
            const glm::vec3 rail = s.position - glm::vec3(0.0f, coin_rush::kCoinHeight, 0.0f);
            if (glm::length(glm::vec2(rail.x - p.x, rail.z - p.z)) < 0.5f) {
                hover = std::min(hover, std::abs(p.y - rail.y));
            }
        }
        CHECK(hover > 0.3f && hover < 0.7f, "%s hovers %.2f m over the track", e.name.c_str(),
              static_cast<double>(hover));
    }
    CHECK(placed > 100 && placed % 2 == 1, "%d coins placed in the scene (odd, over 100)", placed);
    std::printf("coin_rush_test: %d coins placed in the scene\n", placed);
}

// The board: a coin is taken once, only within reach; the race is done when the last one is
// gone; more coins wins.
void test_board(const coin_rush::Maze& maze) {
    coin_rush::CoinBoard board(coin_rush::coin_spots(maze.graph));
    const int n = board.total();
    const glm::vec3 first = board.spots()[0].position;
    CHECK(board.collect(first).size() == 1, "the first coin wasn't taken");
    CHECK(board.collect(first).empty(), "a coin was taken twice");
    CHECK(!board.out(0) && board.left() == n - 1, "coin 0 still out, %d left", board.left());
    CHECK(board.collect(glm::vec3(1000.0f)).empty(), "a coin out of reach was taken");
    CHECK(board.collect(board.spots()[1].position + glm::vec3(0.0f, 7.0f, 0.0f)).empty(),
          "a coin was taken from a bridge 7 m above it");
    CHECK(!board.done(), "the race ended with coins out");
    for (int i = 0; i < n; ++i) board.collect(board.spots()[static_cast<size_t>(i)].position);
    CHECK(board.done() && board.left() == 0, "all coins taken, %d left", board.left());
    CHECK(coin_rush::you_win(60, 59) && !coin_rush::you_win(59, 60) && !coin_rush::you_win(5, 5),
          "you_win");
}

// Every coin is on a rail (each placed coin within 2 m of a plain rail), and each rail of the
// maze has some.
void test_coin_routes(const coin_rush::Maze& maze, const std::vector<coin_rush::CoinSpot>& placed) {
    robots::RailMap map;
    map.build(maze.graph);
    const coin_rush::CoinRoutes routes(map, placed);
    size_t on_rails = 0, rails_with_coins = 0;
    for (const robots::RailMap::Track& t : map.tracks()) {
        if (t.junction) continue;
        on_rails += routes.coins_on(t.id).size();
        rails_with_coins += routes.coins_on(t.id).empty() ? 0 : 1;
    }
    CHECK(on_rails == placed.size(), "%zu of %zu coins on a rail", on_rails, placed.size());
    CHECK(rails_with_coins == maze.graph.edges.size(), "coins on %zu of %zu rails",
          rails_with_coins, maze.graph.edges.size());
}

// The bot's brain at every intersection: with one coin left, it takes the exit whose leg holds
// that coin; with none in sight it still picks an exit, never back.
void test_bot_brain(const coin_rush::Maze& maze, const std::vector<coin_rush::CoinSpot>& placed) {
    robots::RailMap map;
    map.build(maze.graph);
    const coin_rush::CoinRoutes routes(map, placed);
    const glm::vec3 far_away(1000.0f, 0.0f, 1000.0f);  // You: nowhere near.
    int checked = 0;
    for (size_t n = 0; n < map.nodes().size(); ++n) {
        const robots::RailMap::NodeInfo& info = map.nodes()[n];
        if (!info.intersection()) continue;
        const int node = static_cast<int>(n);
        for (int entry = 0; entry < static_cast<int>(info.node->ports.size()); ++entry) {
            if (info.turns[static_cast<size_t>(entry)].empty()) continue;
            for (int exit : info.turns[static_cast<size_t>(entry)]) {
                if (exit == entry) continue;
                const coin_rush::Leg leg = coin_rush::walk_leg(map, node, exit);
                CHECK(leg.to.node >= 0 && leg.to.node != node, "node %d port %d leads nowhere",
                      node, exit);
                int coin = -1;
                for (const std::string& rail : leg.rails) {
                    if (coin < 0 && !routes.coins_on(rail).empty()) coin = routes.coins_on(rail).front();
                }
                if (coin < 0) continue;
                std::vector<bool> out(placed.size(), false);
                out[static_cast<size_t>(coin)] = true;
                const std::optional<robots::Swipe> s =
                    coin_rush::choose_bot_swipe(map, routes, node, entry, out, far_away);
                CHECK(s.has_value(), "node %d entry %d: no way", node, entry);
                if (!s) continue;
                const int chosen = map.resolve(node, entry, *s);
                CHECK(chosen == exit, "node %d entry %d: one coin out by port %d, went %d", node,
                      entry, exit, chosen);
                ++checked;
            }
            const std::vector<bool> none(placed.size(), false);
            const std::optional<robots::Swipe> s =
                coin_rush::choose_bot_swipe(map, routes, node, entry, none, far_away);
            CHECK(s && map.resolve(node, entry, *s) != entry, "node %d entry %d: no coins, turned back",
                  node, entry);
        }
    }
    CHECK(checked > 20, "only %d choices checked", checked);
}

// The bot alone, driven by its brain the way its robot driver is in a race: it never stops and
// never turns back, and takes every coin of the maze in good time.
void test_bot_clears_maze(const coin_rush::Maze& maze, const std::vector<coin_rush::CoinSpot>& placed) {
    robots::RailMap map;
    map.build(maze.graph);
    const coin_rush::CoinRoutes routes(map, placed);
    coin_rush::CoinBoard board(placed);
    const int start = map.find_node(maze.spawns.front());
    robots::Rider rider = robots::park_rider(map, start, 0, 9.8f * coin_rush::kBotSpeedShare);
    const glm::vec3 you(1000.0f);
    int stops = 0, reverses = 0, done_at = -1;
    bool moved = false;
    for (int t = 0; t < 300 * 60 && done_at < 0; ++t) {
        const bool deciding =
            rider.parked || (!rider.plan && rider.brake == robots::Rider::Brake::None &&
                             !map.tracks()[static_cast<size_t>(rider.track)].junction);
        if (deciding) {
            const coin_rush::Stop at = coin_rush::decision_point(map, rider);
            if (at.node >= 0) {
                if (const std::optional<robots::Swipe> s = coin_rush::choose_bot_swipe(
                        map, routes, at.node, at.entry, board.out_flags(), you)) {
                    robots::swipe(map, rider, *s);
                }
            }
        }
        const int dir = rider.dir, track = rider.track;
        const bool was_parked = rider.parked;
        robots::step(map, rider);
        moved |= !rider.parked;
        if (moved && rider.parked && !was_parked) ++stops;
        if (!rider.parked && !was_parked && rider.track == track && rider.dir != dir) ++reverses;
        board.collect(robots::pose(map, rider).position);
        if (board.done()) done_at = t;
    }
    std::printf("coin_rush_test: the bot alone took %d of %d coins%s %.0f s\n",
                board.total() - board.left(), board.total(), done_at >= 0 ? " in" : ", gave up after",
                static_cast<double>(done_at >= 0 ? done_at : 300 * 60) / 60.0);
    CHECK(stops == 0, "the bot stopped %d times", stops);
    CHECK(reverses == 0, "the bot turned back %d times", reverses);
    CHECK(done_at >= 0 && done_at < 180 * 60, "the bot didn't take every coin in 3 minutes");
}

// A race between two brains on the rails (no contacts): "you" are the bot's brain at your own
// top speed (a player who routes as well as the bot), the bot at its speed share. Returns the
// seconds until the last coin went and the score. Prints the race length the tuning aims at
// (60-90 s, docs/gameplay.md "Race length").
struct SimRace {
    float seconds = -1.0f;
    int you = 0;
    int bot = 0;
    int lead_changes = 0;
};
SimRace simulate_race(const robots::RailMap& map, const coin_rush::CoinRoutes& routes,
                      const std::vector<coin_rush::CoinSpot>& coins, int you_start, int bot_start,
                      float you_speed, float bot_speed, int you_depth) {
    coin_rush::CoinBoard board(coins);
    robots::Rider riders[2] = {robots::park_rider(map, you_start, 0, you_speed),
                               robots::park_rider(map, bot_start, 0, bot_speed)};
    coin_rush::BotRules rules[2];
    rules[0].depth = you_depth;
    SimRace race;
    int score[2] = {0, 0};
    int leader = 0;
    for (int t = 0; t < 300 * 60; ++t) {
        glm::vec3 at[2];
        for (int k = 0; k < 2; ++k) at[k] = robots::pose(map, riders[k]).position;
        for (int k = 0; k < 2; ++k) {
            robots::Rider& rider = riders[k];
            const bool deciding =
                rider.parked || (!rider.plan && rider.brake == robots::Rider::Brake::None &&
                                 !map.tracks()[static_cast<size_t>(rider.track)].junction);
            if (deciding) {
                const coin_rush::Stop stop = coin_rush::decision_point(map, rider);
                if (stop.node >= 0) {
                    if (const std::optional<robots::Swipe> s = coin_rush::choose_bot_swipe(
                            map, routes, stop.node, stop.entry, board.out_flags(), at[1 - k], rules[k])) {
                        robots::swipe(map, rider, *s);
                    }
                }
            }
            robots::step(map, rider);
            score[k] += static_cast<int>(board.collect(robots::pose(map, rider).position).size());
        }
        const int now = score[0] > score[1] ? 1 : score[1] > score[0] ? 2 : leader;
        if (now != leader && leader != 0) ++race.lead_changes;
        leader = now;
        if (board.done()) {
            race.seconds = static_cast<float>(t) / 60.0f;
            break;
        }
    }
    race.you = score[0];
    race.bot = score[1];
    return race;
}

// Race lengths for the tuning (no checks beyond "it ends"): from every spawn against the bot on
// the spawn farthest away, a player as good as the bot and a weaker one (looks one leg ahead,
// drives 90 % as fast as the top speed on average), with all coins and with every other one.
void test_race_length(const coin_rush::Maze& maze, const std::vector<coin_rush::CoinSpot>& placed) {
    robots::RailMap map;
    map.build(maze.graph);
    std::vector<coin_rush::CoinSpot> half;
    for (size_t i = 0; i < placed.size(); i += 2) half.push_back(placed[i]);
    const float top = 9.8f;
    struct Kind {
        const char* name;
        float speed;
        int depth;
    };
    const Kind kinds[] = {{"good player", top, 4}, {"weaker player", 0.9f * top, 1}};
    const std::vector<coin_rush::CoinSpot>* sets[] = {&placed, &half};
    for (const std::vector<coin_rush::CoinSpot>* coins : sets) {
        const coin_rush::CoinRoutes routes(map, *coins);
        for (const Kind& kind : kinds) {
            for (const float share : {0.85f, coin_rush::kBotSpeedShare, 1.0f}) {
                float sum = 0.0f, shortest = 1e9f, longest = 0.0f;
                int wins = 0, races = 0, changes = 0;
                for (const std::string& you : maze.spawns) {
                    const rails::Node* yn = maze.graph.find_node(you);
                    std::string far;
                    float far_d = -1.0f;
                    for (const std::string& other : maze.spawns) {
                        const rails::Node* on = maze.graph.find_node(other);
                        if (other == you || !yn || !on) continue;
                        const float d = glm::distance(yn->data.position, on->data.position);
                        if (d > far_d) {
                            far_d = d;
                            far = other;
                        }
                    }
                    const SimRace r = simulate_race(map, routes, *coins, map.find_node(you),
                                                    map.find_node(far), kind.speed, top * share,
                                                    kind.depth);
                    CHECK(r.seconds > 0.0f, "a simulated race from %s didn't end", you.c_str());
                    if (r.seconds <= 0.0f) continue;
                    ++races;
                    sum += r.seconds;
                    shortest = std::min(shortest, r.seconds);
                    longest = std::max(longest, r.seconds);
                    wins += r.you > r.bot ? 1 : 0;
                    changes += r.lead_changes;
                }
                if (races == 0) continue;
                std::printf(
                    "coin_rush_test: race sim, %zu coins, %s vs bot at %.0f %%: %.0f s on average "
                    "(%.0f-%.0f s), you won %d of %d, %.1f lead changes a race\n",
                    coins->size(), kind.name, static_cast<double>(share * 100.0f),
                    static_cast<double>(sum / static_cast<float>(races)),
                    static_cast<double>(shortest), static_cast<double>(longest), wins, races,
                    static_cast<double>(changes) / races);
            }
        }
    }
}

// The bot and a player parked in its way: at every intersection, when the way into the node you
// are parked on has no coins left before you and another way is open, the bot takes another (it
// would only bounce off you, again and again, for the coins beyond you); the same for a player
// stopped on a rail.
void test_bot_avoids_parked_player(const coin_rush::Maze& maze,
                                   const std::vector<coin_rush::CoinSpot>& placed) {
    robots::RailMap map;
    map.build(maze.graph);
    const coin_rush::CoinRoutes routes(map, placed);
    int checked = 0;
    for (size_t n = 0; n < map.nodes().size(); ++n) {
        const robots::RailMap::NodeInfo& info = map.nodes()[n];
        if (!info.intersection()) continue;
        const int node = static_cast<int>(n);
        for (int entry = 0; entry < static_cast<int>(info.node->ports.size()); ++entry) {
            std::vector<coin_rush::Leg> legs;
            for (int exit : info.turns[static_cast<size_t>(entry)]) {
                if (exit != entry) legs.push_back(coin_rush::walk_leg(map, node, exit));
            }
            if (legs.size() < 2) continue;
            for (const coin_rush::Leg& into : legs) {
                for (int as_rail = 0; as_rail < 2; ++as_rail) {
                    coin_rush::Blocked blocked;
                    if (as_rail) {
                        if (into.rails.empty()) continue;
                        blocked.rail = into.rails.front();
                    } else {
                        if (into.to.node < 0 || into.to.node == node) continue;
                        blocked.node = into.to.node;
                    }
                    bool open = false;  // Another way that doesn't run into you.
                    for (const coin_rush::Leg& l : legs) open |= !coin_rush::leg_blocked(l, blocked);
                    if (!open) continue;
                    // Every coin out but those on the way into you.
                    std::vector<bool> out(placed.size(), true);
                    for (const coin_rush::Leg& l : legs) {
                        if (!coin_rush::leg_blocked(l, blocked)) continue;
                        for (const std::string& rail : l.rails) {
                            for (int c : routes.coins_on(rail)) out[static_cast<size_t>(c)] = false;
                        }
                    }
                    const glm::vec3 you = blocked.node >= 0
                                              ? map.nodes()[static_cast<size_t>(blocked.node)].node->data.position
                                              : glm::vec3(1000.0f);
                    const std::optional<robots::Swipe> s = coin_rush::choose_bot_swipe(
                        map, routes, node, entry, out, you, {}, blocked);
                    CHECK(s.has_value(), "node %d entry %d: no way", node, entry);
                    if (!s) continue;
                    const coin_rush::Leg went = coin_rush::walk_leg(map, node, map.resolve(node, entry, *s));
                    CHECK(!coin_rush::leg_blocked(went, blocked),
                          "node %d entry %d: drove into you parked on %s", node, entry,
                          as_rail ? blocked.rail.c_str() : "a node");
                    ++checked;
                }
            }
        }
    }
    CHECK(checked > 10, "only %d blocked choices checked", checked);
}

// A whole race where you never swipe: the bot takes the coins, the last one ends the race and
// you lose; everything stands still, Play Again starts 0 : 0. (Your robot here passes through
// the bot, so the race tests the bot's brain, not who blocks whom.)
void test_race(scene::Scene scene, const std::string& content) {
    for (scene::Entity& e : scene.entities) {
        if (e.name != "Player") continue;
        for (auto& box : e.module_components) {
            if (auto* r = scene::module_component_as<robots::Robot>(*box)) r->contact_group = "bot";
        }
    }
    runtime::Session session;
    session.start(scene, content);
    const auto where = [&](const char* name) {
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == name) return e.transform.position;
        }
        return glm::vec3(-1000.0f);
    };
    std::string model = start_playing(session);
    CHECK(field(model, "phase") == "playing", "Play didn't start a race: %s", model.c_str());
    int over_at = -1;
    int last_left = number_field(model, "coins_left");
    bool counts_add_up = true;
    int final_at = -1;  // Coins left when the final stretch began.
    bool final_callout = false;
    for (int i = 0; i < 240 * 60 && over_at < 0; ++i) {
        session.tick();
        model = run_model(session, model);
        const int left = number_field(model, "coins_left");
        counts_add_up = counts_add_up && number_field(model, "you") + number_field(model, "bot") + left ==
                                             number_field(model, "coins");
        CHECK(left <= last_left, "coins came back: %s", model.c_str());
        last_left = left;
        if (final_at < 0 && field(model, "final") == "true") final_at = left;
        final_callout |= field(model, "callout").rfind("Final", 0) == 0;
        if (field(model, "phase") == "over") over_at = i;
    }
    CHECK(counts_add_up, "you + bot + coins left != coins: %s", model.c_str());
    CHECK(final_at >= 0 && final_at <= 20 && final_at >= 18 && final_callout,
          "the final stretch began with %d coins left (callout seen: %d)", final_at, final_callout);
    CHECK(field(model, "lead") == "bot" && field(model, "callout").empty(),
          "the bot leads at the end, no callout on the results: %s", model.c_str());
    CHECK(over_at >= 0, "the race didn't end in 4 minutes: %s", model.c_str());
    if (over_at < 0) {
        session.stop();
        return;
    }
    std::printf("coin_rush_test: a race without swipes ended after %.0f s: %s\n",
                static_cast<double>(over_at) / 60.0, model.c_str());
    CHECK(field(model, "won") == "false" && number_field(model, "bot") > number_field(model, "you") &&
              field(model, "coins_left") == "0" && field(model, "streak") == "0",
          "results: %s", model.c_str());
    session.tick();  // The hold lands on the next tick.
    const glm::vec3 bot_at = where("Bot"), you_at = where("Player");
    const std::string results = model;
    for (int i = 0; i < 120; ++i) {
        session.tick();
        model = run_model(session, model);
    }
    CHECK(model == results, "the results changed: %s", model.c_str());
    CHECK(glm::distance(where("Bot"), bot_at) < 0.01f && glm::distance(where("Player"), you_at) < 0.01f,
          "robots kept moving after the race");
    int drawn = 0;
    for (const scene::Entity& e : session.scene().entities) drawn += e.prefab == kCoinPrefab && e.mesh ? 1 : 0;
    CHECK(drawn == 0, "%d coins still drawn after the race", drawn);
    model = start_playing(session, model);
    CHECK(field(model, "phase") == "playing" && field(model, "you") == "0" &&
              field(model, "bot") == "0" && field(model, "coins_left") == field(model, "coins"),
          "Play Again: %s", model.c_str());
    session.stop();
}

// A race where you stay parked on your spawn and the bot bumps into you (real contacts): it
// goes round you and still takes every coin, so the race ends.
void test_race_parked_player(const scene::Scene& scene, const std::string& content) {
    runtime::Session session;
    session.start(scene, content);
    session.ui_request("play", "{}");
    session.tick();
    session.ui_request("pause", "{}");  // Play Again from the pause: parked on a spawn.
    session.tick();
    std::string model = start_playing(session);
    int over_at = -1;
    for (int i = 0; i < 240 * 60 && over_at < 0; ++i) {
        session.tick();
        model = run_model(session, model);
        if (field(model, "phase") == "over") over_at = i;
    }
    session.stop();
    CHECK(over_at >= 0, "with you parked the race didn't end in 4 minutes: %s", model.c_str());
    if (over_at >= 0) {
        std::printf("coin_rush_test: you parked, the bot cleared the track in %.0f s\n",
                    static_cast<double>(over_at) / 60.0);
    }
}

// Driving takes coins: you swipe away from the spawn and your count goes up.
void test_drive_takes_coins(const scene::Scene& scene, const std::string& content) {
    int best = 0;
    for (const float dy : {-300.0f, 300.0f}) {
        runtime::Session session;
        session.start(scene, content);
        session.ui_request("play", "{}");
        session.tick();
        session.ui_request("pause", "{}");  // Play Again from the pause: parked on a spawn.
        session.tick();
        std::string model = start_playing(session);
        const float w = 540.0f, h = 1170.0f;
        session.pointer({runtime::PointerEvent::Type::Down, 270.0f, 600.0f, w, h});
        session.pointer({runtime::PointerEvent::Type::Move, 270.0f, 600.0f + dy * 0.5f, w, h});
        session.pointer({runtime::PointerEvent::Type::Up, 270.0f, 600.0f + dy, w, h});
        for (int i = 0; i < 4 * 60; ++i) {
            session.tick();
            model = run_model(session, model);
        }
        session.stop();
        best = std::max(best, number_field(model, "you"));
    }
    std::printf("coin_rush_test: a 4 s drive took %d coins\n", best);
    CHECK(best >= 2, "driving from the spawn took %d coins", best);
}

// The run flow (docs/run-flow.md): the session opens on the menu with every robot invisible,
// the bot and your robot held, and a hidden menu bot driving round under the follow camera
// (swipes do nothing); Play takes the menu bot away and starts your robot behind it, driving
// off, and the bot appears far from you; pause freezes everyone and resume goes on; Menu hides
// the robots again; Play from the pause menu starts over on a spawn.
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
        // 2 m: on the free-flowing track's bends the camera cuts inside the curve a little
        // (nothing tall stands within 3 m of a rail).
        if (off > 2.0f || back < 3.0f || back > 9.0f || angle > 35.0f) {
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
    const glm::vec3 racer_at = entity("Bot") ? entity("Bot")->transform.position : glm::vec3(0.0f);
    swipe_up();
    // 10 s of menu: the camera follows the menu bot like it follows you, through its turns.
    std::vector<glm::vec3> bot_path{bot_at};
    for (int i = 0; i < 600; ++i) {
        run_for(1, model);
        bot_path.push_back(bot());
        if (i >= 60) check_camera(bot(), &bot_path, "menu", i);
    }
    CHECK(field(model, "phase") == "menu", "start: %s", model.c_str());
    CHECK(hidden("Player") && hidden("Bot") && hidden("Menu Bot"), "robots seen on the menu");
    for (const char* name : {"Player", "Bot", "Menu Bot"}) {  // No shadow under them either.
        CHECK(model_of(name) == "robots/menu_bot.gltf", "%s on the menu has model \"%s\"", name,
              model_of(name).c_str());
    }
    // The menu bot drives round and the camera follows it; your robot and the bot wait.
    // Judged by its farthest point: 10 s can bring it round a loop back near where it started.
    float roamed = 0.0f;
    for (const glm::vec3& at : bot_path) roamed = std::max(roamed, flat(at, bot_at));
    CHECK(entity("Menu Bot") && roamed > 4.0f, "the menu bot didn't roam");
    CHECK(glm::distance(player(), menu_at) < 0.01f, "your robot moved on the menu");
    CHECK(entity("Bot") && glm::distance(entity("Bot")->transform.position, racer_at) < 0.01f,
          "the bot moved on the menu");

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
    for (int i = 0; i < 110; ++i) {  // The blend from the bot (0.5-1.5 s) ends: behind you.
        run_for(1, model);
        if (i < 90) camera_step();
        if (i >= 90) check_camera(player(), nullptr, "after the tap", i);
    }
    CHECK(biggest_step < 1.2f, "the camera jumped %.1f m in a tick after the tap (no blend)",
          static_cast<double>(biggest_step));
    CHECK(shown("Player"), "the player still hidden after 1 s");
    CHECK(model_of("Player").empty() && model_of("Bot").empty(),
          "in play your robot / the bot have models \"%s\" / \"%s\" (Olly expected)",
          model_of("Player").c_str(), model_of("Bot").c_str());
    CHECK(shown("Bot"), "the bot hidden in play");
    CHECK(field(model, "bot_spawn") != "" && field(model, "bot_spawn") != field(model, "spawn"),
          "the bot started on %s, you on %s", field(model, "bot_spawn").c_str(),
          field(model, "spawn").c_str());
    CHECK(entity("Bot") && glm::distance(entity("Bot")->transform.position, racer_at) > 1.0f,
          "the bot didn't leave its menu place in play");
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
    CHECK(hidden("Player") && hidden("Bot"), "robots seen on the menu after a race");
    CHECK(field(model, "you") == "0" && field(model, "bot") == "0" &&
              field(model, "coins_left") == field(model, "coins"),
          "the menu after a race keeps its coins: %s", model.c_str());

    std::set<std::string> spawns;
    for (int run = 0; run < 8; ++run) {
        run_for(run * 7, model);
        model = start_playing(session, model);
        CHECK(field(model, "phase") == "playing" && field(model, "you") == "0" &&
                  field(model, "bot") == "0",
              "race %d: %s", run, model.c_str());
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
    std::printf("coin_rush_test: 8 races started on %zu different spawns\n", spawns.size());
    CHECK(spawns.size() >= 2, "every run started on the same spawn");
}

// Hunter markers' maths (docs/markers.md): rail distances, walls hiding hunters, directions.
// On a test loop (the real track's rails are free curves): a 54 x 54 m square, one wall block.
void test_marker_math() {
    std::string error;
    const std::optional<rails::RailGraph> loop = rails::parse_rails(R"({"type": "rails", "version": 1,
        "nodes": [{"id": "a", "position": [-27, 0.12, -27], "ports": [270, 180]},
                  {"id": "b", "position": [27, 0.12, -27], "ports": [90, 180]},
                  {"id": "c", "position": [27, 0.12, 27], "ports": [0, 90]},
                  {"id": "d", "position": [-27, 0.12, 27], "ports": [0, 270]}],
        "edges": [{"id": "ab", "from": ["a", 0], "to": ["b", 0]}, {"id": "bc", "from": ["b", 1], "to": ["c", 0]},
                  {"id": "cd", "from": ["c", 1], "to": ["d", 1]}, {"id": "da", "from": ["d", 0], "to": ["a", 1]}]})",
                                                                     "test loop", error);
    CHECK(loop.has_value(), "test loop: %s", error.c_str());
    if (!loop) return;
    const coin_rush::RailPaths paths(*loop);
    CHECK(!paths.empty(), "no rail paths");
    // Same rail: straight; the loop's west side (x = -27) runs from z = -27 to 27.
    CHECK(std::abs(paths.distance({-27, 20}, {-27, 10}) - 10.0f) < 0.01f, "same rail: %.2f",
          paths.distance({-27, 20}, {-27, 10}));
    // Round a corner: (-27, 25) to (-20, 27) = 2 m to the corner node + 7 m.
    CHECK(std::abs(paths.distance({-27, 25}, {-20, 27}) - 9.0f) < 0.01f, "corner: %.2f",
          paths.distance({-27, 25}, {-20, 27}));
    // Through the maze, never shorter than a straight line, symmetric.
    const float d = paths.distance({-9, 14}, {9, -20});
    CHECK(d >= glm::distance(glm::vec2(-9, 14), glm::vec2(9, -20)) && std::abs(d - paths.distance({9, -20}, {-9, 14})) < 0.01f,
          "across: %.2f", d);

    const std::vector<coin_rush::WallRect> walls = {{-7.0f, -1.0f, 7.0f, 12.0f}};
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

    // Danger: close and coming, or very close (along the loop's west side, x = -27).
    const auto mark = [&](glm::vec2 h, float last) {
        return coin_rush::mark_hunter(paths, walls, {-24, 14}, {0, -1}, h, last);
    };
    CHECK(mark({-24, 6}, 9.0f).danger, "8 m and coming: no danger");
    CHECK(!mark({-24, 6}, 7.0f).danger, "8 m and leaving: danger");
    CHECK(mark({-24, 10}, 3.0f).danger, "4 m: no danger");
    CHECK(!mark({9, -20}, 60.0f).danger, "far: danger");
}

// The "hunter_marks" model in play: the bot's badge while it is within 80 m along the rails,
// with a direction, a distance and the flags; nothing on the menu.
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
    run_for(10);
    CHECK(marks.empty(), "marks sent on the menu: %s", marks.c_str());
    start_playing(session);
    for (int s = 0; s < 8; ++s) {
        run_for(60);
        glm::vec2 you(0.0f), bot(0.0f);
        for (const scene::Entity& e : session.scene().entities) {
            if (e.name == "Player") you = {e.transform.position.x, e.transform.position.z};
            if (e.name == "Bot") bot = {e.transform.position.x, e.transform.position.z};
        }
        const float d = paths.distance(you, bot);
        const bool listed = marks.find("\"name\":\"Bot\"") != std::string::npos;
        if (d < 76.0f) CHECK(listed, "the bot at %.0f m missing: %s", static_cast<double>(d), marks.c_str());
        if (d > 84.0f) CHECK(!listed, "the bot at %.0f m listed: %s", static_cast<double>(d), marks.c_str());
        CHECK(marks.find("\"pulse\":") != std::string::npos &&
                  (!listed || (marks.find("\"vz\":") != std::string::npos &&
                               marks.find("\"seen\":") != std::string::npos)),
              "marks: %s", marks.c_str());
    }
    session.stop();
}

// The coins as placed in the scene (what the run uses), in name order.
std::vector<coin_rush::CoinSpot> placed_coins(const scene::Scene& scene) {
    std::vector<const scene::Entity*> found;
    for (const scene::Entity& e : scene.entities) {
        if (e.prefab == kCoinPrefab) found.push_back(&e);
    }
    std::sort(found.begin(), found.end(),
              [](const scene::Entity* a, const scene::Entity* b) { return a->name < b->name; });
    std::vector<coin_rush::CoinSpot> spots;
    for (const scene::Entity* e : found) {
        coin_rush::CoinSpot c;
        c.position = e->transform.position;
        spots.push_back(c);
    }
    return spots;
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

    std::optional<coin_rush::Maze> maze = coin_rush::load_maze(*scene, project->content, error);
    CHECK(maze.has_value(), "%s", error.c_str());
    if (maze) {
        const std::vector<coin_rush::CoinSpot> placed = placed_coins(*scene);
        test_maze_rules(*maze, *scene);
        test_maze_check_catches_dead_end(*maze);
        test_coin_spots(*maze);
        test_placed_coins(*maze, *scene);
        test_board(*maze);
        test_coin_routes(*maze, placed);
        test_bot_brain(*maze, placed);
        test_bot_clears_maze(*maze, placed);
        test_bot_avoids_parked_player(*maze, placed);
        test_race_length(*maze, placed);
        test_drive_takes_coins(*scene, project->content);
        test_race(*scene, project->content);
        test_race_parked_player(*scene, project->content);
        test_run_flow(*scene, project->content, *maze);
        test_marker_math();
        test_marks_model(*scene, project->content, *maze);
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
