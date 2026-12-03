# Milestone 8: Sandbox feel and the spaceship look (plan)

Vlad, Dec 3 2026: the engine got many new parts (M27 to M35). Make Coin Rush **feel** like the
engine's Sandbox scene (robot behaviour, sounds, effects, particles, camera, UI, materials) and
**look** like the approved concept C "Simple deck" (dark ship corridor, ceiling strips and
platforms in the round colour: yellow, green, blue, red, violet). **The gameplay does not
change**: same maze, rules, speeds, hunter brains, scoring, rounds and run flow. Everything here
is presentation: content files, client-side effects, sounds, camera shots, UI.

Vlad OKed the plan on Dec 3 2026 (defaults in section 6 kept). State per step in the table; each step is its own PR, merged when the
`windows` check is green. Engine at commit `214723b` (Dec 3 2026).

## 1. What changed in the engine (since Coin Rush last caught up, Dec 1 2026)

| Engine milestone | What's new that Coin Rush can use |
|---|---|
| **M27 materials** | `mask_map` (occlusion / roughness / metal / glow per pixel), `glow` + `glow_color` on toon / lit, `uv_scroll`, `spin` / `bob` / `sway` in a material, `MaterialEffect` (tint, flash, dissolve) driven by game code, `Robot.hit_flash` (robots flash white on contact), particle textures and flipbooks, ASTC 6x6 phone textures |
| **M28 game UI** | Game fonts (`content/fonts/`), text stroke / shadow / glow / gradient, `tabular-nums`, background gradients and shadows, `enter` / `exit` and spring transitions, `keyframes`, widgets `Toggle`, `Slider`, `Dialog`, `Badge`, `toast()`, button sounds + haptics through `theme.json` `feedback`, Android Back, safe areas per device |
| **M29 audio** | Robot sounds on the prefab (`motor_sound` with pitch by speed, `launch`, `brake`, `junction` clack, `turn`), music with intro + loop, stingers, `duck_music`, mixer snapshots (pause = muffled), several takes per sound, player volume settings, OGG phone copies, voice budget |
| **M30 rails and robots** | `RailMarker` (pickups, zones with their own effect and sound), `Robot.model` (own robot models), `Robot.camera` documents, camera zones, rail UVs and a material per rail |
| **M31 animation** | Smoother clips with eased keys and clip-event sounds, eyes that blink and look ahead, arms on springs, squash and stretch, `hit_front` / `hit_back` on contacts, `victory` / `wave` / `spin` triggers |
| **M32 touch** | Swipe feedback in the HUD (`SwipeIndicator`), vibration on swipes and contacts, player sensitivity / vibration settings, arrow keys and controllers |
| **M33 effects** | Robot effects on the prefab (`launch_effect`, `brake_effect`, `junction_effect`, `turn_effect`, `corner_effect`), effect timelines with sounds, shakes, light flashes and decals, richer particles (gradients, noise, floor bounce, trails, mesh debris, heat haze), effect level of detail and priorities, cheaper instanced particles |
| **M34 camera** | Camera shots from game code (`robots::show_intro` fly-over, `show_tag_punch`, `show_win` orbit, fixed shots), shake that respects a player setting, contact kick, speed FOV, framing box (robot always in view), fade of what hides the robot, `runtime::game_camera()` |
| **M35 editor** | Problems window with phone budgets, Wi-Fi Build and run, live phone preview, multi-select / align, autosave (makes steps 8 and 9 faster for Vlad) |

## 2. What the Sandbox scene does that Coin Rush doesn't

The Sandbox's feel comes almost entirely from **content wired to engine features**, not from game
code, so most of it can be copied and recoloured.

| Sandbox (`samples/sandbox/content/`) | Coin Rush today |
|---|---|
| Olly prefab with 5 robot sounds and 5 robot effects (`prefabs/olly.prefab.json`) | `prefabs/robot.prefab.json`: no sounds, no effects |
| Olly materials with `outline` 2 px and `rim_light` 0.6 (read at a glance) | Same materials without outline / rim |
| Current anim graph and clips (eyes joint, eased keys, clip sounds) | Copies from Nov 25 (no eyes in the graph, old clips) |
| Music with intro + loop, win stinger, pause snapshot that muffles the mix | No music; one pickup "blip" |
| Pickup effect with a light flash; tag hit with ring, sparks, flash, scorch decal, shake | Platform light-up effect (ring, sparks, light) and the blip; nothing on a catch or a round clear |
| Camera dialog: fly-over, win orbit, punch-in, shake setting | Default follow camera only; hunter badges assume its default pose |
| UI with `theme.json` click sound + haptics, `SwipeIndicator`, Dialog / Slider / Toggle settings | Navy-glass UI (Dec 2), no button sounds, no settings |
| Showcase: mask-map glow tiles, decals, steam flipbook, glow panels | Plain toon panels, glow only on strips and platforms |
| `quality.json` with voices, particle LOD, distortion, governor | Older profile fields |

## 3. The reference (concept C) vs the level now

Already there: dark grey panels, steel frames, orange rails, hazard rings at junctions,
ceiling strips in the round colour, glowing platforms along the rail, fog into darkness.
Still different:

- The **lamp light** in the concept takes the round colour (walls tinted green, red...). The
  baked lamps are white: waits for engine request #18 (tinted baked light groups, still open).
- **Glow details**: the concept's door consoles, wall stripes and platform dots glow and bloom;
  ours are mostly plain. M27 mask maps + `glow` do this cheaply.
- **Grime and wear**: subtle dirt / scorch decals and hazard stickers near junctions and doors.
- **Life**: the concept is still, but a game needs a little motion: vent steam, a flicker on
  one broken lamp, a hum. Kept rare and cheap (priority 0 effects are free when far).

## 4. Steps

Each step names what Vlad looks at. Sounds are shown on a page with players (the app can't play
.wav files); looks as screenshots from `rt render`.

| # | Step | What changes | Vlad checks |
|---|---|---|---|
| **S0** (done, PR #53) | Catch up with the engine | Copy the current Olly anim graph + clips from the Sandbox; new `quality.json` fields (`max_voices`, `particle_lod_distance`, `distortion` off on Low / Medium, `max_anisotropy`, `max_texture_size`, `governor`); `rt validate` clean; Vlad pulls the engine, opens Coin Rush, re-bakes | Game runs as before; robots blink and swing their arms |
| **S1** (done, PR #54) | Robot look and reactions | Olly materials get `outline` + `rim_light` like the Sandbox (hunters keep their colours); `hit_flash` on; a catch plays `hit_back` on the player; `victory` on a full clear (already) | Screenshot of player + hunters |
| **S2** (done, PR #55) | Robot sounds | Motor hum (pitch by speed), launch, brake, junction clack, U-turn swish: a sci-fi electric set made by `tools/robot_sounds.py` (start from the Sandbox's). Hunters get their own quieter, lower motor so you **hear one coming** (presentation only) | Sound page with players, then in the editor |
| **S3** (done, PR #56) | Robot effects | `launch_effect` (vent puff), `brake_effect` (sparks), `junction_effect` (small spark on the groove), `turn_effect`, `corner_effect` (wheel sparks in hard curves), recoloured for the ship (orange / white sparks, grey puffs); priorities and caps from the Sandbox | Short GIF or frames from `rt render --play` |
| **S4** (done, PR #57 (no platform ripple; win orbit 1.6 m)) | Moments: platform, round clear, caught, win | Platform: light flash + `MaterialEffect` flash on the plate, blip stays. Round clear: a ripple of all platforms in the new colour, a stinger, a small shake. Caught: `tag_hit`-style ring + sparks + red flash, `show_tag_punch`, a stinger. Win: `show_win` orbit + violet confetti burst. The results screen keeps its timing (asked below) | Frames of each moment |
| **S5** (done, PR #58 (no fly-over: the level has a ceiling)) | Camera | A `content/robots/coin_rush.camera.json` (start from the defaults; tune distance / look-ahead for the corridors, `speed_fov`, `contact_kick`); `robots::show_intro` fly-over during the 3-2-1 countdown (same length); hunter badges switch from the hard-coded camera pose to `runtime::game_camera()` so they stay right with framing and speed FOV; HUD tells the camera its edges (`setCameraFrame`) | Driving screenshots on a phone shape, badges still on the hunters |
| **S6** (done, PR #59) | Music and mix | Menu / run music (dark synth intro + loop), stingers (round clear, caught, win) with `duck_music`, pause snapshot (muffled), `content/settings/audio.mixer.json` | Music page with players |
| **S7** (done, PR #60 (round banner instead of a toast)) | UI polish (M28) | A game font (OFL, e.g. Rajdhani or Exo 2) in `content/fonts/`, stroke / glow on the score and round chip, `tabular-nums`, enter / exit + spring motion on screens and buttons, `theme.json` click sound + haptics, `SwipeIndicator` in the HUD, a `toast` for "Round 2: green", settings in the pause screen (music / sound volume, vibration, camera shake). Same navy-glass style | UI preview shots (harness) |
| **S8** (PR #61 (orange glow, 6 vents, hum; mask maps / decals left for a look check)) | Materials toward the reference | Mask-map glow for door consoles, wall stripes and hazard rings (bloom on Medium / High); a few decals (dirt, scorch, hazard stickers); 4 to 6 vent steam spots (flipbook, priority 0) and a ship hum `AudioSource`; one flickering lamp at most. Lamp tint per round stays on #18 | Screenshots per round colour next to the concept |
| **S9** (waits for Vlad's phone) | Phone check | `rt validate` audio / texture budgets, CI `rt perf` per profile, Vlad's phone via Wi-Fi Build and run (overlay: particles, effects, audio lines). Cut whatever costs too much (the perf work is paused, so this milestone must not make it worse) | fps with 4 hunters same as before |
| **S10** (done, `docs/feel.md`) | Docs | `docs/environment.md`, `docs/run-flow.md`, a new `docs/feel.md` (sounds, effects, camera), CLAUDE.md milestones | |

Order: S0 first (everything builds on it). S1 to S3 make the biggest "Sandbox feel" jump for the
least work; S4 to S7 next; S8 last because it competes with the frame budget.

## 5. Engine requests

No new engine request is needed: every step uses engine features that are already done. Open
ones that touch this milestone:

- **#18 tinted baked light groups**: the only part of the reference we can't reach; the lamps
  stay white until it lands.
- **#17 performance** (perf zone, fog culling, colour-only instancing): helps S8 / S9 headroom.

## 6. Open questions (defaults used unless Vlad says otherwise)

1. **Moments vs timing**: a catch / win currently shows the results at once. Default: keep the
   game's timing; the results panel slides in over the camera shot (UI only). Alternative: the
   UI waits about 1 s before showing results (the run is already over, rules unchanged).
2. **Music**: placeholder tracks generated by script, replaced when Vlad has real music.
3. **Hunters**: keep the coloured Olly look (default), or later give them their own model with
   `Robot.model` (art work, not in this milestone).
