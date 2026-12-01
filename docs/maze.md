# The maze

The expedition's pyramid labyrinth (milestone E1 of [expedition.md](expedition.md)), approved
by Vlad on Nov 30 2026 as "draft 3". The old 54 m coin-chase grid (milestone 2) is gone.

## Layout

About 81 x 81 m, north (-z) at the top, entrance at the bottom. 52 rail nodes, 58 rails,
about 860 m of rail. The outline is irregular on purpose (lobes and spurs, no square), and the floor
has small height changes.

| What | How |
|---|---|
| Grid | Main nodes on a 13.5 m grid (`MAIN_NODES` in `tools/maze_layout.py`, `(x, y_south, h)` in layout metres). |
| Turns | Every turn is a 5 m curve, never a sharp bend. Junctions (3 or 4 rails) curve their turns themselves (`junction_radius` 5 m). The engine doesn't curve a node with two rails, so every corner is two nodes where its 5 m arc meets the rails (the first keeps the corner's id, the second is `n_e1a71xxx`) joined by a rail `r_e1a71xxx` with a knot in the middle of the arc (fixed Dec 1 2026: the corners were sharp until then). Rails leave at least 2.5x the curve's cut straight (the tool asserts it). |
| Corridors | 5 m wide (2.5 m each side of the rail), curving with the rail at turns. Rock at least 1 m thick between rails that don't meet. |
| Height | Raised gallery +2 m (the north row `T1`-`T3`, three ramps of 27 m, about 7%), sunken hall -1.5 m (east, two ramps). Ramps only on straight rails; junctions on flat ground. Rails are cubic curves with flat ends, so a ramp is a smooth S. |
| Dead ends | 12, every one a place: the **entrance** (south), two **exits** (west and east) and nine **pedestals** (five artifacts, four fakes, see [artifacts.md](artifacts.md)). Pedestal branches split a main rail at its middle; their corridor runs on 3.2 m past the node into an alcove holding the pedestal (`PEDESTAL_RUN`, `PEDESTAL_AT`). |
| Hunter homes | Pinky `T1` (north-west), Blinky `T3` (north-east), Inky `C1` (west), Clyde `C4` (sunken hall). All four are corners, so each hunter parks on its corner's first arc end. |
| Start | The junction just inside the entrance (13.5 m in from the doorway's dead end), facing into the maze (the Player's `start_node` / `start_port`, and every run). |

Places are `MazeSpot` components (`schemas/coin_rush.schema`): `role` (`entrance`, `exit`,
`pedestal`, `blinky` ... `clyde`, or the old `spawn`), the rail `node`, and for pedestals the
`item` (`vase`, `scarab`, `mask`, `crown`, `anubis`, or `fake_<rarity>`). They are data only
(no mesh). Game code reads them with `load_maze()` and checks them with `check_maze()`
(`code/core/maze.hpp`): every dead end is the entrance, an exit or a pedestal (and those are
dead ends), every port has a rail and every way in a way out, rails are 5 m or longer, homes
are distinct and not dead ends, everything is reachable from the entrance.
`entrance_start()` gives the run's start. `coin_rush_test` fails when a rule breaks, and a run
prints any broken rule at start.

Hunters and dead ends (`ChaseMap`, `code/core/chase.hpp`): a hunter drives into a dead end when
its shortest route goes there (the player is in it, or turning around there is quicker than
going round; a turnaround counts as 6 m) and turns around at the end (`Swipe::Up` there; the
engine's "turn at end").

## The look

The Egyptian tunnel look ([environment.md](environment.md), `tools/environment.py`) is built on
top: run it after `maze_layout.py`. `maze_layout.py` makes the rock (`models/maze/walls.glb`,
"Maze Walls", up to 7.7 m, not Static: seen only from the menu camera) and the plain floor
(`models/maze/floor.glb`, under the lit slabs). Line of sight for the hunter badges uses the
`Wall NNN` entities: the rock as 1 m-rasterized boxes (Transform only, no mesh).

## Change it

Edit `MAIN_NODES`, `MAIN`, `BRANCHES` or `HOMES` in `tools/maze_layout.py` (needs `shapely`
2: `pip install shapely`), then from the engine root (Windows: `rt.cmd`, `python`):

```
python3 games/coin-rush/tools/maze_layout.py games/coin-rush /tmp/maze
echo '{"type": "rails", "version": 1}' > games/coin-rush/content/scenes/main.rails.json
build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.rails.json /tmp/maze/rails.json
build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json /tmp/maze/scene.json
python3 games/coin-rush/tools/environment.py games/coin-rush /tmp/env
build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json /tmp/env/scene.json
python3 games/coin-rush/tools/artifacts.py games/coin-rush /tmp/art
build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json /tmp/art/scene.json
build/linux/bin/Debug/rt validate games/coin-rush
ctest --test-dir build/linux -C Debug -L game:coin_rush --output-on-failure
```

The script writes the two meshes and the commands; the scene commands delete what it made
before (ids `e_e1a7...`, and the old maze's `e_3a2e...`) and recreate it, and leave the rest of
the scene alone. Nodes keep their ids only while the layout keeps its node order. For a
top-down picture, `rt render ... --game` uses the menu camera (205 m up); set the Look's `fog`
to 0 for the shot (the fog hides the maze from that height). Then bake the light again
(editor Window > Lighting, or `rt bake ... --device gpu`).
