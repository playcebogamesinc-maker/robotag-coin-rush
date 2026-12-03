# Feel: sounds, effects, camera, UI motion

What makes Coin Rush feel like the engine's Sandbox scene (milestone 8, `docs/polish-plan.md`,
Dec 3 2026). All of it is presentation: none of it changes the rules, speeds or timing.

## Robots

| What | Where | Notes |
|---|---|---|
| Look | `materials/olly_*.material.json`, `hunter_*` | Outline 2 px and rim light 0.6 like the Sandbox's Olly; hunters keep their coloured 3 px outlines |
| Animation | `robots/olly.animgraph.json`, `robots/anims/*.clip.json` | The Sandbox's current graph and clips (eyes, eased keys). Contacts flash the robots white and play `hit_front` / `hit_back` by themselves (engine); a full clear plays `victory` (`coin_rush.cpp`) |
| Sounds | `prefabs/robot.prefab.json`, `sounds/robot/` from `tools/robot_sounds.py` | Player: motor loop (pitch by speed), launch, brake, junction clack, U-turn. Hunters (`prefabs/hunter.prefab.json`): only a lower, wobbling motor, heard from 18 m, so you hear one coming |
| Effects | `prefabs/robot.prefab.json`, `fx/launch_puff`, `turn_dust`, `brake_sparks`, `junction_spark`, `wheel_sparks` | The Sandbox's robot effects; dust is a cool grey vent puff. Corner sparks only above 12 m/s² sideways (full-speed turns through the 2 m junction curves) |

## Moments

| Moment | Effect (`tools/moment_fx.py`) | Camera | Music (`content/ui/audio.tsx`) |
|---|---|---|---|
| Platform lit | `platform_<colour>` + blip (as before) | | |
| Round cleared | `round_<next colour>` on the player: 7 m floor ring, sparks, light, tinted flash, nudge | | `round_clear` stinger |
| Caught | `tag_hit` (the engine plays it on every robot contact; in Coin Rush that's only a catch): red ring, sparks, red light, red flash, shake | `robots::show_tag_punch(0.6)` | `caught` stinger |
| Cleared all five | `win_burst`: three violet / gold bursts with trails | A tight orbit (1.6 m: our corridors are 4 m wide; the engine's `show_win` uses 4 m) | `win` stinger |

The results card shows at once (Vlad, Dec 3 2026), over a lighter backdrop so the shot stays
visible. A new run or the menu goes back to the follow camera (`robots::show_follow`).

## Camera

- `content/robots/coin_rush.camera.json` (the player robot's `Robot.camera`): the engine
  defaults written out; tune it live in the editor's Camera inspector.
- The HUD tells the camera what it covers (`setCameraFrame({ top: 0.15, bottom: 0.05 })` in
  `content/ui/main.tsx`), so the robot stays in the rest of the screen.
- The hunter badges project through `runtime::game_camera()` and send its field of view
  (`hunter_marks.fov`), so framing, speed FOV and the tall-phone FOV don't shift them
  (`docs/markers.md`).
- The menu and the intro (Dec 3 2026, `docs/run-flow.md`): the menu's camera is the scene's
  `Main Camera` (a Fixed shot) riding an invisible rider on the rails at eye height (1.55 m,
  3.5 m/s, random exits), so it stays inside the corridors under the ceiling. On tap your robot
  drives after it and under it, and `robots::show_follow(1.2)` blends back into the follow
  camera. The engine's `show_intro` fly-over isn't used: it comes down from above the railway,
  and the level has a ceiling.

## Music and mix

`tools/music.py` (placeholders until real music): `music/run.sound.json` = `run_intro` +
`run_loop` (dark synth, A minor, 100 BPM, 19.2 s), stingers `round_clear`, `caught`, `win` with
`duck_music`. `content/ui/audio.tsx` starts the music and plays the stingers from the `run`
model; while paused the mix is muffled (`settings/audio.mixer.json` snapshot `pause`). The ship
hums quietly everywhere (`tools/ambience.py`, AudioSource on Atmosphere).

## UI

`content/ui/style.tsx` (Vlad, Dec 3 2026: modern, minimal, no orange): smoked dark glass with
a faint white hairline, white text, a white pill for the main button, and the only colour is
the current round's (the platforms' and ceiling strips' colour). Display face Rajdhani
(`content/fonts/`, SIL OFL) for numbers and buttons, Inter capitals for labels, spring
presses, cards that slide in, a console tick + haptic on every press (`pressFeedback`,
`tools/ui_sounds.py`). HUD: only the round per cent (top left, the round's colour, glowing),
the next-turn arrow (top centre, navigation-style, 60 % opaque, `tools/hud_icons.py`) and
pause (top right); no swipe indicator, no round banner (the per cent changes colour). The menu:
title, best score and a breathing "Tap to play" pill over the roaming camera. Pause: score,
round dots and per cent, Resume / Restart / Menu, the settings (music and effects volume,
camera shake, vibration; saved on the phone by the engine) folded under "Settings".
`content/ui/theme.json` gives engine widgets the same colours, font and press feedback.

## Level

Orange stripes, console bands and handrails glow (`orange` material `glow` 0.5); six wall vents
breathe steam (`fx/vent_steam`, `Env Vent 1-6` in the scenery layer, `tools/environment.py`).
See `docs/environment.md`.

## Budgets

Effects follow the Sandbox's priorities: gameplay moments 2-3, robot effects 1, junction spark
and vents 0 (dropped first, thin far away). `content/settings/quality.json` has the engine's
voice, particle and overdraw budgets and the heat governor. Check on the phone: perf overlay
lines "particles / effects / overdraw" and "audio".
