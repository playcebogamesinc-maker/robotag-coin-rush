#include "core/chase.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace coin_rush {

namespace {

constexpr float kFar = std::numeric_limits<float>::max() / 4.0f;
constexpr float kAvoidCost = 200.0f;
constexpr int64_t kCunningTicks = 120;  // A cunning spell lasts 2 s.

// 0..1 from a few numbers (the cunning spells): the same inputs give the same answer.
float spell_roll(uint32_t seed, int64_t spell, int who) {
    uint32_t h = seed * 2654435761u ^ static_cast<uint32_t>(spell) * 40503u ^
                 static_cast<uint32_t>(who + 1) * 2246822519u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return static_cast<float>(h >> 8) / static_cast<float>(1u << 24);
}

}  // namespace

ChaseMap::ChaseMap(const rails::RailGraph& graph) {
    map_.build(graph);
    const int n = node_count();
    for (int i = 0; i < n; ++i) {
        const robots::RailMap::NodeInfo& info = map_.nodes()[static_cast<size_t>(i)];
        ids_.push_back(info.node->id);
        index_[info.node->id] = i;
        first_arrival_.push_back(static_cast<int>(arrival_node_.size()));
        for (size_t p = 0; p < info.node->ports.size(); ++p) {
            arrival_node_.push_back(i);
            arrival_entry_.push_back(static_cast<int>(p));
        }
    }
    first_arrival_.push_back(static_cast<int>(arrival_node_.size()));
    for (size_t a = 0; a < arrival_node_.size(); ++a) {
        arrival_moves_.push_back(compute_moves(arrival_node_[a], arrival_entry_[a]));
    }
    for (int i = 0; i < n; ++i) parked_moves_.push_back(compute_moves(i, -1));

    // Every shortest way between arrivals (Dijkstra from each: a few hundred arrivals at most).
    const size_t count = arrival_node_.size();
    between_.assign(count * count, kFar);
    to_node_.assign(count * static_cast<size_t>(n), kFar);
    using Item = std::pair<float, int>;
    for (size_t src = 0; src < count; ++src) {
        float* dist = &between_[src * count];
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        dist[src] = 0.0f;
        open.push({0.0f, static_cast<int>(src)});
        while (!open.empty()) {
            const auto [d, a] = open.top();
            open.pop();
            if (d > dist[a]) continue;
            for (const Move& m : moves(arrival_node_[static_cast<size_t>(a)],
                                       arrival_entry_[static_cast<size_t>(a)])) {
                const int b = arrival(m.node, m.entry);
                if (b < 0 || d + m.length >= dist[b]) continue;
                dist[b] = d + m.length;
                open.push({dist[b], b});
            }
        }
        for (size_t b = 0; b < count; ++b) {
            float& best =
                to_node_[src * static_cast<size_t>(n) + static_cast<size_t>(arrival_node_[b])];
            best = std::min(best, dist[b]);
        }
    }
}

int ChaseMap::node_index(const std::string& id) const {
    const auto it = index_.find(id);
    return it == index_.end() ? -1 : it->second;
}

const std::string& ChaseMap::node_id(int node) const {
    static const std::string kNone;
    return node >= 0 && node < node_count() ? ids_[static_cast<size_t>(node)] : kNone;
}

int ChaseMap::arrival(int node, int entry) const {
    if (node < 0 || node >= node_count() || entry < 0) return -1;
    const int a = first_arrival_[static_cast<size_t>(node)] + entry;
    return a < first_arrival_[static_cast<size_t>(node) + 1] ? a : -1;
}

float ChaseMap::track_length(int track) const {
    if (track < 0 || track >= static_cast<int>(map_.tracks().size())) return 0.0f;
    return robots::to_meters(map_.tracks()[static_cast<size_t>(track)].length);
}

const std::vector<ChaseMap::Move>& ChaseMap::moves(int node, int entry) const {
    static const std::vector<Move> kNone;
    if (node < 0 || node >= node_count()) return kNone;
    if (entry < 0) return parked_moves_[static_cast<size_t>(node)];
    const int a = arrival(node, entry);
    return a < 0 ? kNone : arrival_moves_[static_cast<size_t>(a)];
}

std::vector<ChaseMap::Move> ChaseMap::compute_moves(int node, int entry) const {
    std::vector<Move> out;
    if (node < 0 || node >= node_count()) return out;
    const robots::RailMap::NodeInfo& info = map_.nodes()[static_cast<size_t>(node)];
    std::vector<int> exits;
    float extra = 0.0f;
    if (entry < 0) {  // Parked, any way out.
        for (size_t p = 0; p < info.port_track.size(); ++p) exits.push_back(static_cast<int>(p));
    } else if (map_.no_exit(node, entry)) {  // A dead end: back the way it came.
        exits.push_back(entry);
        extra = kTurnaroundCost;
    } else if (entry < static_cast<int>(info.turns.size())) {
        exits = info.turns[static_cast<size_t>(entry)];
    }
    for (int exit : exits) {
        if (exit < 0 || exit >= static_cast<int>(info.port_track.size())) continue;
        const int t = info.port_track[static_cast<size_t>(exit)];
        if (t < 0) continue;
        const robots::RailMap::Track& track = map_.tracks()[static_cast<size_t>(t)];
        const bool from_start = track.ends[0].node == node && track.ends[0].port == exit;
        const robots::RailMap::End& far = track.ends[from_start ? 1 : 0];
        out.push_back({exit, far.node, far.port, robots::to_meters(track.length) + extra});
    }
    return out;
}

float ChaseMap::distance(int node, int entry, int to, int to_entry) const {
    if (node < 0 || to < 0 || to >= node_count()) return kFar;
    if (entry < 0) {  // Parked with any way out.
        if (node == to && to_entry < 0) return 0.0f;
        float best = kFar;
        for (const Move& m : moves(node, -1)) {
            best = std::min(best, m.length + distance(m.node, m.entry, to, to_entry));
        }
        return best;
    }
    const int a = arrival(node, entry);
    if (a < 0) return kFar;
    if (to_entry < 0) return to_node_[static_cast<size_t>(a) * node_count() + to];
    const int b = arrival(to, to_entry);
    if (b < 0) return kFar;
    return between_[static_cast<size_t>(a) * arrival_node_.size() + static_cast<size_t>(b)];
}

float ChaseMap::distance(const RailSpot& from, int to, int to_entry) const {
    if (!from.valid()) return kFar;
    return from.ahead + distance(from.node, from.entry, to, to_entry);
}

float ChaseMap::goal_distance(int node, int entry, const Goal& goal) const {
    float best = kFar;
    for (const Target& t : goal) {
        const float d = distance(node, entry, t.node, t.entry);
        if (d >= kFar) continue;
        const float total = d + t.extra;
        if (total >= -0.01f) best = std::min(best, std::max(total, 0.0f));
    }
    return best;
}

float ChaseMap::goal_distance(const RailSpot& from, const Goal& goal) const {
    if (!from.valid()) return kFar;
    float best = kFar;
    for (const Target& t : goal) {
        const float d = distance(from.node, from.entry, t.node, t.entry);
        if (d >= kFar) continue;
        // Negative: the target is behind on the same rail (already passed): not that way.
        const float total = from.ahead + d + t.extra;
        if (total >= -0.01f) best = std::min(best, std::max(total, 0.0f));
    }
    return best;
}

std::optional<robots::Swipe> ChaseMap::choose(int node, int entry, const Goal& goal) const {
    static constexpr robots::Swipe kWays[] = {robots::Swipe::Up, robots::Swipe::Left,
                                              robots::Swipe::Right};
    if (node < 0 || node >= node_count()) return std::nullopt;
    if (entry >= 0 && map_.no_exit(node, entry)) return robots::Swipe::Up;  // Turns around.
    const std::vector<Move>& all = moves(node, entry);
    std::optional<robots::Swipe> best, first;
    float best_cost = kFar;
    int seen[3] = {-1, -1, -1};
    int ways = 0;
    for (robots::Swipe way : kWays) {
        const int exit = map_.resolve(node, entry, way);
        if (exit < 0 || exit == entry) continue;
        if (std::find(seen, seen + ways, exit) != seen + ways) continue;
        seen[ways++] = exit;
        const auto move =
            std::find_if(all.begin(), all.end(), [&](const Move& m) { return m.exit == exit; });
        if (move == all.end()) continue;
        if (!first) first = way;
        float cost = kFar;
        for (const Target& t : goal) {
            const float d = distance(move->node, move->entry, t.node, t.entry);
            if (d >= kFar) continue;
            const float total = move->length + d + t.extra;
            if (total >= -0.01f) cost = std::min(cost, total);
        }
        if (cost < best_cost - 1e-3f) {
            best = way;
            best_cost = cost;
        }
    }
    return best ? best : first;
}

RailSpot ChaseMap::locate(int track, float along, int dir) const {
    RailSpot spot;
    if (track < 0 || track >= static_cast<int>(map_.tracks().size())) return spot;
    const robots::RailMap::Track& tr = map_.tracks()[static_cast<size_t>(track)];
    const float length = robots::to_meters(tr.length);
    along = std::clamp(along, 0.0f, length);
    const int head = dir >= 0 ? 1 : 0;
    if (tr.junction) {
        // Rounding a corner of node N: it leaves N by the far end's port.
        const int n = tr.ends[0].node;
        const int exit = tr.ends[head].port;
        const robots::RailMap::NodeInfo& info = map_.nodes()[static_cast<size_t>(n)];
        const int t = exit >= 0 && exit < static_cast<int>(info.port_track.size())
                          ? info.port_track[static_cast<size_t>(exit)]
                          : -1;
        if (t < 0) return spot;
        const robots::RailMap::Track& edge = map_.tracks()[static_cast<size_t>(t)];
        const bool from_start = edge.ends[0].node == n && edge.ends[0].port == exit;
        const robots::RailMap::End& far = edge.ends[from_start ? 1 : 0];
        spot.node = far.node;
        spot.entry = far.port;
        spot.ahead = (dir >= 0 ? length - along : along) + robots::to_meters(edge.length);
        spot.back_node = n;
        spot.back_port = exit;
        spot.behind = 0.0f;
        return spot;
    }
    spot.node = tr.ends[head].node;
    spot.entry = tr.ends[head].port;
    spot.ahead = dir >= 0 ? length - along : along;
    spot.back_node = tr.ends[1 - head].node;
    spot.back_port = tr.ends[1 - head].port;
    spot.behind = length - spot.ahead;
    return spot;
}

RailSpot ChaseMap::locate(const std::string& rail, const std::string& node, float along, int dir,
                          int entry) const {
    if (rail.empty()) {
        RailSpot spot;
        spot.node = node_index(node);
        spot.entry = spot.node >= 0 ? entry : -1;
        spot.parked = true;
        return spot;
    }
    return locate(map_.find_track(rail), along, dir);
}

RailSpot ChaseMap::locate(const robots::Rider& rider) const {
    if (rider.parked) {
        RailSpot spot;
        spot.node = rider.node;
        spot.entry = rider.entry;
        spot.parked = true;
        return spot;
    }
    return locate(rider.track, robots::to_meters(rider.s), rider.dir);
}

Goal ChaseMap::reach(const RailSpot& spot) const {
    if (!spot.valid()) return {};
    if (spot.parked) return {{spot.node, -1, 0.0f}};
    Goal goal{{spot.node, spot.entry, -spot.ahead}};
    if (spot.back_node >= 0) goal.push_back({spot.back_node, spot.back_port, -spot.behind});
    return goal;
}

std::vector<ChaseMap::Waypoint> ChaseMap::route(const RailSpot& from, int first_exit,
                                                const std::vector<int>& goals,
                                                const std::vector<int>& avoid) const {
    std::vector<Waypoint> out;
    if (!from.valid()) return out;
    const size_t count = arrival_node_.size();
    std::vector<float> dist(count, kFar);
    std::vector<int> prev(count, -2);  // -1 = first arrival from the start.
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    const auto avoided = [&](int node) {
        return std::find(avoid.begin(), avoid.end(), node) != avoid.end();
    };
    const auto relax = [&](int a, float d, int p) {
        if (a < 0 || d >= dist[static_cast<size_t>(a)]) return;
        dist[static_cast<size_t>(a)] = d;
        prev[static_cast<size_t>(a)] = p;
        open.push({d, a});
    };
    const int start = from.parked ? -1 : arrival(from.node, from.entry);
    if (from.parked) {
        for (const Move& m : moves(from.node, -1)) {
            relax(arrival(m.node, m.entry), m.length + (avoided(m.node) ? kAvoidCost : 0.0f), -1);
        }
    } else {
        relax(start, from.ahead, -1);
        if (first_exit < 0 && from.back_node >= 0) {  // It could brake and turn back.
            relax(arrival(from.back_node, from.back_port), from.behind + kTurnaroundCost, -1);
        }
    }
    bool first = true;
    while (!open.empty()) {
        const auto [d, a] = open.top();
        open.pop();
        if (d > dist[static_cast<size_t>(a)]) continue;
        const int node = arrival_node_[static_cast<size_t>(a)];
        for (const Move& m : moves(node, arrival_entry_[static_cast<size_t>(a)])) {
            if (first && a == start && first_exit >= 0 && m.exit != first_exit) continue;
            relax(arrival(m.node, m.entry), d + m.length + (avoided(m.node) ? kAvoidCost : 0.0f),
                  a);
        }
        if (a == start) first = false;
    }
    // The nearest goal (its arrival by any way in).
    int best = -1;
    for (int g : goals) {
        if (g < 0 || g >= node_count()) continue;
        if (from.parked && g == from.node) return {{g, -1, 0.0f}};
        for (int a = first_arrival_[static_cast<size_t>(g)];
             a < first_arrival_[static_cast<size_t>(g) + 1]; ++a) {
            if (dist[static_cast<size_t>(a)] < kFar &&
                (best < 0 || dist[static_cast<size_t>(a)] < dist[static_cast<size_t>(best)])) {
                best = a;
            }
        }
    }
    if (best < 0) {  // No goal: just where it is going.
        if (start >= 0) out.push_back({from.node, from.entry, from.ahead});
        return out;
    }
    for (int a = best; a >= 0; a = prev[static_cast<size_t>(a)]) {
        float d = dist[static_cast<size_t>(a)];
        // Avoided nodes on the way: report real metres, not the penalty.
        out.push_back(
            {arrival_node_[static_cast<size_t>(a)], arrival_entry_[static_cast<size_t>(a)], d});
    }
    std::reverse(out.begin(), out.end());
    // Take the avoid penalties back out of the distances.
    float penalty = 0.0f;
    for (Waypoint& w : out) {
        if (avoided(w.node)) penalty += kAvoidCost;
        w.distance -= penalty;
    }
    return out;
}

std::vector<ChaseOrder> plan_chase(const ChaseMap& map, const ChaseView& view,
                                   const std::vector<ChaseHunter>& hunters) {
    std::vector<ChaseOrder> orders(hunters.size());
    if (!view.player.valid()) return orders;
    const Goal touch = map.reach(view.player);
    const float player_speed = std::max(view.player_speed, 0.1f);
    const std::vector<ChaseMap::Waypoint> likely =
        map.route(view.player, view.player_exit, view.player_goals);

    int out_count = 0;
    for (const ChaseHunter& h : hunters) out_count += h.out ? 1 : 0;
    std::vector<int> taken;  // Nodes other hunters already head for.
    const auto is_taken = [&](int node) {
        return std::find(taken.begin(), taken.end(), node) != taken.end();
    };

    // How long hunter `h` needs to wait at `w` for the player (negative: it comes too late).
    // It must come in by another way than the player does, to face it.
    const auto lead = [&](const ChaseHunter& h, const ChaseMap::Waypoint& w) {
        float best = std::numeric_limits<float>::max() / 4.0f;
        const int ports =
            static_cast<int>(map.rails().nodes()[static_cast<size_t>(w.node)].node->ports.size());
        for (int e = 0; e < ports; ++e) {
            if (e == w.entry) continue;
            best = std::min(best, map.distance(h.spot, w.node, e));
        }
        const float hunter_time = best / std::max(h.speed, 0.1f);
        return w.distance / player_speed - hunter_time;
    };
    // The waypoint of `route` to wait at: the first one within `horizon` metres of the player
    // that the hunter reaches first (`last`: the latest one). node -1 = none.
    using Waypoint = ChaseMap::Waypoint;
    const auto ambush_point = [&](const ChaseHunter& h, const std::vector<Waypoint>& r, bool last,
                                  float horizon) {
        Waypoint won;
        for (const Waypoint& w : r) {
            if (w.distance > horizon) break;
            if (is_taken(w.node) || lead(h, w) < kAmbushMargin) continue;
            won = w;
            if (!last) break;
        }
        return won;
    };

    // Roles in a fixed order (Blinky, Pinky, Inky, Clyde), so later ones avoid earlier aims.
    std::vector<size_t> order(hunters.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return static_cast<int>(hunters[a].who) < static_cast<int>(hunters[b].who);
    });
    int blinky_next = -1;
    for (const ChaseHunter& h : hunters) {
        if (h.out && h.who == Hunter::Blinky) blinky_next = h.spot.node;
    }

    for (size_t i : order) {
        const ChaseHunter& h = hunters[i];
        ChaseOrder& o = orders[i];
        if (!h.out || !h.spot.valid()) continue;
        o.goal = touch;
        o.role = "chase";
        if (map.goal_distance(h.spot, touch) < kCloseChase) {
            o.role = "close";
            continue;
        }
        const bool sharp = h.cunning >= 1.0f || spell_roll(view.seed, view.ticks / kCunningTicks,
                                                           static_cast<int>(h.who)) < h.cunning;
        if (!sharp) {
            o.role = "plain";
            continue;
        }
        Waypoint aim;
        switch (h.who) {
            case Hunter::Blinky:
                if (out_count == 1) {  // Alone: ambush when it can, else chase.
                    for (const Waypoint& w : likely) {
                        if (lead(h, w) >= kAmbushMargin) {
                            aim = w;
                            o.role = "ambush";
                            break;
                        }
                    }
                }
                break;
            case Hunter::Pinky:
                aim = ambush_point(h, likely, false, kAmbushHorizon);
                o.role = "ambush";
                break;
            case Hunter::Inky: {
                std::vector<int> avoid = taken;
                if (blinky_next >= 0) avoid.push_back(blinky_next);
                const std::vector<Waypoint> around =
                    map.route(view.player, view.player_exit, view.player_goals, avoid);
                aim = ambush_point(h, around, false, kAmbushHorizon);
                if (aim.node < 0) aim = ambush_point(h, likely, false, kAmbushHorizon);
                o.role = "cut off";
                break;
            }
            case Hunter::Clyde:
                aim = ambush_point(h, likely, true, std::numeric_limits<float>::max());
                // Too late everywhere: wait at the player's goal itself.
                if (aim.node < 0 && !likely.empty()) aim = likely.back();
                o.role = "guard";
                break;
        }
        if (aim.node < 0) {
            o.role = "chase";
            continue;
        }
        taken.push_back(aim.node);
        o.aim = aim.node;
        // There already (or about to decide there): from here, head-on at the player.
        if (aim.node == h.spot.node) continue;
        // Come in by any way but the player's, to face it.
        o.goal.clear();
        const int ports =
            static_cast<int>(map.rails().nodes()[static_cast<size_t>(aim.node)].node->ports.size());
        for (int e = 0; e < ports; ++e) {
            if (e != aim.entry || ports == 1) o.goal.push_back({aim.node, e, 0.0f});
        }
    }
    return orders;
}

}  // namespace coin_rush
