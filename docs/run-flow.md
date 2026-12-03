# Run flow and HUD (milestone 5)

How a Coin Rush run starts, pauses and ends. Design: `gameplay.md` ("Core loop", "Run flow",
"HUD and hunter markers"). Code: the `Run` system in `code/core/coin_rush.cpp`; screens in
`content/ui/` (`main.tsx`, `hud.tsx`, `screens.tsx`).

## Phases

| Phase | What you see | Robots | Leaves by |
|---|---|---|---|
| `menu` | The camera roams the empty deck by itself; the title, the best score (once there is one) and a "Tap to play" pill at the bottom. A tap anywhere plays | all held and invisible | Tap |
| `intro` | Nothing on screen: your robot rolls in under the camera, the hunters appear, the camera settles behind you (1.5-4 s) | your robot drives on its own after the camera; the hunters' release clock runs (released ones head for their corners, away from you) | when the camera is behind you -> `playing` |
| `playing` | HUD: round per cent (top left), next-turn arrow (top centre), pause (top right); hunter badges | you steer, hunters on their release timers | Pause, a catch, the last platform of round 5 |
| `paused` | Pause card: score, round, **Resume**, **Restart**, **Menu**, Settings | all held | Resume, Restart (= Play), Menu |
| `over` | Results card: **Caught** (by who, in its colour) or **Cleared**, score, best or **New best**, **Play again**, **Menu** | all held (Cleared plays the victory pose) | Play again, Menu |

Play / Play again / Restart all start a fresh run: board back to round 1 (yellow, 1 point),
score 0, the hunters back home. From the pause or results screen it first cuts to a new place
on the deck (a random central spawn) and starts the intro there. A caught player is never
revived: Over only leaves through a new run or the menu.

Desktop shortcuts (editor Play, `robotag_player`): **Space** / **Enter** = Play (Again),
**Escape** / **P** = pause / resume.

## The menu and the intro (Vlad, Dec 3 2026)

No countdown. On the menu no robot is seen: they are held and fully dissolved (`MaterialEffect`
dissolve 1; the faint contact patch under them goes with engine request #19,
`engine-requests/hidden-robots.md`). The camera is the scene's `Main Camera`, shown as a Fixed
shot, riding the "ghost": the game's own `robots::Rider` on the maze's rails (no robot, no
contacts) that starts on a random central spawn and takes random exits at 3.5 m/s, keeping to
the middle of the maze (more than 14 m from the spawns' centre it takes only exits heading back
in), so a run still starts central, far from the hunters' corners. The camera
sits 1.55 m over it, tipped down 9°, its view turning after the rails with a lag; `present()`
moves it between ticks so it is smooth at any frame rate. Riding the rails keeps it in the
corridors and under the ceiling.

On tap (`Run::new_run`):

1. The ghost slows to 1.5 m/s over 0.5 s.
2. Your robot appears on the last intersection the camera went through (behind it), facing the
   same way, and drives after it on its own: a driver gives it the camera's exits
   (`robots::set_driver`). That node is the run's `spawn` in the model.
3. The hunters are put back home and appear over 0.6 s (dissolve 1 -> 0), and their release
   clock starts (as it started with the countdown before): Blinky leaves after 1 s, the others
   2 s apart. Nobody chases in the intro: a released hunter heads for its corner, or away from
   you when within 16 m.
4. Once your robot is 1 m in front of the camera, `robots::show_follow(1.2)` blends from the
   roaming view back to the follow camera; 1.3 s later play starts: the driver goes (you
   steer; with no swipe the robot stops at the next intersection), the hunter badges appear and
   the hunters hunt with their brains (release, scatter, chase as before, `hunters.md`). If
   something goes wrong the blend starts after 6 s anyway.

(A first try let the waiting hunters drive about their corners; their loops cross the central
spawns and CI caught a run lost in its first second. They wait at home as before.)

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
| `phase` | `menu`, `intro`, `playing`, `paused`, `over` |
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
