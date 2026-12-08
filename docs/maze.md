# The track

The railway of the race (it was a grid maze until Dec 8 2026; the code still says "maze"). The
rules come from [gameplay.md](gameplay.md) ("The arena"); this page is how the layout meets them
and how to change it.

## Layout

The retro arcade valley (Vlad, Dec 8 2026: "rails not in a square or other geometrical shape,
more free, play with the height, a little bit bigger"). About 84 x 84 m (the grid was 54 x 54),
north (-z) at the top. 9 junctions, 14 rails, 549 m of rail, every rail a smooth curve.

```
            B (4 m up) ------------ C (4 m up)
          /    \  skyway            /    \
        A        \  (7 m over H-I)  /      D
        | \       \               /      / |
        |  H -------\---------- I -------  |
        | /           \       / | \        |
        G               \   /   |   \      |
          \               F --- E ------- /
```

| Rule | How |
|---|---|
| Loops, no dead ends | Every port has a rail; every way into a junction has a way out (`check_maze`). |
| Free-flowing | Rails leave each junction along its ports (the node is turned to fit) and bend on the way (`bend`). No grid, no mirror. Tightest bend 6.4 m (engine limit 2 m). |
| Heights | B and C sit 4 m up (ramps up to 18%); the skyway B-F climbs to 9 m and crosses 7 m over H-I (25% at its steepest); the B-C and D-E rails have small humps. Robots keep their speed on slopes. |
| Junctions | Turn radius 4 m (the engine default; the grid used 2). T junctions = a straight pair + a branch at 90 degrees, I is an X. |
| Bigger level | 549 m of rail (414 before), rails 25-83 m long. Driving every rail without a premove takes under 150 s in the test. |
| Places | Four homes (MazeSpot roles from the old hunters: the bot waits at `blinky` = C on the menu) and four spawns H, I, G, D (`spawn`); the bot starts on the spawn farthest from you. |

Rails crossing over each other: coins are only taken within 1.5 m of height (`kPickupHeight`),
so driving under the skyway takes nothing up there, and the bot's coin routes match coins to
rails in 3D.

Places are `MazeSpot` components (`schemas/coin_rush.schema`) on entities named `Home Blinky`
... `Spawn 4`, data only. Game code reads the track with `load_maze()` / `check_maze()`
(`code/core/maze.hpp`); `coin_rush_test` fails when a rule breaks, and a run prints any broken
rule at start.

## Change it

Edit `NODES` (x, z, height), `RAILS` (from, to, bend, hump), `HOMES`, `SPAWNS`, `START` in
`tools/track_layout.py`, then:

```
python3 games/coin-rush/tools/track_layout.py games/coin-rush     # rails, spots, robots, camera
python3 games/coin-rush/tools/coin_layout.py games/coin-rush      # coins on the new rails
python3 games/coin-rush/tools/environment.py games/coin-rush      # deck, pillars, props
build/linux/bin/Debug/rt validate games/coin-rush
ctest --test-dir build/linux -C Debug -L game:coin_rush --output-on-failure
```

`track_layout.py` writes `main.rails.json` itself (knots every ~6 m along each curve; the
engine's auto-smooth curve runs through them) and prints each rail's length, tightest bend and
steepest slope. The Python tools read the rails through `tools/rail_curves.py`, a copy of the
engine's rail bake (`modules/rails/core/rail_bake.cpp`), so coins, the deck and the pillars sit
exactly on the rails the engine draws. Moving a node in the editor is fine too: rerun
`coin_layout.py` and `environment.py` afterwards.
