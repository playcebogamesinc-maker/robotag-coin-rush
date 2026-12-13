#include "core/bot.hpp"

#include <algorithm>
#include <cmath>

#include "rails/core/rail_bake.hpp"

namespace coin_rush {

namespace {

constexpr robots::Swipe kWays[] = {robots::Swipe::Up, robots::Swipe::Left, robots::Swipe::Right};

glm::vec2 flat(const glm::vec3& p) {
    return {p.x, p.z};
}

glm::vec3 node_position(const robots::RailMap& map, int node) {
    return map.nodes()[static_cast<size_t>(node)].node->data.position;
}

// The look-ahead: the coin value of driving a leg and then the best legs after it.
struct Search {
    const robots::RailMap& map;
    const CoinRoutes& routes;
    const std::vector<bool>& out;
    glm::vec2 you;
    const BotRules& rules;
    const Blocked& blocked;
    std::vector<char> counted;  // Coins already valued on this path (loops count them once).

    // Below any real value: a way into a robot parked on the rails is worse than an empty one.
    static constexpr float kBlocked = -1.0f;

    float leg(int node, int exit, float travelled, int depth) {
        const Leg l = walk_leg(map, node, exit);
        if (l.to.node < 0) return 0.0f;
        if (leg_blocked(l, blocked)) return travelled > 0.0f ? 0.0f : kBlocked;
        const glm::vec2 start = flat(node_position(map, node));
        float value = 0.0f;
        std::vector<int> marked;
        for (const std::string& rail : l.rails) {
            for (int c : routes.coins_on(rail)) {
                const auto k = static_cast<size_t>(c);
                if (k >= out.size() || !out[k] || counted[k]) continue;
                counted[k] = 1;
                marked.push_back(c);
                const glm::vec2 p = flat(routes.spots()[k].position);
                const float d = travelled + glm::distance(start, p);
                float w = std::exp(-d / rules.horizon);
                if (glm::distance(you, p) < rules.your_edge * d) w *= rules.contested;
                value += w;
            }
        }
        if (depth > 1) {
            float best = 0.0f;
            int tried[3] = {-1, -1, -1};
            int n = 0;
            for (robots::Swipe way : kWays) {
                const int next = map.resolve(l.to.node, l.to.entry, way);
                if (next < 0 || next == l.to.entry || std::find(tried, tried + n, next) != tried + n) {
                    continue;
                }
                tried[n++] = next;
                best = std::max(best, leg(l.to.node, next, travelled + l.length, depth - 1));
            }
            value += best;
        }
        for (int c : marked) counted[static_cast<size_t>(c)] = 0;
        return value;
    }
};

}  // namespace

Leg walk_leg(const robots::RailMap& map, int node, int port) {
    Leg leg;
    int at = node;
    int exit = port;
    for (int guard = 0; guard < 256; ++guard) {
        if (at < 0 || exit < 0) return {};
        const robots::RailMap::NodeInfo& n = map.nodes()[static_cast<size_t>(at)];
        if (exit >= static_cast<int>(n.port_track.size())) return {};
        const int t = n.port_track[static_cast<size_t>(exit)];
        if (t < 0) return {};
        const robots::RailMap::Track& track = map.tracks()[static_cast<size_t>(t)];
        const bool from_start = track.ends[0].node == at && track.ends[0].port == exit;
        const robots::RailMap::End& far = track.ends[from_start ? 1 : 0];
        if (far.node < 0) return {};
        leg.rails.push_back(track.id);
        leg.length += track.bake ? track.bake->length
                                 : glm::distance(node_position(map, at), node_position(map, far.node));
        // Through two-port nodes (corners) on to the next intersection or dead end.
        if (!map.pass_through(far.node, far.port)) {
            leg.to = {far.node, far.port};
            return leg;
        }
        leg.corners.push_back(far.node);
        const robots::RailMap::NodeInfo& f = map.nodes()[static_cast<size_t>(far.node)];
        at = far.node;
        exit = f.turns[static_cast<size_t>(far.port)].front();
    }
    return {};  // A ring without intersections.
}

bool leg_blocked(const Leg& leg, const Blocked& blocked) {
    if (!blocked.any()) return false;
    if (blocked.node >= 0 && (leg.to.node == blocked.node ||
                              std::find(leg.corners.begin(), leg.corners.end(), blocked.node) !=
                                  leg.corners.end())) {
        return true;
    }
    return !blocked.rail.empty() &&
           std::find(leg.rails.begin(), leg.rails.end(), blocked.rail) != leg.rails.end();
}

Stop next_stop(const robots::RailMap& map, int node, int port) {
    return walk_leg(map, node, port).to;
}

Stop decision_point(const robots::RailMap& map, const robots::Rider& rider) {
    if (rider.parked) return {rider.node, rider.entry};
    if (rider.track < 0) return {};
    const robots::RailMap::Track& track = map.tracks()[static_cast<size_t>(rider.track)];
    const robots::RailMap::End& end = track.ends[rider.dir > 0 ? 1 : 0];
    if (end.node < 0) return {};
    // A corner rail ends on the node it cuts across, at the port it leaves by.
    if (track.junction) return next_stop(map, end.node, end.port);
    if (!map.pass_through(end.node, end.port)) return {end.node, end.port};
    const robots::RailMap::NodeInfo& n = map.nodes()[static_cast<size_t>(end.node)];
    return next_stop(map, end.node, n.turns[static_cast<size_t>(end.port)].front());
}

CoinRoutes::CoinRoutes(const robots::RailMap& map, const std::vector<CoinSpot>& spots)
    : spots_(spots) {
    // Points every 0.5 m along each plain rail; each coin goes to the rail of the nearest one.
    struct Point {
        glm::vec3 at;
        const std::string* rail;
    };
    std::vector<Point> points;
    for (const robots::RailMap::Track& track : map.tracks()) {
        if (track.junction || !track.bake || track.bake->length <= 0.0f) continue;
        for (float s = 0.0f; s <= track.bake->length; s += 0.5f) {
            points.push_back({track.bake->at(s).position, &track.id});
        }
    }
    for (size_t i = 0; i < spots_.size(); ++i) {
        const glm::vec3 c = spots_[i].position;  // 3D: rails cross over each other.
        const std::string* best = nullptr;
        float best_d = 1e9f;
        for (const Point& p : points) {
            const float d = glm::distance(c, p.at);
            if (d < best_d) {
                best_d = d;
                best = p.rail;
            }
        }
        if (best && best_d < 2.0f) by_rail_[*best].push_back(static_cast<int>(i));
    }
}

const std::vector<int>& CoinRoutes::coins_on(const std::string& rail) const {
    static const std::vector<int> kNone;
    const auto it = by_rail_.find(rail);
    return it == by_rail_.end() ? kNone : it->second;
}

std::optional<robots::Swipe> choose_bot_swipe(const robots::RailMap& map, const CoinRoutes& routes,
                                              int node, int entry, const std::vector<bool>& out,
                                              const glm::vec3& you, const BotRules& rules,
                                              const Blocked& blocked) {
    if (node < 0) return std::nullopt;
    Search search{map, routes, out, flat(you), rules, blocked, std::vector<char>(out.size(), 0)};
    std::optional<robots::Swipe> best;
    float best_value = 0.0f;
    int tried[3] = {-1, -1, -1};
    int n = 0;
    struct Option {
        robots::Swipe way;
        int exit;
        bool blocked;
    };
    std::vector<Option> options;
    for (robots::Swipe way : kWays) {
        const int exit = map.resolve(node, entry, way);
        if (exit < 0 || exit == entry || std::find(tried, tried + n, exit) != tried + n) continue;
        tried[n++] = exit;
        options.push_back({way, exit, leg_blocked(walk_leg(map, node, exit), blocked)});
        const float value = search.leg(node, exit, 0.0f, std::max(1, rules.depth));
        if (!best || value > best_value + 1e-4f) {
            best = way;
            best_value = value;
        }
    }
    if (options.empty() || best_value > 1e-3f) return best;
    // Nothing worth having within reach: head for the nearest coin still out (straight line),
    // by the exit whose next intersection is closest to it.
    const glm::vec2 at = flat(node_position(map, node));
    int target = -1;
    float target_d = 1e9f;
    for (size_t i = 0; i < out.size() && i < routes.spots().size(); ++i) {
        if (!out[i]) continue;
        const float d = glm::distance(at, flat(routes.spots()[i].position));
        if (d < target_d) {
            target_d = d;
            target = static_cast<int>(i);
        }
    }
    if (target < 0) return best;
    const glm::vec2 goal = flat(routes.spots()[static_cast<size_t>(target)].position);
    float closest = 1e9f;
    for (const Option& o : options) {
        if (o.blocked) continue;
        const Stop stop = next_stop(map, node, o.exit);
        if (stop.node < 0) continue;
        const float d = glm::distance(flat(node_position(map, stop.node)), goal);
        if (d < closest - 1e-3f) {
            closest = d;
            best = o.way;
        }
    }
    return best;
}

}  // namespace coin_rush
