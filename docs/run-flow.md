# Run flow and HUD (milestone 5)

How a Coin Rush run starts, pauses and ends. Design: `gameplay.md` ("Core loop", "Run flow",
"HUD and hunter markers"). Code: the `Run` system in `code/core/coin_rush.cpp`; screens in
`content/ui/` (`main.tsx`, `hud.tsx`, `screens.tsx`).

## Phases

| Phase | What you see | Robots | Leaves by |
|---|---|---|---|
| `menu` | The follow camera roams the deck behind a hidden menu bot; the best score top left (once there is one) and "TAP TO PLAY" in white text at the bottom. A tap anywhere plays | all invisible and held (the menu bot drives) | Tap -> `playing` at once |
| `playing` | HUD: round per cent (top left), next-turn arrow (top centre), pause (top right); hunter badges | you steer, hunters on their release timers | Pause, a catch, the last platform of round 5 |
| `paused` | Pause card: score, round, **Resume**, **Restart**, **Menu**, Settings | all held | Resume, Restart (= Play), Menu |
| `over` | Results card: **Caught** (by who, in its colour) or **Cleared**, score, best or **New best**, **Play again**, **Menu** | all held (Cleared plays the victory pose) | Play again, Menu |

Play / Play again / Restart all start a fresh run: board back to round 1 (yellow, 1 point),
score 0, the hunters back home (they appear over 0.6 s). From the menu your robot starts behind
the camera and drives off (it fades in over 0.25 s), steered by you at once. From the pause or results screen
the camera cuts to your robot parked on a random central spawn (swipe to go). A caught player is never
revived: Over only leaves through a new run or the menu.

Desktop shortcuts (editor Play, `robotag_player`): **Space** / **Enter** = Play (Again),
**Escape** / **P** = pause / resume.

## The menu and tap to play (Vlad, Dec 3 2026)

No countdown, no intro. On the menu no robot is seen. The hunters wait at home and your robot on
a central spawn, held and fully dissolved (`MaterialEffect` dissolve 1; the faint contact patch
under hidden robots goes with engine request #19, `engine-requests/hidden-robots.md`). The
camera follows the **menu bot** (Vlad's idea, Dec 3 2026): `content/prefabs/menu_bot.prefab.json`,
a robot of its own spawned by the game (`runtime::spawn_prefab`), dissolved from the start,
silent, no effects, in your robot's contact group `player` (the two pass through each other;
`Player` has `contact_group` "player" in `main.robots.layer.json`). It drives at 4 m/s with
random exits (`Run::Roam`, only ones heading back in once more than 14 m from the spawns'
centre), and a Follow camera shot naming it makes the engine's follow camera ride behind it
exactly as it does behind you: over the rails, through the junction curves, the robot in the
middle of the screen.

Earlier tries (same day): your own hidden robot under the follow camera (the camera kept one
direction and went through walls), then a camera the game placed over that robot (it turned
90 degrees on the spot at intersections).

On tap (`Run::new_run`, `start_behind_menu_bot`): your robot is placed on the newest
intersection the menu bot went through at least 7.5 m behind it (behind the camera, 6 m back),
facing the way the bot went, and drives off that way (a driver for that one intersection,
dropped as soon as it rolls; then your swipes steer it). That node is the run's `spawn`. The
menu bot is despawned and `robots::show_follow(0.5)` blends the camera back behind you. Your
robot fades in over 0.25 s, the hunters (put back home) over 0.6 s, the badges show, and the
hunters' release clock starts: Blinky leaves home after 1 s, the others 2 s apart, scatter, then
chase (`hunters.md`).

(A first try let the waiting hunters drive about their corners; their loops cross the central
spawns and CI caught a run lost in its first second. They wait at home.)

## The look

`content/ui/style.tsx` (Vlad, Dec 3 2026: "more modern and better fit for our style, no orange
as the main colour, minimalism"): smoked dark glass with a faint white hairline, white text and
a white pill for the main button, hairline pills for the others; the only colour is the
current round's (`kRoundColors`, the same as the platforms and ceiling strips), plus the
hunter's colour on Caught. Big numbers and buttons in Rajdhani, small labels in Inter capitals.
The HUD has three things: the round per cent (top left, in the round's colour), the next-turn
arrow (top centre, a bare navigation-style arrow at 60 % opacity, `content/ui/icons/turn_*.png`
from `tools/hud_icons.py`) and pause (top right). It covers the top 10 % of the screen
(`setCameraFrame`). Preview pictures: project files `coin-rush/ui-minimal/`.

## The "run" model

The UI reads one model, `run` (C++ -> TSX), and sends four requests back.

| Field | Meaning |
|---|---|
| `score`, `level`, `coins_left`, `won`, `caught`, `caught_by`, `hunters` | as in milestones 3-4 |
| `phase` | `menu`, `playing`, `paused`, `over` |
| `best`, `new_best` | best score so far; this run beat it |
| `plan` | the queued premove (`up`, `left`, `right`, `down`, or empty): the HUD arrow |
| `spawn` | the node your robot appeared on this run |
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
- The next-turn arrow is one of four images (`content/ui/icons/turn_*.png`) that changes with the plan; it pops in, it doesn't rotate.

Crash reports (engine): the run leaves breadcrumbs (run started at which spawn, each level,
caught by whom / cleared) and the `level` context, so a crash issue says what the player was
doing (`crash::breadcrumb` / `set_context` in `coin_rush.cpp`; never every tick). Issues go to
the engine repo until engine request #13 routes `coin_rush` here.
