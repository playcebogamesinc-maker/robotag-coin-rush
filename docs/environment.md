# The level look: the Park circuit

Vlad chose concept A "Park circuit" on Dec 8 2026 (concepts in the project files under
`coin-rush/race/`) for the coin race: a bright, friendly kart-racing park dressed with the
engine's Robotag house style (engine `style/`: "cheerful arcade racer" palette, toon props,
daylight). It replaced the dark spaceship interior (Dec 1-8 2026) and, before that, the Egyptian
tunnels; both are in git history (`tools/environment.py`, `tools/textures.py`,
`tools/ambience.py` before this change). The maze layout, rails, coins, robots and UI are
untouched.

## What's there

- **Daylight:** the style's `daylight` prefab in `main.scene.json` (sun, sky blue ambient,
  `Sky`, `Look` with light fog from 90 to 200 m, bake settings). Our only override:
  `BakedLighting.texels_per_meter` 4 (the level with its town is about 120 x 120 m).
- **Ground:** the maze's `Floor` is the style's grass (100 x 100 m, Static), `Ground Far`
  (320 m) reaches the fog. The maze's blocks (the "Wall NN" boxes, [maze.md](maze.md)) are lawns
  0.1 m high; the outer verge (Wall 09-12) carries the barrier round the outside.
- **Track:** asphalt with red / white curbs under every rail (`models/park/track_bed.glb`, the
  style's `make_track_bed.py`), light steel grooved rails (`rail`, `rail_groove`). Red / white
  crash barriers (0.7 m, 2 m pieces) 0.3 m inside every lawn's edge (2.3 m from the rail) and
  round the outside; tyre stacks at some block corners, chevron signs at the outer corners, the
  start gate over the south straight (cosmetic: the race starts at the spawns).
- **Blocks** (north = -Z): NW orange rocks and pines; N middle two shops back to back; NE a
  pond on a sand rim; W / E flags and bushes; the big middle block a pond with trees; SW the tall
  teal tower; SE the pink tower and a rock. Tall props keep 1.8 m inside a lawn (3.8 m from the
  rail), so the follow camera never looks through one.
- **Trackside town:** grandstands north and east facing the track, pit garages and shops west,
  towers and billboards at the corners, flags; a tree belt round it, hills, canyon mesas, clouds
  and three balloons behind.

## How it's made

`tools/environment.py` (Python, no `rt`; needs numpy, shapely and the engine's `style/`):

```
python3 games/coin-rush/tools/environment.py games/coin-rush     # from the engine root
```

It writes `content/models/park/*.glb` (+ `.import.json`: slot `props` -> the style's `props`,
`cloud` or `track` material), the scenery layer, the maze layer's Floor and lawns, the rail
materials and the daylight prefab in `main.scene.json`. Many small props are merged into one
model per area (`barriers_*`, `nature_*`, `background_1..8`, `hills_*`, `canyon_*`, `clouds_*`,
`flags`): one draw call each, since Static props can't be instanced. The big props (grandstands,
shops, towers, billboards, the start gate, balloons) are style prefab instances you can move in
the editor (group "Buildings" in the scenery layer). A re-run makes the same level (`SEED`).

Budget: about 55k triangles in the merged models (50 belt trees, `TREES`); the whole level about
134k with everything on screen at once, inside Low's 140k (Problems window, "Phone budgets").
Every merged model stays under 5000 triangles (the engine's "no LODs" hint: the tree belt is
split into 8 slices round the centre) and under 200 m across (its "centimeters?" check: clouds
per quadrant).

**After running it, bake** (editor: Window > Lighting, then the Android bake): the props' shadows
and the lawns' contact shading come from the bake; without it the level shows live lighting.

## Game code

Nothing in the game recolours the level any more (the ship's ceiling strips and round lights are
gone). `code/core/coin_rush.cpp` only counts "Wall NN" boxes taller than 1.5 m as hiding the bot
from the camera, so in the open park the bot's badge never turns hollow. Coins are drawn up to
60 m from the camera's robot (the park shows most of the maze).

## Checking without the engine

The concept renderer in the project files (`coin-rush/race/kart.py`, numpy rasterizer with sun
shadows) has a variant `S` in `coin-rush/race/r2/check.py` that draws the scene files as written
(`SS=1 SHOTS=ingame,overview python3 -I check.py <engine> <game> <out> S`).
