# Performance on phones: analysis and milestone plan (P0-P6)

Vlad, Dec 1 2026: "with one chaser fps is normal, with 4 it drops significantly." This page
ranks where Coin Rush spends frame time per hunter, from reading the game and engine code
(engine at M25 step 7), and orders the optimization milestone. Vlad OKed the plan on Dec 1 2026;
state per step in the table's last column. Measurements come from Vlad's PC and phone (no engine
builds in the cloud, Vlad Dec 1 2026).

The plan was first written during the expedition prototype (Nov 30 - Dec 1 2026, now on the
branch `expedition`). On Dec 1 2026 Vlad chose to publish the classic coin game first, so main is
the coin game again and this page speaks about it: the 54 x 54 m maze, 138 coins, and all four
hunters (Blinky, Pinky, Inky, Clyde) leaving home one after another in every run.

## What changes between 1 and 4 hunters

All five robots are in the scene from the start; until its release a hunter waits at home
(held, animated, drawn when in view). So the drop is not "more robots exist", it is what a
**hunting** hunter costs on top of a waiting one: it drives, it gets a badge, and it comes near
the player and onto the screen (they surround you).

## Cost centres, ranked

Most likely first. "Per hunter" = grows with each active hunter.

### 1. Hunter badges in the UI script (per hunter, CPU, every frame) — likely the main one

- `publish_marks` sends the `hunter_marks` model **30 times a second**, and its numbers
  (`vx`, `vy`, `vz` with 2 decimals, `d`) change on almost every send, so the UI script always
  runs: QuickJS parses the JSON, `reconcile` walks it, `edgeSpots` recomputes every badge,
  and each of the 4 `HunterTag` views searches the list.
- Each badge's size was set with `width`, `height`, `borderRadius`, `borderWidth` and the
  head image's size, and edge badges were placed with `left` / `top`. Those are **layout**
  properties: every change marks Yoga dirty, so the whole HUD layer is laid out again and the
  whole UI draw list rebuilt. With 4 hunters that is ~4x the property changes on every update.
  (`translateX`, `translateY` and `scale` move and size the same pictures without any
  layout: they are applied when drawing.)
- Hunters outside the 42 m radius were still in the list: their faded-out badges kept getting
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

### 3. Hunter brains (per hunter, CPU) — small

The classic brains are already cheap: each tick `steer_hunters` works out one target point per
hunter (a few vector operations), and the hunter's driver only picks a turn when it reaches an
intersection (`choose_swipe`: up to 3 exits, the next intersection's straight-line distance to
the target). No route search, nothing allocated per tick. (The expedition's route-planning
chasers needed "plan only on change"; the coin game doesn't.)

### 4. Marker maths (per hunter, CPU, 30 / s) — small

`mark_hunter` snaps both robots onto the nearest rail by testing every rail edge, then a line
of sight over the wall boxes. Cheap natively.

### 5. Things that are the same for 1 or 4 hunters (not the drop)

Robot animation and contacts run for all five robots; the 138 spinning coins (far ones are not
drawn); the `run` model is sent only when it changes; WorldUI placement is C++ and cheap; the
level geometry and the 128 baked lamps cost the same. These matter for the overall budget (P5),
not for the drop.

## Where the drop is seen

PC numbers from the editor are Debug-build numbers (CPU bound, engine request #12 A), so they
exaggerate items 1 and 3. The phone APK is optimized (engine M25 step 1). The plan's first step
pins down which one we are fixing.

## The milestone: ordered steps

| # | Step | Side | Expected gain | Depends on | State |
|---|---|---|---|---|---|
| P0 | **Measure.** Perf zones in the game code (`hunters` around the brains, `marks` around the badges); Vlad records a phone "Send perf report" (tap the FPS chip, 30 s) early in a run (1 hunter out) and later (all 4 hunting), and says whether the drop was on the phone or in the editor | game (small PR) + Vlad | Real numbers per part; confirms the ranking | – | done in game code (zones `hunters`, `marks` inside `coin_rush`); phone reports from Vlad pending |
| P1 | **Badges without layout.** Size badges with `scale` and place edge badges with `translateX` / `translateY` (no `width` / `left` changes per update); only hunters within the radius plus a margin | game | UI script work per update roughly halved, layout work per update gone; the biggest per-hunter win if P0 confirms item 1 | P0 | done: badges laid out once at the biggest size, sized with `scale`, edge badges placed with `translateX` / `translateY`, ghost rim hidden by colour (no `borderWidth` change); hunters past 50 m left out of the model. Kept 30 / s with 2 decimals: at 15 / s edge badges would step visibly (the UI can't glide them without per-frame script work) |
| P2 | **Brains on demand.** | game | – | – | not needed in the coin game (item 3): the brains only compute target points per tick and decide at intersections. Done on the expedition branch for its route-planning chasers |
| P3 | **Marks from rail spots.** | game | Small | – | dropped: small gain, and the badges' distance is the plain distance along the rails that Vlad chose |
| P4 | **Cheaper hunter bodies.** Try hunters without outline beyond ~15 m, or one shared body material so hunters instance together (needs engine request #17 D); compare draws with `rt render --game` at a follow-cam shot | game, maybe engine | ~20 draws less per hunter on screen; less fill | P0 | |
| P5 | **Engine requests** (general, not Coin Rush specific): engine request #17 (`docs/engine-requests/perf-measure-and-draws.md`): (A) the UI model hand-off inside a perf zone; (B) skip drawing entities that are fully fogged; (C) `rt perf` / `rt render` from the play camera and with a request body, so CI can measure a 4-hunter run (= #12 E); (D) instancing parts whose materials differ only in colour. Also #12 A Release builds from the Hub | engine | (A) honest overlay numbers; (B) fewer draws in long corridors; (C) a CI budget that catches regressions like this one | – | #17 written Dec 1 2026, waits for the engine |
| P6 | **Budgets and check.** Add `cpu_ms` to `quality.json` budgets, a CI perf run with all four hunters out once P5 (C) exists, phone reports again, docs | game | Keeps the gain | P1-P5 | |

Order of work: P0 and P1 done; P4 after the phone numbers; P5 waits for the engine; P6 last.

## What Vlad does

1. In a phone build, start a run, tap the FPS chip, "Send perf report" right after the
   countdown (only Blinky out), and again after ~10 s (all four hunting). (Reports land in the
   engine repo as `perf` issues until engine request #13 routes `coin_rush` here; I read them
   there.) Say where you saw the drop (phone or editor).
