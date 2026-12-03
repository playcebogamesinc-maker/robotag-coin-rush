#include "core/markers.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace coin_rush {

namespace {

constexpr float kFar = std::numeric_limits<float>::max() / 4;

// Whether the segment p -> q crosses the box (slab test on the ground plane).
bool crosses(glm::vec2 p, glm::vec2 q, const WallRect& r) {
    float t0 = 0.0f, t1 = 1.0f;
    const glm::vec2 d = q - p;
    const float lo[2] = {r.x0, r.z0}, hi[2] = {r.x1, r.z1};
    for (int axis = 0; axis < 2; ++axis) {
        if (std::abs(d[axis]) < 1e-6f) {
            if (p[axis] < lo[axis] || p[axis] > hi[axis]) return false;
            continue;
        }
        float a = (lo[axis] - p[axis]) / d[axis], b = (hi[axis] - p[axis]) / d[axis];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) return false;
    }
    return true;
}

bool holds(const WallRect& r, glm::vec2 p) {
    return p.x > r.x0 && p.x < r.x1 && p.y > r.z0 && p.y < r.z1;
}

}  // namespace

RailPaths::RailPaths(const rails::RailGraph& graph) {
    for (const rails::Node& n : graph.nodes) {
        nodes_.emplace_back(n.data.position.x, n.data.position.z);
    }
    const auto index = [&](const std::string& id) {
        for (size_t i = 0; i < graph.nodes.size(); ++i) {
            if (graph.nodes[i].id == id) return static_cast<int>(i);
        }
        return -1;
    };
    for (const rails::Edge& e : graph.edges) {
        const int a = index(e.from.node), b = index(e.to.node);
        if (a < 0 || b < 0 || a == b) continue;
        edges_.emplace_back(a, b);
        lengths_.push_back(glm::distance(nodes_[static_cast<size_t>(a)], nodes_[static_cast<size_t>(b)]));
    }
    // Floyd-Warshall: the maze has a handful of nodes.
    const size_t n = nodes_.size();
    between_.assign(n * n, kFar);
    for (size_t i = 0; i < n; ++i) between_[i * n + i] = 0.0f;
    for (size_t e = 0; e < edges_.size(); ++e) {
        const auto [a, b] = edges_[e];
        const size_t ia = static_cast<size_t>(a), ib = static_cast<size_t>(b);
        between_[ia * n + ib] = std::min(between_[ia * n + ib], lengths_[e]);
        between_[ib * n + ia] = std::min(between_[ib * n + ia], lengths_[e]);
    }
    for (size_t k = 0; k < n; ++k) {
        for (size_t i = 0; i < n; ++i) {
            for (size_t j = 0; j < n; ++j) {
                between_[i * n + j] = std::min(between_[i * n + j], between_[i * n + k] + between_[k * n + j]);
            }
        }
    }
}

RailPaths::Spot RailPaths::snap(glm::vec2 p) const {
    Spot best;
    float best_d = kFar;
    for (size_t e = 0; e < edges_.size(); ++e) {
        const glm::vec2 a = nodes_[static_cast<size_t>(edges_[e].first)];
        const glm::vec2 b = nodes_[static_cast<size_t>(edges_[e].second)];
        const glm::vec2 ab = b - a;
        const float len2 = glm::dot(ab, ab);
        const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
        const float d = glm::distance(p, a + ab * t);
        if (d < best_d) {
            best_d = d;
            best.edge = static_cast<int>(e);
            best.along = t * lengths_[e];
        }
    }
    return best;
}

float RailPaths::distance(glm::vec2 a, glm::vec2 b) const {
    const Spot sa = snap(a), sb = snap(b);
    if (sa.edge < 0 || sb.edge < 0) return glm::distance(a, b);
    const size_t n = nodes_.size();
    const size_t ea = static_cast<size_t>(sa.edge), eb = static_cast<size_t>(sb.edge);
    float best = sa.edge == sb.edge ? std::abs(sa.along - sb.along) : kFar;
    const int ends_a[2] = {edges_[ea].first, edges_[ea].second};
    const float to_a[2] = {sa.along, lengths_[ea] - sa.along};
    const int ends_b[2] = {edges_[eb].first, edges_[eb].second};
    const float to_b[2] = {sb.along, lengths_[eb] - sb.along};
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) {
            const float mid = between_[static_cast<size_t>(ends_a[i]) * n + static_cast<size_t>(ends_b[j])];
            best = std::min(best, to_a[i] + mid + to_b[j]);
        }
    }
    return best;
}

bool line_of_sight(glm::vec2 from, glm::vec2 to, const std::vector<WallRect>& walls) {
    for (const WallRect& r : walls) {
        if (!holds(r, from) && crosses(from, to, r)) return false;
    }
    return true;
}

float bearing_degrees(glm::vec2 eye, glm::vec2 forward, glm::vec2 at) {
    const glm::vec2 d = at - eye;
    // Ground axes: x east, y = z south. Right of `forward` is (-forward.y, forward.x).
    const glm::vec2 right(-forward.y, forward.x);
    return glm::degrees(std::atan2(glm::dot(d, right), glm::dot(d, forward)));
}

glm::vec3 view_space(glm::vec3 player, glm::vec2 forward, glm::vec3 point) {
    const glm::vec3 f3(forward.x, 0.0f, forward.y);
    const glm::vec3 eye = player - f3 * kCameraBehind + glm::vec3(0, kCameraHeight, 0);
    const glm::vec3 target = player + f3 * kLookAhead + glm::vec3(0, kLookHeight, 0);
    return view_space(eye, target, glm::vec3(0, 1, 0), point);
}

glm::vec3 view_space(glm::vec3 eye, glm::vec3 target, glm::vec3 up, glm::vec3 point) {
    const glm::vec3 z = glm::normalize(target - eye);
    const glm::vec3 x = glm::normalize(glm::cross(z, up));
    const glm::vec3 y = glm::cross(x, z);
    const glm::vec3 d = point - eye;
    return {glm::dot(d, x), glm::dot(d, y), glm::dot(d, z)};
}

HunterMark mark_hunter(const RailPaths& paths, const std::vector<WallRect>& walls,
                       glm::vec2 player, glm::vec2 forward, glm::vec2 hunter,
                       float last_distance) {
    HunterMark m;
    const glm::vec2 eye = player - forward * kCameraBehind;
    m.bearing = bearing_degrees(eye, forward, hunter);
    m.distance = paths.empty() ? glm::distance(player, hunter) : paths.distance(player, hunter);
    m.seen = line_of_sight(eye, hunter, walls);
    const bool coming = last_distance >= 0.0f && m.distance < last_distance - 0.05f;
    m.danger = m.distance < kNearDistance || (m.distance < kDangerDistance && coming);
    return m;
}

}  // namespace coin_rush
