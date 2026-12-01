# Run flow and HUD (milestones 5 and E3)

How an expedition run starts, pauses and ends (milestone E3 of [expedition.md](expedition.md);
the old coin chase's flow was milestone 5). Code: the `Run` system in
`code/core/coin_rush.cpp`; screens in `content/ui/` (`main.tsx`, `hud.tsx`, `screens.tsx`).
**No coins** since E3 (Vlad, Dec 1 2026): the maze holds only the artifacts.

## Phases

| Phase | What you see | Robots | Leaves by |
|---|---|---|---|
| `menu` | Expedition select: "Egyptian Pyramid", one-line rules, one card per expedition (title, one line, its hunters as coloured dots, **Start**), the Location 2 card (locked / coming soon), **Collection N / 5 · P points** (opens the collection screen, [expedition.md](expedition.md) "Collection") | all held | Start on a card |
| `countdown` | Dark overlay with 3, 2, 1 (one second each) | all held; the player is already at the entrance | after 3 s -> `playing` |
| `playing` | HUD: the carried artifact (top: picture in a rarity ring and its name, or "No artifact"), next-turn plate under it, pause button (top right); panels at the bottom: Take / Swap, A fake!, Leave | player drives, hunters released on their timers | Pause, an exit, a catch |
| `paused` | Pause menu: **Resume**, **Restart**, **Menu**; artifacts stop turning | all held | Resume (player and released hunters go again), Restart (= Play), Menu |
| `over` | Results: the expedition's name, **Escaped!** or **Lost!** (caught by who), the artifact (picture, name, rarity; "New in your collection!" the first time; "The artifact is lost." when caught), time, collection, **Play Again**, **Menu** | all held (Escaped! plays the victory pose) | Play Again, Menu |

## Escape and loss

- **Exits** are the two dead ends with MazeSpot role `exit` ([maze.md](maze.md)). Daylight
  falls in at their end ("Exit Light", `tools/artifacts.py`) so they read as a way out.
- **Parked at an exit with an artifact**: the run ends at once as **Escaped**; the artifact
  joins the collection.
- **Parked at an exit empty-handed**: the **Leave without an artifact?** panel; **LEAVE**
  (request `escape`) ends the run as Escaped with nothing, driving away keeps exploring. So a
  wrong turn into an exit never ends a run by accident.
- **Caught** by a hunter: **Lost**. The carried artifact is lost for this run (next run it is
  back on a pedestal) and the collection is not touched.
- The collection (artifact ids, `g_collection`) lasts while the app runs; saving it is E5
  (engine request #6).

Start on an expedition card picks that expedition; Play Again / Restart replay the last one.
Each starts a fresh run: the expedition's hunters ([expedition.md](expedition.md)
"Expeditions"), the artifacts back on their pedestals
(fakes unrevealed, glows on), hunters parked at home with their release clock at zero, the
player parked at the start just inside the maze's entrance, facing into the maze
(`entrance_start`, `maze.hpp`; a maze without an entrance falls back to a random spawn), then
the countdown. A caught player is never revived: Over only leaves through a new run or the
menu.

Desktop shortcuts (editor Play, `robotag_player`): **Space** / **Enter** = Play (Again),
**Escape** / **P** = pause / resume, **T** = Take.

## Random spawn (mazes without an entrance)

`pick_spawn(maze, seed)` (`maze.hpp`) picks the node; the entry port (which way the robot
faces) comes from the same seed. The seed is the number of ticks since the session started
plus the run count, so it changes from run to run (it depends on how long you sat on a screen)
but stays deterministic for the same inputs (no wall clock, `engine-api-for-games` rules). The
robot is placed with the engine's `robots::place_robot` when the countdown starts, so you see
where you are during 3-2-1.

## The "run" model

The UI reads one model, `run` (C++ -> TSX), and sends requests back.

| Field | Meaning |
|---|---|
| `phase` | `menu`, `countdown`, `playing`, `paused`, `over` |
| `countdown` | 3, 2, 1 in the countdown, else 0 |
| `outcome` | `escaped`, `lost`, or empty while the run is on |
| `time` | seconds explored this run (after the countdown) |
| `collection`, `new_artifact` | artifacts recovered so far; this escape added a new one |
| `points`, `unlock_points`, `location2` | the collection's points, the points Location 2 needs, unlocked |
| `artifacts` | the artifact table with what is owned: `id`, `name`, `rarity`, `points`, `owned` (the collection screen) |
| `exit_offer` | parked at an exit empty-handed: the Leave panel |
| `caught`, `caught_by` | as in milestone 4 |
| `hunters` | how many hunters run in this expedition |
| `expedition`, `expeditions` | the expedition playing / last played (1 = first), and the list for the start screen: `title`, `subtitle`, `hunters` (count) |
| `distance`, `dead_ends`, `dead_ends_total`, `fakes_found` | the run log (E6): metres driven, dead ends entered (not the entrance or exits) of the total, fakes found; on the results |
| `offer`, `offer_rarity`, `swap`, `carried`, `carried_rarity`, `carried_icon`, `fake` | the artifacts ([artifacts.md](artifacts.md)) |
| `plan` | the queued premove (`up`, `left`, `right`, `down`, or empty): the HUD arrow |
| `spawn` | the node this run started on |

Requests: `play` (menu, results, pause menu; `{"expedition": N}` picks one, without it the last
one again), `pause` (playing), `resume` (paused), `menu`
(results, pause menu), `take`, `swap` and `escape` (playing). Anything else, or a request in the wrong
phase, is ignored.

## Not yet

- **The collection is not saved on the phone.** It is kept while the app runs (Play Again, the
  editor's Play / Stop), and resets when the app closes. Saving it needs the engine's save data:
  engine request #6, `engine-requests/save-data.md` (milestone E5).
- **Auto-pause when the app goes to the background** needs a signal from the engine (same
  request, part B).
- Location 2 has no content: unlocked, its card says "Coming soon!".
- The next-turn arrow is one of four images (`content/ui/icons/turn_*.png`) that changes with the plan; the rotating animation is polish.

Crash reports (engine): the run leaves breadcrumbs (run started where, artifact taken, fake
revealed, escaped / lost: caught by whom), so a crash issue says what the player was doing
(`crash::breadcrumb` in `coin_rush.cpp`; never every tick). Issues go to the engine repo until
engine request #13 routes `coin_rush` here.
