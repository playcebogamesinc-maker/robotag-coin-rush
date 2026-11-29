# Engine request #12: Release builds in the Hub, draw less, and show where the frame goes

Requested Nov 29 2026. All general engine features (any game with a big level gains), nothing
Coin Rush specific.

**State (Nov 29 2026, later the same day):** B (frustum culling) and D (frame timing: engine
M23 overlay, GPU pass timers, `rt render --perf`, `rt perf` budgets, steady frame pacing) are
done, and Coin Rush uses them (`docs/scene.md`). Still open: **A** (the Hub still builds
`build.cmd debug`), **C** (grooved rail triangles, postponed by the engine) and the new **E**
below.

## Why

Vlad's PC showed 140 fps before the pro level look and 70-80 after. The player and editor
present with FIFO vsync, so on a 144 Hz monitor a frame that takes a little more than 6.9 ms
waits for the next refresh: the counter drops straight to ~72, not to 120. A small cost over
the line halves the number, which makes it hard to tell how big a cost really is.

Measured offscreen (lavapipe, 540 x 1170, gameplay camera in a corridor, frame time with
`rt render`), Coin Rush's level before Nov 29: 204k triangles a frame, of which:

| What | Triangles | Note |
|---|---|---|
| Grooved rails (`RailNetwork.profile` "grooved") | ~170k | 83% of the frame's triangles |
| Scenery (5 merged meshes) | ~25k | |
| Robots (5) and the rest | ~10k | |

Game-side fixes in Coin Rush (Nov 29 2026, `docs/environment.md`): the scenery meshes carry UVs
instead of triplanar mapping (2 texture reads a pixel instead of 6), the hidden wall boxes got a
cheap material, and coins farther than 30 m from the player (inside the fog) aren't drawn. GPU
frame time offscreen: High -34%. What is left needs the engine.

## A. The Hub runs a Debug build (most important for what Vlad sees)

`tools/hub/src/updater.cpp` builds `build.cmd debug`, so the editor and player Vlad plays in are
MSVC Debug builds (no optimisation, checked STL iterators, Vulkan validation if the SDK is
installed). There the frame is bound by CPU work per entity and per draw call, not by the GPU:
a first Coin Rush fix split the scenery into 3 x 3 regions (17 scenery draws -> ~150) and the
editor fell from 70-80 to 20-30 fps on a fast PC, while the same change was 28% faster on the
GPU. The level has ~300 entities (128 baked lamps, 138 coins, 5 robots with 15 parts each) and
a few hundred draws: nothing for an optimised build.

Ask: the Hub builds and runs **Release** (or RelWithDebInfo) by default, with a Debug option for
engine debugging; CI keeps building both. Until then fps in the editor says little about phones.

## B. Frustum culling of draws

`SceneRenderer::draw` draws every item every frame, on screen or not (no culling yet). Skip draw
items whose world bounds (`DrawItem::center` / `radius`, already computed) are outside the
camera's frustum, for the camera view and the refraction view; the sun's shadow pass keeps its
own casters. With culling, Coin Rush can split its scenery into regions again (tried, see
`environment.md`): from a corridor most of them are off screen or behind the camera. Rails could be culled per edge the same way
(`rails/render` meshes per edge or per region instead of one network mesh).

## C. Fewer triangles in grooved rails

170k triangles for a 54 x 54 m maze. Straight edges already sample every 1 m (`kMaxStep`), so
most of it is curves (every corner of the maze is a 4 m radius curve) and the junction / corner
patches (Clipper2 + earcut). Ideas: sample curves by angle (a ring every ~6-8 degrees) instead of
the bake's dense samples; on Medium / Low profiles skip the foot faces and merge coplanar
patch triangles; a `RailNetwork` "detail" field or a quality-profile `rail_detail`. Phones feel
this most (vertex work), and it also costs memory.

## D. Frame timing on screen

The FPS counter shows only fps. A dev overlay (or editor Stats window) with CPU ms and GPU ms
per pass (Vulkan timestamp queries: shadows, opaque, outlines, transparent, post, UI) would let
anyone see on a real PC or phone what costs the frame, instead of guessing offscreen. While at
it: show the frame time in ms next to fps, so vsync halving (144 -> 72) reads as "7.2 ms" and
not as "half as fast".

## Optional

- A quality setting (or editor View toggle) for the present mode: FIFO (vsync, phones) or
  mailbox / immediate on desktop for measuring.
- A depth pre-pass option for scenes with expensive surfaces and overdraw (High only), if the
  timings from D show overdraw is still large after B.

## E. Measure from the follow camera (added Nov 29 2026)

`rt render --game` and `rt perf` draw the scene's `Camera` entity even with `--play`, so a game
whose play view is the robots' follow camera can only budget its menu view (Coin Rush: the
top-down camera over the whole maze). Ask: when the robots module's follow camera is active
after `--play`, `--game` uses it (or a `--camera follow` flag), so `rt perf --play 3 --request
play@0.5` checks the view players actually see.
