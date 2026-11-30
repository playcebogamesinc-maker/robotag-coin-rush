# Coins and score

Milestone 3. The rules come from [gameplay.md](gameplay.md) ("Coins, levels and scoring"); this
page is how the game does them and where to change them.

## How it plays

- **Coins line every rail.** Each of the maze's rails gets a whole number of coins about 3 m
  apart (18 m rail = 6 coins, 24 m = 8, 12 m = 4), the end ones half a gap from the nodes, so
  intersections, corners and spawns stay clear. 138 coins in the current maze.
- **Pickup.** Driving within 1 m of a coin (on the ground plane) picks it up. Corners and
  junctions don't miss any: the coins nearest a node are 1.5 m out.
- **Levels.** When the last coin goes, every coin comes back in the same spot in the next
  colour, worth double. Clearing level 5 wins the run (`won` in the model); after that nothing
  more is picked up.

| Level | Points per coin | Colour | Look | Material |
|---|---|---|---|---|
| 1 | 1 | Yellow | gold | `materials/coin_yellow.material.json` |
| 2 | 2 | Green | malachite | `materials/coin_green.material.json` |
| 3 | 4 | Blue | lapis | `materials/coin_blue.material.json` |
| 4 | 8 | Red | carnelian | `materials/coin_red.material.json` |
| 5 | 16 | Violet | amethyst | `materials/coin_violet.material.json` |

A perfect run is worth 31 x 138 = 4,278 points.

- **HUD.** Only the score is shown. The game publishes the UI model `run`:
  `{"score", "level", "coins_left", "won"}`; level and coins left are there for later screens
  (results, the map) and for tests, not for the HUD.

## Where it lives

- `code/core/coins.hpp/.cpp`: `coin_spots()` (where coins go) and `CoinBoard` (pickup, levels,
  score). No scene or graphics, so tests drive it directly.
- `code/core/coin_rush.cpp`: the run spawns one `Coin N` per spot into the running scene, an
  instance of `content/prefabs/coin.prefab.json` (`runtime::spawn_prefab`, preloaded with the
  scene; the prefab holds the look: the coin model `models/coin/coin.glb`, 0.42 m across,
  turning with `Spin`; [scene.md](scene.md)), 0.5 m above the track (`rails::ride_height` + `kCoinHeight`),
  hides a coin's mesh when it's taken and shows them all again in the next level's material.
  Coins exist only while playing; they aren't in the scene file.
- Tuning: `kCoinSpacing`, `kCoinHeight`, `kPickupRadius` and the `kLevels` table in
  `coins.hpp`. Coin colours: the five materials.
- Tests (`coin_rush_test`): coins on every rail at even spacing and off the nodes; levels double
  and level 5 wins; a coin counts once; a real drive from the spawn picks coins up and the score
  matches the coins gone.

## The coin model (Nov 29 2026)

`tools/coin.py` makes the model and its textures (rerun it to change them; numpy + Pillow):

- `content/models/coin/coin.glb`: a minted coin 0.42 m across and 0.04 m thick, a lathe of
  32 sides (512 triangles, one material slot): sunken field, raised rim, bevel, milled edge.
  One shared mesh for all 138 coins; still one draw per coin (the engine has no instancing),
  and only coins within 30 m of the player are drawn.
- `content/textures/coin/coin_<look>.png` (256 x 320, about 75 KB each): the face on top (a
  beaded rim, a ring, an ankh struck in relief) and the milled edge strip under it. Each level
  is an Egyptian precious material: gold, malachite, lapis, carnelian, amethyst.
- The materials are `unlit` with the texture (`base_color` 0.8 to sit right under the scene's
  Look). The tunnels have no sun and coins move, so the bake and the rail probes can't light
  them; the light is painted into the texture instead, from above and in front in the coin's
  own space. Coins turn on their upright axis, so "above" stays above while they spin. No glow
  (the old emissive coins bloomed): nothing goes over 1.

## Pickup (Nov 30 2026)

Taking a coin plays the effect `coin_pickup` where the coin was and pops the coin instead of
hiding it at once:

- **The pop** (`coin_pop` in `code/core/coins.hpp`, run by the `Run` system): for 0.25 s the
  coin rises 0.6 m (fast, easing out), swells to 1.3x in the first quarter, then shrinks to
  nothing, spinning 4x faster. Only the coin's own Transform moves, so it costs no new entity
  and no extra draw. Pause, Menu, Play Again and a level change end the pops at once (the coin
  goes back to its spot, at its size, without a mesh). A pop started on the last coin of a run
  plays out on the results screen.
- **The effect** `content/fx/coin_pickup.fx.json`: the sound `sounds/coin.sound.json` at once
  and, at 0.12 s, 10 star sparkles (`fx/coin_sparkle.emitter.json`, 0.45 s, warm gold,
  additive, priority 1 so budgets drop them first) 0.5 m up, where the coin fades out. One
  particle batch per frame for all sparkles on screen.
- **The sound** `content/sounds/coin.wav` (0.45 s, 38 KB): a two-note chime (E6 then B6), each
  a small bell with a fast-dying metallic partial and a tiny "pick" at the start, made by
  `tools/coin_sound.py` (numpy, deterministic; rerun to change it:
  `python3 games/coin-rush/tools/coin_sound.py games/coin-rush`). The sound document plays it
  on the `sfx` bus at 0.8, +-3% pitch so a run of coins doesn't sound mechanical, not 3D (it's
  always the player's own coin, and the listener is the scene camera).

Later: a rising pitch for coins taken in quick succession (needs effect parameters from game
code, or one effect per step).
