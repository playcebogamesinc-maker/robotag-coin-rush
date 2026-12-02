# Run flow and HUD (milestone 5)

How a Coin Rush run starts, pauses and ends. Design: `gameplay.md` ("Core loop", "Run flow",
"HUD and hunter markers"). Code: the `Run` system in `code/core/coin_rush.cpp`; screens in
`content/ui/` (`main.tsx`, `hud.tsx`, `screens.tsx`).

## Phases

| Phase | What you see | Robots | Leaves by |
|---|---|---|---|
| `menu` | Start screen: title, one-line rules, best score (once there is one), **Play** | all held | Play |
| `countdown` | Dark overlay with 3, 2, 1 (one second each) | all held; the player is already on its spawn | after 3 s -> `playing` |
| `playing` | HUD: round chip with the platforms bar (top left), score + pause (top right), next-turn plate under them | player drives, hunters released on their timers | Pause, a catch, the last platform of round 5 |
| `paused` | Pause menu: **Resume**, **Restart**, **Menu**; coins stop turning | all held | Resume (player and released hunters go again), Restart (= Play), Menu |
| `over` | Results: **Caught!** (by who) or **Cleared!**, score, best or **New best!**, **Play Again**, **Menu** | all held (Cleared! plays the victory pose) | Play Again, Menu |

Play / Play Again / Restart all start a fresh run: board back to level 1 (yellow, 1 point),
score 0, hunters parked at home with their release clock at zero, the player parked on a random
spawn (one of the maze's central `MazeSpot` spawns, facing a random way), then the countdown.
A caught player is never revived: Over only leaves through a new run or the menu.

Desktop shortcuts (editor Play, `robotag_player`): **Space** / **Enter** = Play (Again),
**Escape** / **P** = pause / resume.

## Random spawn

`pick_spawn(maze, seed)` (`maze.hpp`) picks the node; the entry port (which way the robot
faces) comes from the same seed. The seed is the number of ticks since the session started
plus the run count, so it changes from run to run (it depends on how long you sat on a screen)
but stays deterministic for the same inputs (no wall clock, `engine-api-for-games` rules). The
robot is placed with the engine's `robots::place_robot` when the countdown starts, so you see
where you are during 3-2-1.

## The look

`content/ui/style.tsx` (Vlad, Dec 2 2026, from the spaceship games' UI he showed): navy glass
panels with a thin amber rim, an orange kicker in capitals over a bold white title, numbered stat
rows, an orange main button and navy buttons with an amber rim, key chips (`Esc` on Resume).
The round colours (`kRoundColors`) match the platforms. The HUD: round chip (round N / 5, five
colour bars, this round's platforms lit) top left, score chip and pause top right, next-turn
panel under them. No coins anywhere: the game's goal is lighting the platforms.

## The "run" model

The UI reads one model, `run` (C++ -> TSX), and sends four requests back.

| Field | Meaning |
|---|---|
| `score`, `level`, `coins_left`, `won`, `caught`, `caught_by`, `hunters` | as in milestones 3-4 |
| `phase` | `menu`, `countdown`, `playing`, `paused`, `over` |
| `countdown` | 3, 2, 1 in the countdown, else 0 |
| `best`, `new_best` | best score so far; this run beat it |
| `plan` | the queued premove (`up`, `left`, `right`, `down`, or empty): the HUD arrow |
| `spawn` | the node this run started on |
| `platforms` | platforms in the maze (`coins_left` of them are still dark this round): the HUD's round bar |

Requests: `play` (menu, results, pause menu), `pause` (playing), `resume` (paused), `menu`
(results, pause menu). Anything else, or a request in the wrong phase, is ignored.

## Not yet

- **Best score is not saved on the phone.** It is kept while the app runs (Play Again, the
  editor's Play / Stop), and resets when the app closes. Saving it needs the engine's save data:
  engine request #6, `engine-requests/save-data.md`.
- **Auto-pause when the app goes to the background** needs a signal from the engine (same
  request, part B).
- "Back to Menu" goes to the start screen; the real main menu with the Events tab belongs to the
  full Robotag app later.
- The next-turn arrow is one of four images (`content/ui/icons/turn_*.png`) that changes with the plan; the rotating animation is polish.

Crash reports (engine): the run leaves breadcrumbs (run started at which spawn, each level,
caught by whom / cleared) and the `level` context, so a crash issue says what the player was
doing (`crash::breadcrumb` / `set_context` in `coin_rush.cpp`; never every tick). Issues go to
the engine repo until engine request #13 routes `coin_rush` here.
