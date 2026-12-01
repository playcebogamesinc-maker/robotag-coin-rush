# Engine request #17: honest UI timing, fogged-out culling, playable perf runs, colour-only instancing

Paste this into the Robotag: Game Engine project. Four small, general features found while
planning Coin Rush's optimization milestone (`docs/perf-plan.md`, Dec 1 2026). None is
Coin Rush specific: any game with a script UI, fog, several enemies or a play-mode camera
gains from them. Order = value for the effort.

## A. Put the UI model hand-off inside a perf zone (player)

`player/src/main.cpp` hands the game's models to the UI script right after the `game` zone:

```cpp
for (const auto& [name, json] : state->session.take_ui_models()) {  // Game -> UI.
    state->ui_script->set_model(name, json);
}
```

`set_model` runs the script's `__rt_model`: JSON parse, store reconcile and every reactive
update the model triggers. That is often the costliest UI work of a frame, and it sits outside
every zone, so the overlay and the phone perf reports show it as missing time. The same for
`world_ui.update(...)` (C++, cheap, but also unzoned).

Ask: wrap both in a zone, e.g. `RT_PERF_ZONE("ui_models")` around the loop (or move the loop
into the `ui` zone), and `world_ui` into `ui`. `rt render --ui --live` the same way if it feeds
models per frame.

## B. Don't draw what fog hides completely (render)

With `Look.fog` on, anything past `fog_end` is drawn as the fog colour, yet it is still drawn:
every draw, its vertices and its fragments. In tunnels and mazes (Coin Rush: fog 7-34 m,
corridors much longer) that is a lot of robots, props and light shafts the player can't see.

Ask: in the frustum cull, also skip an entity whose bounding sphere is entirely beyond the fog's
full distance from the camera (distance fog only, when the fog reaches full strength;
height fog makes it harder, so skip that case). Automatic, nothing for games to set; `rt render
--no-cull` keeps comparing.

## C. Perf runs a game can actually play (rt)

`rt render` / `rt perf --play S --request name@S` send a request without a body, and draw from
the scene's `Camera`. Coin Rush's play view is the robots' follow camera, so CI can only measure the menu's top-down
view, never a run with the four hunters around the player (this is part E of request #12, still
open). Other games choose their runs with a request body (a level, a mode), which `--request`
can't send.

Ask:
- `--request name@S:{json}` (a JSON body after a colon; quote it on the command line).
- When a system offers a camera (`Instance::camera()`, the robots' follow camera), `--game
  --live` / `rt perf --cpu` draw from it (or a `--camera play` flag).

Then a game can budget its real play view: Coin Rush would run
`rt perf main.scene.json --cpu --play 8 --request play@0.5 --camera play` in CI.

## D. Instance parts whose materials differ only in colour (render, robots)

M25 step 4 batches instances with the same mesh range, pipeline, textures and material. Coin
Rush's four hunters each have their own body and accent materials (the same family and flags,
outline on, only `base_color` / `outline_color` differ), so none of their parts batch: each
hunter on screen adds about 20-25 draws (parts + outline hulls) that a batch would fold into a
few.

Ask: let materials that share family, flags, textures and every non-colour parameter batch
together, with `base_color` (and `outline_color`) carried per instance (`InstanceData.material`
already holds per-instance material values). Any game with team colours or coloured enemies
gains the same.

## How Coin Rush uses them

- A: the P0 measurements in `docs/perf-plan.md` (phone reports with 1 vs 4 hunters around) show the
  badges' script cost instead of a gap.
- B, D: fewer draws when hunters are around (plan step P4).
- C: a CI perf budget for a four-hunter run (plan step P6).
