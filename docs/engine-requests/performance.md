# Engine request #12: draw less, and show where the frame goes

Requested Nov 29 2026. All general engine features (any game with a big level gains), nothing
Coin Rush specific.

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
cheap material, and the scenery is split into 3 x 3 regions so nearer regions draw first. Frame
time: High -28%, Medium -25%, Low -38%. What is left needs the engine:

## A. Frustum culling of draws (most important)

`SceneRenderer::draw` draws every item every frame, on screen or not (no culling yet). Skip draw
items whose world bounds (`DrawItem::center` / `radius`, already computed) are outside the
camera's frustum, for the camera view and the refraction view; the sun's shadow pass keeps its
own casters. Coin Rush's scenery is now 36 region meshes (9 per kind): from a corridor most of
them are off screen or behind the camera. Rails could be culled per edge the same way
(`rails/render` meshes per edge or per region instead of one network mesh).

## B. Fewer triangles in grooved rails

170k triangles for a 54 x 54 m maze. Straight edges already sample every 1 m (`kMaxStep`), so
most of it is curves (every corner of the maze is a 4 m radius curve) and the junction / corner
patches (Clipper2 + earcut). Ideas: sample curves by angle (a ring every ~6-8 degrees) instead of
the bake's dense samples; on Medium / Low profiles skip the foot faces and merge coplanar
patch triangles; a `RailNetwork` "detail" field or a quality-profile `rail_detail`. Phones feel
this most (vertex work), and it also costs memory.

## C. Frame timing on screen

The FPS counter shows only fps. A dev overlay (or editor Stats window) with CPU ms and GPU ms
per pass (Vulkan timestamp queries: shadows, opaque, outlines, transparent, post, UI) would let
anyone see on a real PC or phone what costs the frame, instead of guessing offscreen. While at
it: show the frame time in ms next to fps, so vsync halving (144 -> 72) reads as "7.2 ms" and
not as "half as fast".

## Optional

- A quality setting (or editor View toggle) for the present mode: FIFO (vsync, phones) or
  mailbox / immediate on desktop for measuring.
- A depth pre-pass option for scenes with expensive surfaces and overdraw (High only), if the
  timings from C show overdraw is still large after A.
