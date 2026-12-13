# The track

The railway of the race (it was a grid maze until Dec 8 2026; the code still says "maze"). The
rules come from [gameplay.md](gameplay.md) ("The arena"); this page is how the layout meets them
and how to change it.

## Layout

The retro arcade valley, second layout (Vlad, Dec 13 2026: "more intersections, some rails are
too long and the player doesn't need to make a decision; don't make them too short"; and "the
robot leans left right left right on a straight rail"). About 80 x 80 m, north (-z) at the top.
19 junctions, 32 rails, 679 m of rail; rails 13-33 m long, so a decision every 1.5-2.5 s at
full speed (the first layout: 9 junctions, rails 25-83 m).

```
          N1 -------- N2 (3 m) -------- N3 (3 m)
        /    \          |              /       \
     N10 ---- M1 ------ M2 (2.5) ----- M3 (1) ---- N4
      |        |          |             |          |
      |       W0 ------- C0 (2.5) ---- E0          |
      |        |          |             |          |
     N9 ----- M4 ------- M5 ---------- M6 ------- N5
        \    /           |              \      /
          N8 (2.5 m) ---- N7 ------------- N6
```

| Rule | How |
|---|---|
| Loops, no dead ends | Every port has a rail; every way into a junction has a way out (`check_maze`). |
| Straight rails are straight | Vlad, Dec 13 2026 (second look): no slight turning on a straight. The inner rails (`STRAIGHT_RAILS`: the three columns and the two outer rows of the inner square, and the spokes) run dead straight from node to node: their junctions are lined up (positions fitted) and turned exactly to them, so the robot's heading never changes there. The outer ring and the middle row W0-C0-E0 are the curves. |
| Smooth rails | Every other rail leaves its ports straight for 4 m (the junction curves), then is a biarc: at most two steady arcs (radius 15 m or more), a dead straight line where the ports face each other. Knots every 2 m carry the exact direction (rotated knots), so the engine's curve follows it with no wobble between knots; before, knots every 6 m with guessed directions made the curve's bend jump at every knot and the robot leaned left-right on the straights (sideways pull up to 14 m/s², now 5 at most and steady). |
| Junctions | Ten T junctions on the outer ring, their branch at a right angle to the through line (the engine joins a branch to both sides only when each turn is within 100 degrees, `rails::kMaxTurnDegrees`; slanted branches lost one turn and the other turn's curve ran along the branch, Vlad Dec 13 2026), six X junctions round the inner square, three on its middle lines (C0 is an X). Turn radius 4 m. Node positions were fitted so the rails need as little S-bending as possible. |
| Heights | The north (N2, N3 3 m), the middle (M2 2.5 m, C0 2 m, M3 1 m) and a hill in the south-west (N8 2.5 m); ramps up to 21% at their steepest. Pillars every 7 m under raised decks. No rail crosses over another. |
| Places | Four homes (MazeSpot roles from the old hunters: the bot waits at `blinky` = N3 on the menu) and five spawns C0, W0, E0, M1, M6 (`spawn`); the bot starts on the spawn farthest from you. |
| Coins | 159 (every 2.5 m, odd). |

Rails crossing over each other: coins are only taken within 1.5 m of height (`kPickupHeight`),
so a rail passing under another (none in this layout) takes nothing up there, and the bot's coin routes match coins to
rails in 3D.

Places are `MazeSpot` components (`schemas/coin_rush.schema`) on entities named `Home Blinky`
... `Spawn 4`, data only. Game code reads the track with `load_maze()` / `check_maze()`
(`code/core/maze.hpp`); `coin_rush_test` fails when a rule breaks, and a run prints any broken
rule at start.

## Change it

Edit `NODES` (x, z, height), `RAILS` (from, to, waypoints (unused), hump), `HOMES`, `SPAWNS`,
`START` in `tools/track_layout.py` (`PLAN=plan.png` draws a top view, needs matplotlib), then:

```
python3 games/coin-rush/tools/track_layout.py games/coin-rush     # rails, spots, robots, camera
python3 games/coin-rush/tools/coin_layout.py games/coin-rush      # coins on the new rails
python3 games/coin-rush/tools/environment.py games/coin-rush      # deck, pillars, props
build/linux/bin/Debug/rt validate games/coin-rush
ctest --test-dir build/linux -C Debug -L game:coin_rush --output-on-failure
```

`track_layout.py` writes `main.rails.json` itself (rotated knots every ~2 m along each path,
so the engine's curve is the path) and prints each rail's length, tightest bend and
steepest slope. The Python tools read the rails through `tools/rail_curves.py`, a copy of the
engine's rail bake (`modules/rails/core/rail_bake.cpp`), so coins, the deck and the pillars sit
exactly on the rails the engine draws. Moving a node in the editor is fine too: rerun
`coin_layout.py` and `environment.py` afterwards.
