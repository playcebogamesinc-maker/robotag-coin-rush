# Feel: sounds, effects, camera, UI motion

What makes Coin Rush feel like the engine's Sandbox scene (milestone 8, `docs/polish-plan.md`,
Dec 3 2026). All of it is presentation: none of it changes the rules, speeds or timing.

## Robots

| What | Where | Notes |
|---|---|---|
| Look | `materials/olly_*.material.json`, `bot_orange` | Outline 2 px and rim light 0.6 like the Sandbox's Olly; the bot (`prefabs/bot.prefab.json`) is the same robot with an orange accent |
| Animation | `robots/olly.animgraph.json`, `robots/anims/*.clip.json` | The Sandbox's current graph and clips (eyes, eased keys). Contacts flash the robots white and play `hit_front` / `hit_back` by themselves (engine); a full clear plays `victory` (`coin_rush.cpp`) |
| Sounds | `prefabs/robot.prefab.json`, `sounds/robot/` from `tools/robot_sounds.py` | Motor loop (pitch by speed), launch, brake, junction clack, U-turn; you and the bot use the same set. `bump` for contacts (Moments) |
| Effects | `prefabs/robot.prefab.json`, `fx/launch_puff`, `turn_dust`, `brake_sparks`, `junction_spark`, `wheel_sparks` | The Sandbox's robot effects; dust is a cool grey vent puff. Corner sparks only above 12 m/s² sideways (full-speed turns through the 2 m junction curves) |

## Moments

The race's moments (M1 "Playtest and race feel", Dec 13 2026). Sound preview page:
https://claude.ai/artifact/EqyKfeZnSZ4Bs3Q3i1Mv5v

| Moment | Effect | Sound / music (`content/ui/audio.tsx`) | HUD |
|---|---|---|---|
| You take a coin | `platform_yellow` burst | `coin_pickup_<1-8>`: coins within 0.6 s of each other climb a major scale up to an octave, a pause starts again (`tools/coin_sound.py`) | |
| The bot takes a coin | the same burst tinted orange | `coin_pickup_bot`: lower, softer, 3D from where it is | |
| You and the bot bump | `tag_hit` (the engine plays it on every contact): warm sparks, a dust puff, a small shake; no red, no flash (`tools/moment_fx.py`) | `sounds/robot/bump` (knock, clank, scrape; `tools/robot_sounds.py`) | |
| Final stretch (20 coins left) | | `final_stretch` stinger (riser + arpeggio), then the music crossfades to `final` (124 BPM, sixteenth hats, claps); the next race goes back to `run` | callout "FINAL 20 COINS", the coins-left count turns white and pulses |
| The lead changes hands | | `lead_you` (two notes up) / `lead_bot` (two notes down); not in the first 3 s, at most one every 2.5 s | callout "YOU TAKE THE LEAD" in blue / "BOT TAKES THE LEAD" in orange, 1.7 s |
| You win | `win_burst` over you, the winner's victory spin under a 1.6 m orbit | `win` stinger | results |
| You lose | `race_lost`: the picture drains of colour and darkens at the edges for 1.6 s while the camera circles the bot | `lose` stinger (a slow falling line) | results |

The game sends `final`, `lead`, `lead_cues` (a counter: the UI plays one stinger per new cue)
and `callout` in the `run` model (`race_moments()` in `coin_rush.cpp`). The results card shows
at once (Vlad, Dec 3 2026), over a lighter backdrop so the shot stays visible. A new race or
the menu goes back to the follow camera (`robots::show_follow`). The chase game's `caught` and
`round_clear` stingers and the `round_*` effects are no longer played.

## Camera

- `content/robots/coin_rush.camera.json` (the player robot's `Robot.camera`): the engine
  defaults written out; tune it live in the editor's Camera inspector.
- The HUD tells the camera what it covers (`setCameraFrame({ top: 0.15, bottom: 0.05 })` in
  `content/ui/main.tsx`), so the robot stays in the rest of the screen.
- The bot's badge projects through `runtime::game_camera()` and sends its field of view
  (model `hunter_marks`, name kept from the chase game: `fov`), so framing, speed FOV and the
  tall-phone FOV don't shift it (`docs/markers.md`).
- The camera keeps its place behind you: the engine's tunnel camera only moves in under a roof
  of 5 m or more, and the level has none (the deck is built in short pieces); a prop between the
  camera and you fades in a dither (`docs/environment.md` "Room for the camera", Dec 13 2026).
- The menu (Dec 3 2026, `docs/run-flow.md`): the follow camera behind a hidden menu bot
  (`prefabs/menu_bot.prefab.json`, 7 m/s, calm camera `robots/menu.camera.json`, random exits); on tap your robot starts behind the
  camera and drives off, the bot goes, and the view blends back behind you in 0.5 s. The engine's `show_intro` fly-over isn't used: it comes down from above the railway,
  and fades through the raised track.

## Music and mix

`tools/music.py` (placeholders until real music, M4): `music/run.sound.json` = `run_intro` +
`run_loop` (dark synth, A minor, 100 BPM, 19.2 s), `music/final.sound.json` = `final_loop` (the
same chords at 124 BPM for the final stretch), stingers `final_stretch`, `win`, `lose` (with
`duck_music`) and `lead_you`, `lead_bot`. `content/ui/audio.tsx` starts the music and plays the stingers from the `run`
model; while paused the mix is muffled (`settings/audio.mixer.json` snapshot `pause`). The ship's
hum is gone with the spaceship (Dec 8 2026). Real music (and a brighter synthwave mix for the
retro valley) is roadmap M4.

## UI

`content/ui/style.tsx` (Vlad, Dec 3 2026: modern, minimal; the race colours Dec 8): smoked dark
glass with a faint white hairline, white text, a white pill for the main button; the only
colours are yours (`kYouColor` blue) and the bot's (`kBotColor` orange). Display face Rajdhani
(`content/fonts/`, SIL OFL) for numbers and buttons, Inter capitals for labels, spring presses,
cards that slide in, a console tick + haptic on every press (`pressFeedback`,
`tools/ui_sounds.py`). HUD (`content/ui/hud.tsx`): the race panel top left (YOU n · m BOT, the
race bar, coins left; pulsing in the final stretch), the next-turn arrow top centre
(navigation-style, 60 % opaque, `tools/hud_icons.py`), the game's callouts under it, pause top
right; the bot's badge on the screen edge when it is off screen. The menu: your wins in a row
(top left) and a breathing "TAP TO PLAY". Pause: the race so far, Resume / Restart / Menu, the
settings (music and effects volume, camera shake, vibration; saved on the phone by the engine)
folded under "Settings". Results: win or lose, the coins, wins in a row and the best.
`content/ui/theme.json` gives engine widgets the same colours, font and press feedback.

## Level

The retro arcade valley (Dec 8 2026, Vlad's synthwave refs): neon-edged track on pillars,
purple rocks, palms, arcade props, the striped sun. See `docs/environment.md`.

## Budgets

Effects follow the Sandbox's priorities: gameplay moments 2-3, robot effects 1, junction spark 0 (dropped first, thin far away). `content/settings/quality.json` has the engine's
voice, particle and overdraw budgets and the heat governor. Check on the phone: perf overlay
lines "particles / effects / overdraw" and "audio".
