# Scene organisation: layers, prefabs and performance checks

Uses the engine's M24 (prefabs and scene layers) and M23 (performance tools), Nov 29 2026.
Nothing here changes how the game plays or looks: the engine expands layers and prefab
instances into one flat entity list when the scene loads, so the renderer, the bake and the
game code see the same entities as before (same ids, same draws).

## Layers

`content/scenes/main.scene.json` keeps only the camera, the ambient light and `Atmosphere`
(Look + BakedLighting). Everything else lives in a layer file next to it:

| Layer | File | What |
|---|---|---|
| `maze` | `main.maze.layer.json` | Floor, Railway, the `Wall NN` boxes, hunter homes and spawns (`tools/maze_layout.py`) |
| `scenery` | `main.scenery.layer.json` | the five Egyptian tunnel meshes (`tools/environment.py`) |
| `lights` | `main.lights.layer.json` | `Env Lights` and its 128 torch / fire-bowl lamps (`tools/environment.py`) |
| `robots` | `main.robots.layer.json` | Player, Blinky, Pinky, Inky, Clyde |
| `artifacts` | `main.artifacts.layer.json` | the pedestals, the artifacts and their glows (`tools/artifacts.py`, [artifacts.md](artifacts.md)) |

In the editor, **Window > Layers**: the eye hides a layer in the Scene view (e.g. hide
`scenery` to see the maze and rails, or `lights` to declutter), the lock stops clicks picking
it, a click makes it the layer new entities go to. Hiding is only for the Scene view: the game,
the bake and `rt render` always use every layer. None is a game-mode layer (all load at start).
Smaller files also mean smaller diffs: a torch change no longer rewrites the whole scene.

Open and save the scene file as before (the editor and `rt apply` load and save the layer
files with it); never `rt apply` a layer file on its own.

## Prefabs (`content/prefabs/`)

| Prefab | Used by | Holds |
|---|---|---|
| `coin.prefab.json` | game code: 138 spawned with `runtime::spawn_prefab` when the run starts | the coin's `Mesh` (`models/coin/coin.glb`) and `Spin` (120 deg/s) |
| `robot.prefab.json` | Player | Olly: rig, animation graph, the five materials |
| `hunter.prefab.json` | Blinky, Pinky, Inky, Clyde | a robot prefab instance (nested) with the hunter rules: speed 5.9, autopilot, contact group `hunters`, no bounce; Blinky's colours |
| `torch_light.prefab.json` | 106 `Torch NNN` lamps | the baked torch PointLight (warm, 1.6, range 7.5 m) |
| `bowl_light.prefab.json` | 22 `Fire Bowl NNN` lamps | the fire-bowl PointLight (1.0, range 7 m) |

- **Change one, all follow.** Open a prefab (double-click it in the Project panel), change it,
  Back saves it and every instance updates. E.g. torch brightness: `torch_light.prefab.json`
  `intensity`, then re-bake. Olly's rig or graph: `robot.prefab.json` (the hunters use it too).
- **Instances keep only their differences** (shown marked in the Inspector, right-click
  Revert): the player its start node and port; each hunter its start node and colours
  (`hunter_<name>` body, `home_<name>` accent); each lamp its position.
- **Coins:** the game reads the coin's look from the prefab (mesh and spin); each level only
  swaps the material (`code/core/coins.hpp` `kLevels`). Hiding far coins and picked-up coins
  takes the root's mesh off, so give the coin its look on the root, not on added children.
  Without the prefab (a test scene with no content folder) plain entities stand in.
- The scenery stays merged meshes, not prefabs: one prefab per torch or pillar would mean one
  draw each (thousands); torch brackets and flames stay in the merged meshes, only their lights
  are prefabs. The maze spots (`MazeSpot`) are plain data.

`tools/scene_layers.py` did the move (layers + robots into instances); a rerun changes nothing.
`tools/maze_layout.py` and `tools/environment.py` create their entities straight into their
layers, the lamps as prefab instances (the tool writes a lamp prefab only when it is missing,
so editor changes stay). Python tools read the scene with its layers through
`tools/scene_file.py`.

## Performance checks (engine M23)

- **Budgets** per quality profile in `content/settings/quality.json` `"budgets"`: draws,
  triangles, GPU memory and texture memory. `rt perf main.scene.json --play 1` checks them on
  every profile at phone size; over budget fails. CI runs it ("Performance budgets" step).
  Measured Nov 29 2026 (start screen, top-down over the whole maze, no bake): Low 224 draws /
  100k triangles / 47 MB, Medium and High 480 draws / 203k triangles / 111-159 MB; the budgets
  leave about 25% headroom. No millisecond budgets yet: set them from a phone perf report.
  Only the start screen's camera can be checked so far (engine request #12 E).
- **Zone and counters:** the `Run` system's tick shows as the zone `coin_rush` inside the
  frame's `game` zone, with counters `coins_drawn` and `coins_left`, in the editor's
  Window > Performance and the phone overlay (tap the FPS chip). "Send perf report" on the phone
  files a GitHub issue labelled `perf`.
- **Culling:** the engine skips what is off screen by itself. Coins farther than 30 m from the
  player still lose their mesh (in front of the camera but inside the fog: culling can't skip
  those), now on the start screen too.
- **Frame rate:** the engine caps Medium / High at 60 fps and Low at 30, paced on phones, and
  a heat governor steps quality down on a hot phone; nothing to do in the game.
