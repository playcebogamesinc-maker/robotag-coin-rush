# Performance on phones: analysis and milestone plan (P0-P6)

Vlad, Dec 1 2026: "with one chaser fps is normal, with 4 it drops significantly." This page
ranks where Coin Rush spends frame time per hunter, from reading the game and engine code
(engine at M25 step 7), and orders the optimization milestone. Vlad OKed the plan on Dec 1 2026;
state per step in the table's last column. Measurements come from Vlad's PC and phone (no engine builds in the
cloud, Vlad Dec 1 2026).

## What changes between Expedition 1 and Expedition 2

Both expeditions have the same five robots in the scene: in Expedition 1 the three idle
hunters stay parked at their homes, but they are still animated every tick and drawn when in
view (engine request #16 would switch them off). So the drop is not "more robots exist", it is
what an **active** hunter costs on top of a parked one:

| | Expedition 1 | Expedition 2 |
|---|---|---|
| Hunters hunting | Blinky | Blinky, Pinky, Inky, Clyde |
| Speed | 0.5 x player | 0.6 x player |
| Cunning (plays its role) | 50% of the time | always |
| Badges in the marks model | 1 | 4 |
| Hunters near the player, on screen | rarely | often (they surround you) |

## Cost centres, ranked

Most likely first. "Per hunter" = grows with each active hunter.

### 1. Hunter badges in the UI script (per hunter, CPU, every frame) — likely the main one

- `publish_marks` sends the `hunter_marks` model **30 times a second**, and its numbers
  (`vx`, `vy`, `vz` with 2 decimals, `d`) change on almost every send, so the UI script always
  runs: QuickJS parses the JSON, `reconcile` walks it, `edgeSpots` recomputes every badge,
  and each of the 4 `HunterTag` views searches the list.
- Each badge's size is set with `width`, `height`, `borderRadius`, `borderWidth` and the
  head image's size, and edge badges are placed with `left` / `top`. Those are **layout**
  properties: every change marks Yoga dirty, so the whole HUD layer is laid out again and the
  whole UI draw list rebuilt. With 4 hunters that is ~4x the property changes on every update.
  (`translateX`, `translateY` and `scale` would move and size the same pictures without any
  layout: they are applied when drawing.)
- Hunters outside the 42 m radius are still in the list: their faded-out badges keep getting
  updates.
- QuickJS is an interpreter: on a phone this kind of work is typically 0.3-1 ms per update,
  which is a lot inside a 16.7 ms frame. It is also **invisible in the perf overlay**: the
  player hands models to the script (`set_model`) between the `game` and `wait` zones, outside
  any zone (engine `player/src/main.cpp`), so it shows only as a lower fps.

### 2. Drawing the hunters themselves (per hunter on screen, draws + GPU)

- Every hunter is a full Olly (15 parts) with **its own** body and accent materials, and both
  have an `outline` (inverted hull: each outlined part is drawn twice). The engine's
  instancing (M25 step 4) batches only parts with the same material, so hunters don't share
  draws with the player or each other: roughly 20-25 extra draws and a second full-size pass
  of the outlined parts for each hunter on screen.
- Hunters close to the camera cover a big part of the screen (toon + outline hull + probe
  light + contact AO), so fill cost rises when they surround you.
- Hunters past the fog's end (34 m) are invisible but still drawn when inside the view.
- Parked idle hunters (Expedition 1) are drawn whenever their home is in view.

### 3. Hunter brains (per hunter, CPU, every tick) — small on the phone, big in the editor

- `steer_hunters` runs `plan_chase` **every tick (60 / s)** for every hunter, although a
  hunter only uses its goal when it decides a turn (3 m before an intersection).
- `plan_chase` runs one Dijkstra for the player's likely route, Inky runs a second one, and
  Pinky / Inky / Clyde test every waypoint against every port. Expedition 1's lone, half-cunning
  Blinky skips most of it.
- `ChaseMap::moves()` returns a fresh `std::vector` on every call, inside the Dijkstra loops
  and `choose()`. The railway is small (52 nodes, ~130 arrivals), so in an optimized phone
  build this is probably well under 0.1 ms; in the PC editor's **Debug** build (engine
  request #12 A still open) allocations and checked iterators make it many times slower.

### 4. Marker maths (per hunter, CPU, 30 / s) — small

`mark_hunter` snaps both robots onto the nearest rail by testing every rail edge, then a line
of sight over ~170 wall boxes. Cheap natively; it could use the hunters' rail spot that the
brains already have.

### 5. Things that are the same for 1 or 4 hunters (not the drop)

Robot animation and contacts run for all five robots in both expeditions; the `run` model is
sent only when it changes; WorldUI placement is C++ and cheap; the level geometry and the 103
baked lamps cost the same. These matter for the overall budget (P5), not for the drop.

## Where the drop is seen

PC numbers from the editor are Debug-build numbers (CPU bound, engine request #12 A), so they
exaggerate items 1 and 3. The phone APK is optimized (engine M25 step 1). The plan's first step
pins down which one we are fixing.

## The milestone: ordered steps

| # | Step | Side | Expected gain | Depends on | State |
|---|---|---|---|---|---|
| P0 | **Measure.** Perf zones in the game code (`hunters` around the brains, `marks` around the badges); Vlad records a phone "Send perf report" (tap the FPS chip, 30 s) in Expedition 1 and in Expedition 2, and says whether the drop was on the phone or in the editor | game (small PR) + Vlad | Real numbers per part; confirms the ranking | – | done in game code (zones `hunters`, `hunter_plan`, `marks` inside `coin_rush`); phone reports from Vlad pending |
| P1 | **Badges without layout.** Size badges with `scale` and place edge badges with `translateX` / `translateY` (no `width` / `left` changes per update); send the marks at 15 / s, rounded (`vx`.. 1 decimal), only hunters within the radius plus a margin, and skip a send when nothing changed; `pulse` in its own small model | game | UI script work per update roughly halved, layout work per update gone; the biggest per-hunter win if P0 confirms item 1 | P0 | done: badges laid out once at the biggest size, sized with `scale`, edge badges placed with `translateX` / `translateY`, ghost rim hidden by colour (no `borderWidth` change); hunters past 50 m left out of the model. Kept 30 / s with 2 decimals: at 15 / s edge badges would step visibly (the UI can't glide them without per-frame script work) |
| P2 | **Brains on demand.** Re-plan only when something changed (a robot reached a new rail or node, the player's queued turn changed) or every ~0.1 s, instead of every tick; precompute each arrival's moves once (no vector per call) | game | Brain CPU 5-10x lower; most noticeable in the editor (Debug) | – | done: `steer_hunters` plans again only when a robot's node / way in / parked state, the player's queued turn or goals, or a hunter's mode changed, or every 6 ticks; `ChaseMap::moves` returns lists made once |
| P3 | **Marks from rail spots.** Distances from the brains' rail spots (`ChaseMap::distance`) instead of snapping positions onto rails; walls tested once per hunter at 15 / s | game | Small CPU; also exact rail distances on curves | P2 | dropped for now: small gain, and the brains' rail distances are one-way (a hunter can't turn back), while the badges' distance is the plain distance along the rails that Vlad chose |
| P4 | **Cheaper hunter bodies.** Try hunters without outline beyond ~15 m, or one shared body material so hunters instance together (if the engine can vary colour per instance: engine request); compare draws with `rt render --game` at a follow-cam shot | game, maybe engine request | ~20 draws less per hunter on screen; less fill | P0 | |
| P5 | **Engine requests** (general, not Coin Rush specific): (a) put the player's UI model hand-off and WorldUI update inside the `ui` perf zone; (b) skip drawing entities that are fully fogged (past `fog_end`); (c) `rt perf` / `rt render --request` with a JSON body and from the follow camera, so CI can measure a 4-hunter run (extends #12 E); (d) #16 robots on/off (idle hunters not drawn or animated); (e) #12 A Release builds from the Hub | engine | (a) honest overlay numbers; (b) fewer draws in long corridors; (c) a CI budget that catches regressions like this one | – | |
| P6 | **Budgets and check.** Add `cpu_ms` to `quality.json` budgets, a CI perf run in Expedition 2 once P5 (c) exists, phone reports again, docs | game | Keeps the gain | P1-P5 | |

Order of work: P0 first (an afternoon), then P1 (the probable main cause), P2 + P3 together,
P4 after its numbers, P5 requests written alongside, P6 last.

Survives the expedition direction: everything here is about hunters, badges, the UI and the
render budget, not the maze layout.

## What Vlad does

1. OK this plan (or reorder it).
2. After the P0 PR: in a phone build, start Expedition 1, tap the FPS chip, "Send perf
   report", play 30 s; then the same in Expedition 2. (Reports land in the engine repo as `perf` issues
   until engine request #13 routes `coin_rush` here; I read them there.) Say where you saw the drop (phone or
   editor).
