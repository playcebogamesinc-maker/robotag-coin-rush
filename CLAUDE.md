# CLAUDE.md

Coin Rush is a Robotag game (game id `coin_rush`): a single-player, offline coin race on
RoboTag's rails, you against one bot (Dec 8 2026; it was a Pac-Man chase before). It is its own product in its own repo (`robotag-coin-rush`), cloned into the
engine checkout at `games/coin-rush/`, so the engine's rules and skills apply: read
`../../AGENTS.md` and use the skills in `../../.claude/skills/`. Start with
`engine-api-for-games` (what game code may use) and `write-game-code` (code, schemas, tests),
then `build-and-test`, `edit-content`, `rail-layout`, `add-ui-screen`.

## Rules

- **Never change the engine from here.** Everything Coin Rush needs lives in this repo. If the
  engine is missing something (the skill marks it "not yet"), write an engine request in
  `docs/engine-requests/` and tell Vlad; he builds it in the engine project.
- **Milestones.** Gameplay first, with simple meshes and no environment art. Polish only after
  the gameplay is confirmed. Status below.
- The design: `docs/gameplay.md`; the maze: `docs/maze.md`. Units are metres.

## Layout

- `coin_rush.rtproject`: name, start scene, `"game": "coin_rush"`, app id `com.playcebo.coinrush`, launcher icon `content/app/icon.png`.
- `content/`: scenes, materials, robots, settings, `ui/` (paths in documents are relative to it).
- `content/scenes/main.scene.json` (camera + the Retro Sunset lighting) + layer files `main.<maze|scenery|robots|coins>.layer.json`;
  `content/prefabs/`: coin, robot, bot, menu bot, platform (unused since Dec 8) (`docs/scene.md`); the engine's style kit is copied into `content/style/` by the tools (not in git).
  Python tools read the scene with its layers via `tools/scene_file.py`.
- `content/settings/quality.json`: quality profiles and perf budgets (`rt perf`, CI).
- `code/`: the game's C++ (`rt_add_game(coin_rush ...)`), built with the engine; tests run in
  ctest (`-L game:coin_rush`).
- `code/core/coins.hpp`: the coins along the rails, which are still out, who wins (`docs/coins.md`).
- `code/core/coin_rush.cpp`: the `Run` system: run flow (menu with the follow camera behind a hidden menu bot, the race, pause, results), you and the bot taking coins, wins in a row (engine save data), the `run` UI model and requests (`docs/run-flow.md`).
- `code/core/bot.hpp`: the bot opponent's brain: coins per rail, look-ahead over the next legs,
  exit choice, its speed share (`docs/gameplay.md` "The bot").
- `schemas/coin_rush.schema`: the game's components (`MazeSpot`: homes (the bot waits at one on the menu), player spawns).
- `code/core/markers.hpp`: the bot marker's maths (names from the hunters): rail distances, walls hiding it, directions (`docs/markers.md`); the badge in `content/ui/markers.tsx`.
- `tools/hud_icons.py`: the HUD's next-turn arrows and the hunter badges' pointers, head, dashed rim, glow -> `content/ui/icons/*.png`.
- `tools/track_layout.py`: the free-flowing track (19 junctions with heights, rails that are straights and steady arcs with rotated knots every 2 m) -> `main.rails.json`, homes and spawns (`docs/maze.md`); `tools/rail_curves.py`: the engine's rail bake in Python, so tools put things exactly on the rails.
- `tools/environment.py`: the level look, the retro arcade valley (Dec 8 2026): neon track deck, pillars, purple rocks, palms, arcade props, the striped sun, props merged per area -> `content/models/retro/*.glb`, the scenery layer, the Retro Sunset lighting (`docs/environment.md`).
- `tools/coin.py`: the coin model + one texture per level -> `content/models/coin/coin.glb`, `content/textures/coin/*.png` (`docs/coins.md`).
- `tools/platform.py`: the platform buttons that replaced the coins Dec 1-8 2026 (option A: TH9-wall stone, gold frame, glow per round) -> `content/models/platform/`, materials, light-up fx, prefab (`docs/platforms.md`).
- `tools/coin_layout.py`: places the coins in the scene (layer `coins`, prefab instances, 159 along the rails, odd = no draw); the game hides taken ones (`docs/coins.md`).
- `tools/robot_sounds.py`, `tools/music.py`, `tools/ui_sounds.py`: robot sounds, music + stingers, the UI tick (`docs/feel.md`).
- `tools/moment_fx.py`: the bump (`tag_hit`), lost-race and win effects (`docs/feel.md` "Moments"); `content/ui/audio.tsx` plays music and stingers (final stretch, lead changes, win, lose) from the run model.
- `tools/menu_bot_model.py`: the no-shadow robot model for hidden robots (a triangle 3 m under the floor) -> `content/robots/menu_bot.gltf` (`docs/run-flow.md`).
- `tools/coin_sound.py`: the coin pickup sound (several recipes, `CHOSEN`) -> `content/sounds/coin.wav`, and the combo documents: `coin_<1-8>.sound.json` + `fx/coin_pickup_<1-8>.fx.json` (a rising scale), `coin_bot` for the bot's coins (`docs/coins.md` "Pickup").

## Milestones

| # | Milestone | State |
|---|---|---|
| 1 | Project setup: project, test track, player robot, first system (`run` model -> score HUD), test | done |
| 2 | The maze: the real rail labyrinth (loops, 12 / 18 / 24 m corridors, corner homes, central spawns) | done: `docs/maze.md`, `MazeSpot` (Dec 8 2026: replaced by the free-flowing track, `tools/track_layout.py`), `code/core/maze.hpp` (random spawn: `robots::place_robot` exists now, wired with the run flow in M5) |
| 3 | Coins and score: coins along rails, pickup, 5 levels with doubling value and colours | done: `docs/coins.md`, `code/core/coins.hpp` (`coin_spots`, `CoinBoard`), coin materials; win after level 5 is only a flag until the run flow (M5) |
| 4 | Hunters: Blinky, Pinky, Inky, Clyde | done: `docs/hunters.md`, brains in `code/core/hunters.hpp`, driven with the engine's `set_driver` / `set_held` / `set_top_speed`, contact group "hunters", a catch ends the run |
| 5 | Run flow and HUD: start screen, countdown, pause, results, best score, premove arrow | done: `docs/run-flow.md`, `Run` phases in `code/core/coin_rush.cpp`, screens in `content/ui/` (`hud.tsx`, `screens.tsx`; style `style.tsx`); Dec 3 2026: modern minimal UI (glass panels, segmented bars, icon-tile cards, key chips; white + the round's colour) and a roaming menu (the follow camera behind a hidden menu bot, `prefabs/menu_bot.prefab.json`) with tap to play instead of the countdown (control at once); lit platforms and the ceiling lamps cast real-time light in the round's colour, random spawn with `place_robot`; best score saved across launches waits for engine request #6 (`docs/engine-requests/save-data.md`) |
| 6 | Hold-to-view map, then hunter markers | the map (and a minimap) failed playtests (Nov 30 2026) and is gone; replaced by hunter badges on the screen edges / over the robots, `docs/markers.md`; no engine change |
| 6b | Level look: Egyptian pyramid tunnels from basic shapes (static environment only); replaced Dec 1 2026 by the spaceship look (6d) | done: `docs/environment.md`, `tools/environment.py`, `tools/textures.py`; grooved rails (engine #11), stone textures, 128 baked torch lamps, fog, corner darkening; scenery UV-mapped (not triplanar) for speed, far coins not drawn (Nov 29 2026); torch haze ready but off, flicker doesn't fit 128 baked lamps |
| 6c | Engine M23 / M24: layers, prefabs, perf budgets | done (Nov 29 2026): `docs/scene.md`, `tools/scene_layers.py` |
| 6d | Level look: dark near-future spaceship interior (Vlad's concept C, Dec 1 2026): panels, steel frames, ceiling lamp strips in the round colour | replaced Dec 8 2026 by the Park circuit (coin race R2), then the retro arcade valley (`docs/environment.md`); in git history |
| 7 | Playtest and tune on a phone | |
| 8 | Sandbox feel and the spaceship look (engine M27-M35): robot sounds and effects, moments, camera shots, music, UI polish, glow materials; no gameplay change | built Dec 3 2026: `docs/polish-plan.md` (S0-S10), `docs/feel.md`; phone check (S9) with Vlad |

**Coin race (Dec 8 2026, Vlad):** coins back, hunters removed, you vs one bot; all coins taken
-> more coins wins. R1 gameplay (built: `docs/gameplay.md`), R2 the Park circuit environment from the engine's
`style/` (concept A, chosen Dec 8), then the retro arcade valley on a free-flowing track with heights (Vlad's refs, Dec 8; `docs/environment.md`, `docs/maze.md`), R3 feel and tuning. Milestones
3, 4 and 6 above describe the earlier chase game.

**Roadmap to a professional demo (Dec 13 2026, Vlad picked M1 first):** M1 playtest and race
feel, M2 onboarding and title, M3 more rival bots and difficulty, M4 music and art, M5 phone
performance, M6 release. M1 built Dec 13 (PRs #76-#79): CI short path back, the bot drives
round a parked player, bot at 88 % of your speed, quick races (~45 s, Vlad), scuffle bumps,
coin combo pitch, final stretch at 20 coins left, lead-change cues, win and lose moments
(`docs/feel.md` "Moments"); waiting for Vlad's playtest (bake, 5 races on PC and phone, fps).

Performance milestone (Dec 1 2026): analysis and steps P0-P6 in `docs/perf-plan.md` (the drop with 4 hunters: badges in the UI script, hunter draws); P0 zones and P1 badges done, phone numbers pending.

The expedition prototype (Nov 30 - Dec 1 2026: labyrinth with dead ends, artifacts, escape, collection) lives on the branch `expedition`; main is the classic coin game (Vlad, Dec 1 2026: publish this first).

## Checks (from the engine root, `cd ../..`)

```
cmake --build --preset linux-debug            # Windows: build.cmd
ctest --test-dir build/linux -C Debug -L game:coin_rush --output-on-failure
build/linux/bin/Debug/rt validate games/coin-rush
build/linux/bin/Debug/rt ui build games/coin-rush --check
build/linux/bin/Debug/rt render games/coin-rush/content/scenes/main.scene.json out.png \
    --game --ui --size 540x1170 --play 2
build/linux/bin/Debug/rt perf games/coin-rush/content/scenes/main.scene.json --play 1
```

## Pull requests and CI

Same flow as the engine (Vlad, Nov 26 2026): work goes to a branch and a PR into `main`; agents
merge their own PRs once CI is green.

- CI: `.github/workflows/build.yml` (from the Hub's template) builds the engine with this game
  in `games/coin-rush/`, runs `ctest -L game:coin_rush`, the UI check and `rt validate`. The
  check is `windows`.
- Where it runs: repository variable `CI_RUNNER` (`github` = GitHub's cloud, free for this
  public repo; `local` / unset = this repo's self-hosted runner on Vlad's PC, set up on the
  Hub's Builds page). Switch it on the Hub's Builds page.
- The workflow needs the repository secret `ENGINE_TOKEN` (fine-grained token, Contents:
  Read-only on `robotag-game-engine`).
- Build and run the checks above locally first, push, open the PR, subscribe to its activity
  and stop (don't poll CI). Fix a CI failure on the same branch. Once the `windows` check is
  green, merge with a merge commit (auto-merge if the repo allows it:
  `gh pr merge <n> --auto --merge`), and tell Vlad.
