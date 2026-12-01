# The level look: Egyptian pyramid tunnels

Built from basic shapes (boxes and low-poly turned shapes) with stone textures, matching Vlad's
reference images (Nov 27 2026) and "Look and feel" in [gameplay.md](gameplay.md). Rebuilt on
Dec 1 2026 for the expedition labyrinth ([maze.md](maze.md): curved corridors 5 m wide, ramps):
walls, stone courses, floor and ceiling now follow the corridor outline and the floor height. Static
scenery only: rails, artifacts, robots and UI are untouched. Uses the engine's M19 / M20 features
(baked lamps, directional lightmaps, denoiser, fog, textures, corner darkening, outlines).

## What's there

- **Tunnel:** a ceiling closes the tunnel 5.6 m above the floor (it follows the ramps). The
  ceiling faces down only, so the top-down menu view still looks into the maze. The lit wall
  faces (Env Walls) run along the corridor outline, curves included, 2 cm in front of the rock
  ("Maze Walls", made by `tools/maze_layout.py`, not Static: it stays for the menu view). While
  playing the rock is hidden behind those faces but still drawn, so its `wall` material is
  cheap: the stone projected from above (its tops in the menu), no normal map. The hunter
  markers' wall checks use the `Wall NNN` boxes (Transform only).
- **Every corridor** (a rail's straight part; the 5 m curves at turns and junctions stay
  clear): pillar pairs every ~3 m (base, shaft, capital) with a ceiling beam, heavy lintels
  where it opens into a junction. Along every wall, curves and ramps included: stone courses
  (skirting, two bands, cornice) as connected strips cut into ~8 m pieces (`STRIP_PIECE`: one
  lightmap chart each), a floor of 1 m slabs.
- **Rails:** the engine's grooved wheel track (`RailNetwork.profile` "grooved", engine request
  #11, like Vlad's reference image): two dark iron lips, a darker groove the wheel runs in, a
  low foot; at T, X and corner junctions the grooves cut through the other rails' lips. The
  rails sit 0.12 m above the floor (`RAIL_Y` in `tools/maze_layout.py`, `depth` 0.12). Set by
  `tools/environment.py` (`RAILWAY`, materials `rail` / `rail_groove` in `RESTYLE`); they are
  probe-lit, not Static, so the lightmap is unchanged.
- **Stone:** three tileable textures with normal maps in `content/textures/env/` (made by
  `tools/textures.py`): `sandstone` (ashlar blocks in 0.5 m courses: walls, pillars, trim,
  props, ceiling), `slabs` (floor; projected from above, seams on whole metres) and
  `glyphs` (carved hieroglyph columns on the glyph panels). Each image covers 2 x 2 m
  (`tiling` 0.5). Normal maps show on Medium / High (phones run Medium), not on Low.
  The meshes carry UVs: each face projected along its main axis in world metres
  (`face_uv` in the tool), the same picture triplanar mapping gave on these boxes, with 2
  texture reads per pixel instead of 6 (materials `mapping` "uv"; the floor slabs "world").
- **Torches:** iron bracket, cup and flame on every other pillar pair, fire bowls in the glyph
  corridors. Each flame has a baked `PointLight` (warm, range 7.5 m; fire bowls 7 m), 103 in
  all, grouped under "Env Lights" (layer `lights`), each an instance of
  `prefabs/torch_light.prefab.json` or `prefabs/bowl_light.prefab.json`: change the prefab to
  change every lamp of that kind, then re-bake ([scene.md](scene.md)). The flames themselves are emissive (they glow and bloom,
  but don't light the bake). No real-time lights: the lamps light the lightmaps (with soft
  shadows, directions for toon light steps) and the rail probes (robots and rails).
- **Themes** (each corridor gets one, so neighbours differ, like the second reference):
  `hall` (torches on both sides, fallen blocks, a gate of heavy pylons in the middle),
  `gallery` (pharaoh guard statues facing each other, gold), `storage` (clay pots),
  `glyphs` (carved hieroglyph panels and floor fire bowls), `steps` (stepped blocks, a gate).
  Props (blocks, statues, pots, gold) have a thin dark outline so they read at a glance.
- **Atmosphere:** no sun (a dungeon: the scene has no DirectionalLight), a dim cool fill
  (`AMBIENT`, `AMBIENT_COLOR`) against the warm torches, an `Atmosphere` entity with the `Look`
  (contrast, vignette, bloom on the flames, **fog**: the far end of every corridor fades into
  warm darkness from 7 m to 34 m) and `BakedLighting` (denoiser, corner darkening `ao_*`,
  `max_size` 1400).
  Torch haze (engine M22 `PointLight.haze`, a glow in the air around the nearest torches) is
  ready but off: `HAZE` in the tool, 0.12 looks right, it cost about 10% of the frame.
  Torch flicker: the engine's `LightAnimation` (M21) turns a baked lamp into a live one
  (direct light drawn every frame, 16 at most, 4 per mesh), which doesn't fit 128 lamps over
  maze-sized meshes, so the lamps stay baked and steady.

Clearance: nothing comes closer than 1.05 m to a rail's centre line (torch cups; pillars
1.4 m, props 1.3 m), the junction squares are empty, beams and lintels start at 4.45 m (the
follow camera rides about 3.9 m up).

## How it's built

`tools/environment.py` imports `tools/maze_layout.py` (the nodes, rails, corridor outline and
floor heights) and writes:

| File / entity | What | Lighting |
|---|---|---|
| `models/env/walls/*.glb` (Env Walls 1-1) | the lit wall faces along the outline | bake (Static, `lightmap_scale` 0.6) |
| `models/env/architecture/*.glb` (Env Architecture 1-1) | pillars, beams, lintels, floor slabs | bake (Static) |
| `models/env/ceiling/*.glb` (Env Ceiling 1-1) | the ceiling | bake (Static, `lightmap_scale` 0.25) |
| `models/env/trim/*.glb` (Env Trim 1-1) | wall courses, gate inlays | bake (Static, `lightmap_scale` 1.5: the 0.14 m fronts bake dark under about one texel) |
| `models/env/props/*.glb` (Env Props 1-1) | blocks, steps, statues, glyph panels | bake (Static) |
| `models/env/details/*.glb` (Env Details 1-1) | small things: iron, pots, gold, small blocks | bake (Static, `lightmap_scale` 0.4) |
| `models/env/flames/*.glb` (Env Flames 1-1) | torch and fire-bowl flames | emissive (glows) |
| Env Lights (128 `PointLight`s) | the torch light | baked |
| `materials/env/*.material.json` | one per slot (the `.glb.import.json` maps them) | |
| Atmosphere, Ambient Light, Floor | scene entities / settings | |

Everything is merged into seven meshes (`models/env/<kind>/<kind>_11.glb`, entities
"Env <Kind> 1-1"): seven draws instead of thousands, about 62k triangles in all (the
labyrinth is about twice the old grid). Triangle budgets (`quality.json`, `rt perf` in CI) went
up with it: Low 140k -> 180k (the top-down menu view sees everything), Medium / High 260k ->
320k. CI measures without a bake, where every mesh also goes into the live shadow map (305k on
Medium); with the bake, as the game runs, only moving things cast there (157k). The
tool can split them into regions (`REGIONS`): 3 x 3 was tried on Nov 29 2026 and dropped,
because 9x the draw calls cost far more in the editor (a Debug build) than the overdraw it
saved. Worth another try once the engine culls draws off screen (engine request #12,
[performance.md](engine-requests/performance.md)). Every face of a Static mesh is a
lightmap chart, so hidden faces (against walls, floor, ceiling) are left out and the small
details get a lower lightmap density. The bake fits 1400 x 1400 (3.3 texels per metre on the
labyrinth, from 6.8 on the old grid: walls 2, stone courses 5, floor and pillars 3.3; 3.5 MB on
a phone with ASTC, inside the 4 MB budget). Lightmap UVs are made by the engine
(xatlas) when it bakes; the .glb files carry none. Textures are 6 x 512 px (about 2 MB on a
phone).

## Change it

Tune the constants at the top of `tools/environment.py` (heights, spacing, `THEMES`,
`MATERIALS`, `TORCH_LIGHT`, `FOG`, `SEED` for a different theme shuffle), then from the engine
root (Windows: `rt.cmd`, `python`):

```
python3 games/coin-rush/tools/environment.py games/coin-rush /tmp
build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json /tmp/scene.json
build/linux/bin/Debug/rt validate games/coin-rush
build/linux/bin/Debug/rt bake games/coin-rush/content/scenes/main.scene.json --device gpu
```

The script replaces what it made before (entity ids `e_e9a7...`) and leaves the rest alone.
After a maze change (`tools/maze_layout.py`), run it again. The textures change only with
`python3 games/coin-rush/tools/textures.py games/coin-rush` (needs numpy and Pillow); the PNGs
are committed.

## Seeing it

The torch light lives in the bake. In the editor: **Window > Lighting**, preset **Final**,
**Bake** once after pulling (GPU; the Android build bakes by itself). Without a bake the
tunnels show only the dim fill light. The view must be back on **Lit** (the "Baked light" view
shows the bake on white surfaces). The bake is generated data (`.cache/bake/`), never committed.
