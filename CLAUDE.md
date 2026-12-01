# CLAUDE.md

Coin Rush is a Robotag game (game id `coin_rush`): a single-player, offline Pac-Man on
RoboTag's rails. It is its own product in its own repo (`robotag-coin-rush`), cloned into the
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
- The design: **new direction (Nov 30 2026): the expedition prototype, `docs/expedition.md`** (milestones E0-E6); the old coin chase: `docs/gameplay.md`; the maze: `docs/maze.md`. Units are metres.

## Layout

- `coin_rush.rtproject`: name, start scene, `"game": "coin_rush"`, app id `com.playcebo.coinrush`, launcher icon `content/app/icon.png`.
- `content/`: scenes, materials, robots, settings, `ui/` (paths in documents are relative to it).
- `content/scenes/main.scene.json` + layer files `main.<maze|scenery|lights|robots|artifacts|expeditions>.layer.json`;
  `content/prefabs/`: robot, hunter, torch / fire-bowl lights (`docs/scene.md`).
  Python tools read the scene with its layers via `tools/scene_file.py`.
- `content/settings/quality.json`: quality profiles and perf budgets (`rt perf`, CI).
- `code/`: the game's C++ (`rt_add_game(coin_rush ...)`), built with the engine; tests run in
  ctest (`-L game:coin_rush`).
- `code/core/coin_rush.cpp`: the `Run` system: the expedition run (menu, countdown, play, pause, results; exits = escape, caught = lost; no coins since E3), the `run` UI model and requests (`docs/run-flow.md`).
- `code/core/hunters.hpp`: the hunters' names, release, scatter / chase, catches;
  `code/core/chase.hpp`: their brains: rail routes, the player's likely route, roles (chaser,
  ambusher, cutter, guard), cunning (`docs/hunters.md`).
- `schemas/coin_rush.schema`: the game's components (`MazeSpot`: hunter homes, entrance, exits, pedestals; `Expedition`: one expedition's hunters and timing).
- `code/core/markers.hpp`: the hunter markers' maths: rail distances, walls hiding hunters, directions, danger (`docs/markers.md`); badges in `content/ui/markers.tsx`.
- `tools/hud_icons.py`: the HUD's next-turn arrows and the hunter badges' pointers, head, dashed rim, glow -> `content/ui/icons/*.png`.
- `tools/maze_layout.py`: the expedition labyrinth (nodes, branches, homes) -> rail + scene commands and the wall / floor meshes `content/models/maze/*.glb` (`docs/maze.md`).
- `code/core/artifacts.hpp`: the artifact table (names, rarity, points, fakes) and the pedestal rules (stop, Take, Swap, places kept between runs, fakes revealed) (`docs/artifacts.md`); wired in `coin_rush.cpp`, HUD slot and Take panel in `content/ui/hud.tsx`.
- `tools/artifacts.py`: the artifact models, pedestals, rarity glows (LightShaft) and HUD icons, on the maze's pedestal alcoves; run it after `environment.py` -> `content/models/artifacts/*.glb`, `content/ui/icons/artifact_*.png`, rt commands (layer `artifacts`).
- `code/core/expeditions.hpp`: the expeditions (`Expedition` components in the scene layer `expeditions`: which hunters run, speed, release, scatter), read at run start (`docs/expedition.md` "Expeditions").
- `code/core/collection.hpp`: the collection (recovered artifacts, rarity points, Location 2 unlock at 4, saved text form); expedition select and collection screen in `content/ui/screens.tsx` (`docs/expedition.md` "Collection").
- `code/core/maze.hpp`: the maze's places (entrance, exits, pedestals, homes) and rules (`check_maze`, `entrance_start`).
- `tools/environment.py`: the level look (Egyptian tunnels from basic shapes, built on the labyrinth from `maze_layout.py`; run it after it) -> `content/models/env/*.glb`, materials + rt commands (`docs/environment.md`).
- `tools/textures.py`: the stone textures + normal maps -> `content/textures/env/*.png`.
- `tools/coin_sound.py`: the "blip" sound (several recipes, `CHOSEN`) -> `content/sounds/coin.wav`; played by `content/fx/coin_pickup.fx.json` on Take (`docs/artifacts.md`; it was the coins' pickup sound).

## Milestones

| # | Milestone | State |
|---|---|---|
| 1 | Project setup: project, test track, player robot, first system (`run` model -> score HUD), test | done |
| 2 | The maze: the real rail labyrinth (loops, 12 / 18 / 24 m corridors, corner homes, central spawns) | done: `docs/maze.md`, `tools/maze_layout.py`, `MazeSpot`, `code/core/maze.hpp` (random spawn: `robots::place_robot` exists now, wired with the run flow in M5) |
| 3 | Coins and score: coins along rails, pickup, 5 levels with doubling value and colours | done, then removed in E3 (Vlad, Dec 1 2026: no coins in the expedition) |
| 4 | Hunters: Blinky, Pinky, Inky, Clyde | done: `docs/hunters.md`, brains in `code/core/hunters.hpp`, driven with the engine's `set_driver` / `set_held` / `set_top_speed`, contact group "hunters", a catch ends the run |
| 5 | Run flow and HUD: start screen, countdown, pause, results, best score, premove arrow | done: `docs/run-flow.md`, `Run` phases in `code/core/coin_rush.cpp`, screens in `content/ui/` (`hud.tsx`, `screens.tsx`), random spawn with `place_robot`; best score saved across launches waits for engine request #6 (`docs/engine-requests/save-data.md`) |
| 6 | Hold-to-view map, then hunter markers | the map (and a minimap) failed playtests (Nov 30 2026) and is gone; replaced by hunter badges on the screen edges / over the robots, `docs/markers.md`; no engine change |
| 6b | Level look: Egyptian pyramid tunnels from basic shapes (static environment only) | done: `docs/environment.md`, `tools/environment.py`, `tools/textures.py`; grooved rails (engine #11), stone textures, 128 baked torch lamps, fog, corner darkening; scenery UV-mapped (not triplanar) for speed, far coins not drawn (Nov 29 2026); torch haze ready but off, flicker doesn't fit 128 baked lamps |
| 6c | Engine M23 / M24: layers, prefabs, perf budgets | done (Nov 29 2026): `docs/scene.md`, `tools/scene_layers.py` |
| 7 | Playtest and tune on a phone | replaced by the expedition prototype (E0-E6, `docs/expedition.md`) |

Expedition prototype 0.1 (Nov 30 2026): milestones and state in `docs/expedition.md` (E0 rules, E1 labyrinth with dead ends done: `docs/maze.md`; E2 artifacts done: `docs/artifacts.md`; E3 escape done, coins removed: `docs/run-flow.md`; E4 enemies per expedition done: `docs/expedition.md` "Expeditions"; E5 collection, expedition select, Location 2 done in game code: `docs/expedition.md` "Collection", saving waits for engine request #6; E6 phone playtest next, needs engine request #14).

Performance milestone (Dec 1 2026): analysis and steps P0-P6 in `docs/perf-plan.md` (the drop with 4 hunters: badges in the UI script, hunter draws, brains every tick); waits for Vlad's OK.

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
