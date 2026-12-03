# The level look: a dark spaceship interior

Vlad's concept C "Simple deck" (Dec 1 2026; concepts in the project files under
`coin-rush/spaceship/`), inspired by a near-future ship interior: light grey wall panels, dark
steel frames, orange accents, yellow-black hazard rings, lamp strips down the ceiling. Dark
overall: pools of light under the lamps, fog swallowing the far corridors. It replaced the
Egyptian tunnels (the earlier look, in git history before Dec 2026). Static scenery only:
rails, platforms, robots and UI are untouched, and the maze layout is the same.

## What's there

- **Corridors** (every rail, 4 m wide, 5.6 m high): the wall faces carry the `panels`
  texture (1 m panels, seams at 2 and 4 m) from the floor to 4.15 m, then a dark steel duct up
  to the ceiling; a dark kick band at the foot and a thin orange stripe at 2.55 m run along
  every wall, on through T junctions. The "Wall NN" boxes ([maze.md](maze.md)) stay behind
  the wall faces for the menu view (their tops are the hull, `wall` material) and the hunter
  markers' wall checks.
- **Frames:** dark steel wall ribs every ~3.5 m (no ceiling beams: they hid the lamp strips
  from the follow camera), and a portal frame (two posts + a lintel from 4.6 m) where each
  corridor meets a junction.
- **Bays** between ribs: mostly plain panels (Vlad: simpler, fewer details). By chance
  (`BAY_KINDS`, `SEED`): a closed sliding door (dark frame, grey leaves, hazard band), a
  console (white base, orange band, dark head, cyan screen) or an orange handrail.
- **Floor:** 1 m steel plates (`plates` texture, seams under the rails), projected from
  above. Every junction has a yellow-black hazard ring around the node.
- **Ceiling:** dark plates; a lamp strip in a dark housing hangs 0.3 m below it down the
  middle of every bay, a lamp ring over every junction.
- **Rails:** the engine's grooved track (`RailNetwork.profile` "grooved", engine request
  #11), now dark steel (`rail`, `rail_groove` materials). Platforms: [platforms.md](platforms.md).

- **Glow and life** (Dec 3 2026, `docs/feel.md`): the orange stripe, console bands and handrails
  glow a little (`orange` material `glow` 0.5); six wall vents breathe steam from the kick band
  (`Env Vent 1-6`, `fx/vent_steam.fx.json`, picked with their own seed so the meshes don't
  change); the ship hums (`sounds/ambience/ship_hum.sound.json` on Atmosphere).

## The round colour

The lamp strips are their own mesh, `Env Ceiling Lights 1-1` (`models/env/ceiling_lights/`).
The run (`code/core/coin_rush.cpp`, `light_ceiling`) swaps its material to
`materials/env/ceiling_light_<colour>.material.json` when a run starts and at every new
round: yellow, green, blue, red, violet, the platforms' colours (`code/core/coins.hpp`
`ceiling_material`). On the menu they are white (`ceiling_light_white`, and the lamps' real-time
"Round Light"s white too; Vlad, Dec 3 2026): the first round's colour comes on when you tap to play.

The light the lamps cast is baked, and the engine can't change a bake's colour at runtime yet,
so the lamps are baked cool white and only the strips change colour. Engine request #18
([tinted-baked-lights.md](engine-requests/tinted-baked-lights.md)) asks for baked light
groups with a runtime tint; then the walls and floor take the round colour too.

Until then (Vlad, Dec 3 2026: "the lamps don't make light") each lamp prefab also has a child
"Round Light": a small real-time PointLight (0.3, range 3.5 m, haze 0.6) the game recolours
with the strips (`Run::light_ceiling`). Near the camera it tints the housing, the ceiling and
the upper walls and glows in the air; only the nearest few are drawn (the quality profile's
`max_lights`, haze on Medium / High). The baked white spots were made a little stronger and
narrower the same day (2.2 / 2.6, 120° cone, softness 0.6) so they leave pools of light on the
floor; that needs a new bake (Window > Lighting, and the Android bake).

## How it's built

`tools/environment.py` reads the rails (`main.rails.json`) and writes, in Python only (no `rt`
needed):

| File / entity | What | Lighting |
|---|---|---|
| `models/env/architecture/architecture_11.glb` (Env Architecture 1-1) | wall faces, bands, ducts, ribs, portals, floors, ceilings | bake (Static) |
| `models/env/details/details_11.glb` (Env Details 1-1) | doors, consoles, handrails, hazard rings, lamp housings | bake (Static, `lightmap_scale` 0.4) |
| `models/env/glow/glow_11.glb` (Env Glow 1-1) | console screens | emissive |
| `models/env/ceiling_lights/ceiling_lights_11.glb` (Env Ceiling Lights 1-1) | lamp strips + junction rings | emissive, round colour |
| Env Lights (`main.lights.layer.json`) | 92 `Ceiling Light NNN` (one per bay) + 16 `Junction Light NNN`, instances of `prefabs/ceiling_light.prefab.json` / `junction_light.prefab.json`: SpotLights pointing down (a 150 deg cone, so the ceiling right above them stays dark: point lights 0.55 m under it burnt bright spots into it) | baked |
| `materials/env/*.material.json` | one per slot (the `.glb.import.json` maps them), plus `ceiling_light_<colour>` | |
| `main.scene.json` | Atmosphere (`Look`: exposure, contrast, bloom, dark blue fog 8-34 m; `BakedLighting`), the Ambient Light (a very dim cool fill) | |

Four meshes, about 8k triangles in all, 12 material slots (Vlad's editor is a Debug build and
pays for every draw: keep the scenery merged, `REGIONS` 1). Every face of a Static mesh is a
lightmap chart, so hidden faces (against walls, floor, ceiling, tops above the camera) are
left out. Textures: 3 x 512 px + 2 normal maps (`tools/textures.py`).

## Change it

Tune the constants at the top of `tools/environment.py` (heights, `BAY`, `BAY_KINDS`,
`MATERIALS`, `ROUNDS`, `CEILING_LIGHT` / `JUNCTION_LIGHT`, `LOOK`, `FOG`, `SEED` for another
shuffle of doors and consoles), then from the engine root (Windows: `python`):

```
python3 games/coin-rush/tools/environment.py games/coin-rush
```

It replaces the scenery and lights layers, the env materials and meshes, and sets the
Atmosphere and Ambient Light in `main.scene.json`; the lamp prefabs are written only when
missing (change a lamp's light in the editor: every lamp of that kind follows). After a maze
change (`tools/maze_layout.py`) run it again. The textures change only with
`python3 games/coin-rush/tools/textures.py games/coin-rush` (numpy, Pillow); the PNGs are
committed.

## Seeing it

The lamp light lives in the bake: in the editor **Window > Lighting**, preset **Final**,
**Bake** once after pulling (GPU), then **Lit** view. Without a bake the corridors show only the
dim fill light and the glowing strips. A bake from the Egyptian look is stale (different
meshes): bake again, also before Build APK (the APK takes the bake as it is).
