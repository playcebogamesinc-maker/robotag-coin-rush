#pragma once

// Hunter markers (docs/markers.md): where each hunter is from the player's point of view, for
// the HUD's badges. Off screen a hunter's badge sticks to the screen edge on its side (by its
// direction seen from above: behind you = the bottom edge); on screen it rides over the robot,
// hollow when a wall hides it. The badge shows how far the hunter is along the rails and glows
// when one is close and coming. No scene or graphics here: the run (coin_rush.cpp) feeds it
// positions and sends the result to content/ui/markers.tsx as the "hunter_marks" model.

#include <glm/glm.hpp>
#include <vector>

#include "rails/core/rail_graph.hpp"

namespace coin_rush {

// The follow camera's pose behind the player (engine robots::FollowRig defaults: 6 m behind,
// looks ahead). Only its ground position is used: walls are full height.
inline constexpr float kCameraBehind = 6.0f;
inline constexpr float kCameraHeight = 3.2f;  // Above the robot.
inline constexpr float kLookAhead = 5.0f;     // Looks at a point this far in front...
inline constexpr float kLookHeight = 0.8f;    // ... and this high.
// The badge over a hunter hangs from this point above it (hunter prefab WorldUI.offset).
inline constexpr float kTagHeight = 1.6f;
// Closer than this along the rails and coming at you: danger (the edge glows).
inline constexpr float kDangerDistance = 10.0f;
// Closer than this: danger whichever way it goes.
inline constexpr float kNearDistance = 5.0f;

// A wall box on the ground: x0 < x1 (west to east), z0 < z1 (north to south).
struct WallRect {
    float x0 = 0.0f, z0 = 0.0f, x1 = 0.0f, z1 = 0.0f;
};

// Distances along the railway, on the ground plane (x, z). Rails are taken as straight lines
// between their nodes (the maze's rails are; corner curves are ignored).
class RailPaths {
public:
    explicit RailPaths(const rails::RailGraph& graph);
    // Metres along the rails between two points, each first moved onto its nearest rail.
    float distance(glm::vec2 a, glm::vec2 b) const;
    bool empty() const { return nodes_.empty(); }

private:
    struct Spot {
        int edge = -1;
        float along = 0.0f;  // Metres from the edge's first node.
    };
    Spot snap(glm::vec2 p) const;
    std::vector<glm::vec2> nodes_;
    std::vector<std::pair<int, int>> edges_;
    std::vector<float> lengths_;
    std::vector<float> between_;  // Shortest node-to-node distances (n x n).
};

// Whether a straight line on the ground from `from` to `to` misses every wall. A wall that
// holds `from` (a camera pushed into a corner) doesn't count.
bool line_of_sight(glm::vec2 from, glm::vec2 to, const std::vector<WallRect>& walls);

// The angle of `at` seen from `eye` looking along `forward`, top-down, in degrees: 0 straight
// ahead, + to the right, -180..180.
float bearing_degrees(glm::vec2 eye, glm::vec2 forward, glm::vec2 at);

// `point` in the follow camera's view space for a player at `player` facing `forward` (unit,
// ground): x right, y up, z = depth in front of the camera, metres. The UI projects it like
// the engine places WorldUI views, so an edge badge slides to where the robot comes on screen.
glm::vec3 view_space(glm::vec3 player, glm::vec2 forward, glm::vec3 point);
// `point` in the view space of a camera at `eye` looking at `target` (the game camera as drawn:
// runtime::game_camera(), so framing, speed FOV and camera zones are taken into account).
glm::vec3 view_space(glm::vec3 eye, glm::vec3 target, glm::vec3 up, glm::vec3 point);

// One hunter's marker.
struct HunterMark {
    float bearing = 0.0f;   // From the camera, degrees (+ right).
    float distance = 0.0f;  // From the player along the rails, metres.
    bool seen = true;       // No wall between the camera and the hunter.
    bool danger = false;    // Close and coming (or very close).
};

// The marker of a hunter at `hunter` for a player at `player` facing `forward` (unit, ground).
// `last_distance` = its rail distance a moment ago (< 0 = unknown), to tell if it's coming.
HunterMark mark_hunter(const RailPaths& paths, const std::vector<WallRect>& walls,
                       glm::vec2 player, glm::vec2 forward, glm::vec2 hunter,
                       float last_distance);

}  // namespace coin_rush
