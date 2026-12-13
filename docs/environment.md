# The level look: the retro arcade valley

Vlad's refs on Dec 8 2026 (synthwave: purple low-poly rocks with lime tops, palms, a striped
sunset, pixel-art signs, arcade cabinets, a neon-edged track on pillars; "take only the
environment design"), with a free-flowing track ([maze.md](maze.md)). Concepts in the project
files under `coin-rush/retro/`. It replaced the Park circuit (engine `style/` kit, Dec 8 2026),
the spaceship interior and the Egyptian tunnels; all are in git history.

## What's there

- **Retro Sunset** (in `main.scene.json`): a warm pink sun from the north (the sun disc's side),
  purple ambient fill, a deep violet sky fading to pink at the horizon (no sky sun disk: the
  striped sun is a model), `Look` with bloom 0.9 and purple fog from 70 to 300 m, bake settings
  (4 texels per metre).
- **Ground:** the maze's `Floor` (140 x 140 m) and `Ground Far` (400 m) in dark purple
  (`materials/retro/ground`).
- **Track:** a purple deck 2.5 m wide and 0.45 m deep under every rail with glowing yellow edges
  (0.12 m high), a round pad on every junction (radius 4.3 m: the junction curves stay on it),
  pillars every 7 m where the deck is 0.8 m or more up, with an orange glow band; the raised
  junctions stand on a pillar. No pillar stands within 3.6 m of a lower rail. The rails
  themselves are the engine's grooved rails in lavender with a dark groove (`rail`,
  `rail_groove`). A checkered neon arch spans the eastern straight (N4-N5).
- **Props:** purple rocks and plateaus (small near the track, big with palms on top far out),
  45 palms, 22 glowing cubes, five rows of arcade cabinets, chevron signs outside some bends,
  six pixel-art boards (space invader, game pad) round the valley, two glowing waterfalls off
  tall plateaus west and east, a ring of mountains and the striped sun far north.
- **Room for the camera:** nothing taller than the neon edges stands within 3 m of a rail, high
  or low.
- **The camera stays at its height, what's in the way fades (Vlad, Dec 13 2026).** The engine's
  automatic tunnel camera pulls the follow camera in and down wherever the robot is under a
  "roof" 5 m or longer, judged from the boxes of each separate piece of the Static models. The
  deck used to be one piece per rail, so a whole ramp counted as a roof over the robot at its
  foot (7 stretches, ~140 m) and the camera dipped there. Now the deck and its edges come in
  separate ~2 m pieces (every other one a few mm lower, so no corner is shared) and nothing
  counts as a roof. What stands between the camera and the robot fades in a dither, but the
  engine only fades models up to 16 m across: every prop within 8 m of a rail goes in a small
  model per 8 x 8 m cell (`rocks_c*`, `palms_c*`, `glow_c*`), the arch in its own
  (`rocks_arch`, `glow_arch`); the script stops if one of them is wider. The big merged models
  (`track_*`, `rocks_<quadrant>`, `far_*`) are never between the camera and the robot.

## How it's made

`tools/environment.py` (Python, no `rt`; needs numpy, shapely and the engine's `style/tools`
meshkit):

```
python3 games/coin-rush/tools/environment.py games/coin-rush     # from the engine root
```

It reads the rails as the engine bakes them (`tools/rail_curves.py`) and writes
`content/models/retro/*.glb` (+ `.import.json`), `content/materials/retro/`, the rail materials,
the scenery layer, the Floor's material and the Retro Sunset entity. Props are merged into one
model per area (`track_*`, `rocks_*`, `palms_*`, `far_1..8`, `mountains_*`; near the rails one
per 8 m cell, above), lit parts into
their own glowing models (`neon_*`, `glow_*`, emissive family, bloom on Medium / High; no
shadows). Every model stays under 5000 triangles and 200 m across (the editor's art checks;
the script stops otherwise). A re-run makes the same level (`SEED`).

Budget: about 30k triangles for the whole environment (rails, robots and coins come on top),
far inside Low's 140k.

Pillars are our own boxes for now. Vlad asked the engine for a pillar system (Dec 8 2026); when
it lands the deck's pillars can move to it (the rails' `support_spacing` posts exist but sit
under the rail only, not under a 2.5 m deck).

**After running it, bake** (editor: Window > Lighting, then the Android bake).

## Checking without the engine

`coin-rush/retro/build_check.py` in the project files draws the built models, the rails and
the placed coins with the concept renderer (no bake, approximate lighting):
`SS=1 SHOTS=ingame,ground,overview python3 -I build_check.py <engine> <game> <out>`.
