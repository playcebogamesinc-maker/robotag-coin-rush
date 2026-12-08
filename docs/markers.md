> **Dec 8 2026: the hunters are gone.** The same badge now marks the one bot opponent, in its
> orange (`Bot` in `kHunterColors`), sent within 80 m along the rails, never "danger". Names in
> the code (`hunter_marks`, `HunterTag`, `mark_hunter`) are kept. WorldUI is on
> `content/prefabs/bot.prefab.json`.

# Hunter markers

Replaces the hold-to-view map (milestone 6), which didn't work in playtests (Vlad, Nov 30
2026): players either didn't open it or, with a minimap, watched the minimap instead of the
game. Now every hunter always has one badge on screen, in its colour, so you know where all
four are without leaving the game view. Mockups and the options considered: project files
`coin-rush/edge-markers/` (`0_recommended.png` is what's built).

Code: `code/core/markers.hpp` (the maths), `publish_marks` in `code/core/coin_rush.cpp` (the
model), `content/ui/markers.tsx` (the badges), WorldUI on `content/prefabs/hunter.prefab.json`.
No engine change.

## How it looks

| Where the hunter is | What shows |
|---|---|
| Off screen | A badge on the screen edge on its side, pointer toward it |
| On screen, nothing in the way | The badge over the robot pointing down at it; the robot has a thin outline in its colour |
| On screen, behind a wall | The same badge, hollow with a dashed rim |
| Close and coming (any of the above off screen) | Its screen edge glows in its colour, pulsing |

- **The badge:** a smoked-glass plate (like the HUD's pause button), a rim in the hunter's colour, a robot
  head inside. Pointer images are pre-rotated in 16 directions (`tools/hud_icons.py`).
- **Where on the edge** (Vlad, Nov 30 2026; with the radius every badge is a nearby hunter,
  so it should sit where the robot really is): the hunter's tag point (1.6 m over it) is
  projected with the follow camera, exactly like the engine places the WorldUI tag, and pulled
  in from the screen centre to the edge. So a badge slides into the spot where the robot comes
  on screen, with no jump. Behind the camera it goes by the point's side in view space
  (straight behind = the bottom edge). The pointer shows that screen direction. Before this
  the edge went by the direction seen from above, which put a hunter beside you near the top
  of the side edge while the robot came on screen near the bottom. Side badges start under the score and next-turn plates; badges on
  one edge keep 3/4 of their sizes apart.
- **Size = distance** (Vlad, Nov 30 2026: numbers were hard to track for four hunters, so no
  text at all): the closer the hunter along the rails, the bigger its badge, from 0.65x at
  the radius (42 m) to 1.3x at 5 m or less (`kMinSize`, `kMaxSize`, `kNear`, `kFar` in
  `markers.tsx`).
- **Radius** (Vlad, Nov 30 2026: so the player watches the hunters that are dangerous now):
  only hunters within 42 m along the rails (`kRadius`) have a badge, at the edge or over the
  robot. One that goes farther fades out in 0.25 s and fades back in when it comes back inside;
  hidden badges take no room on their edge and never glow. Distance is metres along the rails from the player (`RailPaths`, rails as
  straight lines between nodes), because a hunter 10 m away through a wall may be 40 m away by
  track.
- **Hidden:** a straight line on the ground from the camera (6 m behind the player, like the
  follow camera) to the hunter crosses a "Wall NN" box taller than 1.5 m. The retro track
  (Dec 8 2026) has none, so the badge is never hollow; its rails are curves, so the rail
  distance (straight lines between junctions) is a little short there.
- **Danger:** closer than 10 m along the rails and the gap is shrinking, or closer than 5 m.
  The glow (`ui/icons/glow.png`, tinted) pulses with the model's `pulse` flag (every 1/3 s).
- **Outline:** `outline` 3 px in the hunter's colour on `materials/hunter_<name>` and
  `home_<name>` (the hunters' body and accent). Outlines are depth tested, so walls hide them
  with the robot.

## Model

`hunter_marks`, sent every 2 ticks in play only:

```
{"pulse": false, "list": [{"name": "Blinky", "vx": 3.21, "vy": -1.02, "vz": 14.5, "d": 45, "seen": true, "danger": false}, ...]}
```

`vx`, `vy`, `vz` = the tag point in the follow camera's view space (metres: right, up, depth;
`view_space` in `markers.hpp`, the camera pose from the FollowRig defaults), `d` = rail metres
(sets the badge size, never shown),
`seen` = no wall in between, `danger` = close and coming. The UI projects the view-space point
with the screen's shape (the follow camera's 60 degree vertical field of view) to decide what's
on screen and where an edge badge goes.

## Cost (docs/perf-plan.md P1)

The model goes out 30 times a second, so the badges must stay cheap: hunters past 50 m along
the rails (`kMarkSendRadius` in `coin_rush.cpp`) are left out, and the badges are laid out once
at their biggest size and only moved (`translateX` / `translateY`), sized (`scale`) and faded
per update, never resized with `width` / `left` / `borderWidth` (those lay the whole HUD out
again). Keep it that way when changing them.

## Tuning

`kDangerDistance`, `kNearDistance`, `kCameraBehind` in `markers.hpp`; `kTopClear`,
`kBottomClear`, `kGap`, `kRadius`, `kMinSize` / `kMaxSize` / `kNear` / `kFar` in
`markers.tsx`; the over-robot height is the
hunter prefab's `WorldUI.offset` (1.6 m).

Camera (Dec 3 2026, `docs/feel.md`): the tag points are projected with `runtime::game_camera()` and the model carries its `fov`, so the engine's framing box, speed FOV and tall-phone FOV don't shift the badges; without a game camera the old rig (6 m behind, 3.2 m up, 60°) is used.
