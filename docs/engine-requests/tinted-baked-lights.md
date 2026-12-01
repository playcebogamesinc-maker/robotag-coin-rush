# Engine request #18: change the colour of baked lights while the game runs

Requested Dec 1 2026 for the spaceship look ([environment.md](../environment.md)). General
feature: any game with baked lamps whose colour follows the game state (alarm red, day / night
in a building, a level that changes mood) needs it. Coin Rush only adds the content.

## Why

Coin Rush's ceiling lamps follow the round: when a round starts, the platforms and the ceiling
lamp strips change to that round's colour (yellow, green, blue, red, violet; Vlad, Dec 1 2026).
The strips are an emissive mesh, so their colour is a material swap (done in game code). The
**light they cast** on the walls and floor is baked (108 `PointLight`s, the lightmaps), and a
bake can't change colour at runtime. Real-time lights are not an answer here: the scenery is a
few maze-sized merged meshes (the Debug editor pays for every draw), each lit by its nearest
`lights_per_object` (2-4) lights, and only 8-16 real-time lights are drawn.

Today the lamps are baked white and only the strips change colour.

## What we'd like

1. **Light groups.** `PointLight` / `SpotLight` / `AreaLight` get a `group` (string or small
   int, "" = none). Lights in a group are baked as usual (same shadows, bounces, directions),
   but their contribution is also kept apart from the rest, as brightness at full white.
   One way: a second lightmap where each of up to 3 (or 4) groups owns one channel (its
   brightness), so `light = base + sum(group_brightness[k] * tint[k])`; the rail probes the
   same way (robots and rails pick up the colour too). Coin Rush needs one group.
2. **Runtime tint.** Game code sets a group's tint (colour x intensity) any tick, e.g.
   `lighting::set_group_tint("ceiling", {1.0f, 0.32f, 0.16f})`, default white. Ideally a
   fade time (`set_group_tint(name, colour, seconds)`), so a round change can blend over
   ~0.5 s instead of snapping (nice to have).
3. **Editor / bake:** the Lighting window lists the groups; a "tint" preview field per group
   so a designer can see a colour without running the game. `rt validate` counts groups and
   the extra lightmap MB (budget: phones).

Cost: one more lightmap (an RGBA8 / ASTC image the size of the main one, read in the scenery
shader where the profile allows; Low could skip it and stay white).

## What Coin Rush does with it

- `tools/environment.py`: the `ceiling_light` / `junction_light` prefabs get `"group":
  "ceiling"`.
- `code/core/coin_rush.cpp` `light_ceiling`: next to the strip material swap, call
  `set_group_tint("ceiling", <round colour>)` (the colours are in `tools/environment.py`
  `ROUNDS`, the same as the platforms).
- Re-bake.
