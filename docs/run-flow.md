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
a central spawn, held and fully dissolved (`MaterialEffect` dissolve 1; the contact shadow
the engine draws under every robot is moved under the floor: while hidden, every robot's `Robot.model` is
`robots/menu_bot.gltf`, one tiny triangle 3 m down (`tools/menu_bot_model.py`), so the engine's
contact shadow, drawn at a robot's lowest point, darkens nothing, until engine request #19,
`engine-requests/hidden-robots.md`). The
camera follows the **menu bot** (Vlad's idea, Dec 3 2026): `content/prefabs/menu_bot.prefab.json`,
a robot of its own spawned by the game (`runtime::spawn_prefab`), dissolved from the start,
silent, no effects, in your robot's contact group `player` (the two pass through each other;
`Player` has `contact_group` "player" in `main.robots.layer.json`). It drives at 6.6 m/s (calmer than your
9.8, Vlad; not below 6.5 until engine request #20) with random exits (`Run::Roam`, only ones heading back in once more than 14 m from the spawns'
centre), and a Follow camera shot naming it makes the engine's follow camera ride behind it
exactly as it does behind you: over the rails, through the junction curves, the robot in the
middle of the screen. Its own camera document, `robots/menu.camera.json`, is calmer than
play's: smoothing 0.3 s, looking 6 m ahead, no turn toward junctions, no widening with speed, no framing box. The test (`test_run_flow`) checks that for 10 s of menu: the camera's eye
stays over the rails and the path the bot drove (within 1.2 m), 3 to 9 m from it, the bot within
35 degrees of the view's middle; after the tap the same behind you (over the rails), with no
jump while the camera blends.

Earlier tries (same day): your own hidden robot under the follow camera (the camera kept one
direction and went through walls), then a camera the game placed over that robot (it turned
90 degrees on the spot at intersections), then the menu bot at 4 m/s (the camera sat 6 m to the
side, through walls). The cause of the first and last: the engine's follow camera only extends
its trail over the rails when the robot drives at least 10 cm a tick (6 m/s); slower, the camera
sits on the line from the robot to where it started (engine request #20,
`engine-requests/follow-camera-slow-robots.md`; measured on Vlad's PC with `rt render --play`).

On tap (`Run::new_run`, `start_behind_menu_bot`): your robot is placed on an
intersection the menu bot went through at least 7.5 m behind it along its path (behind the
camera, 6 m back): the newest one it went straight over within 20 m, else the newest, else the
oldest it remembers. It arrives the way the bot came and drives off the way the bot went (a driver for that one intersection,
dropped as soon as it rolls; then your swipes steer it). That node is the run's `spawn`. The
menu bot is despawned and `robots::show_follow(0.5)` blends the camera back behind you. Your
robot fades in over 0.25 s, the hunters (put back home) over 0.6 s, the badges show, and the
hunters' release clock starts: Blinky leaves home after 1 s, the others 2 s apart, scatter, then
chase (`hunters.md`).

(A first try let the waiting hunters drive about their corners; their loops cross the central
spawns and CI caught a run lost in its first second. They wait at home.)

## The look

`content/ui/style.tsx` (Vlad, Dec 3 2026: modern, simple, cool and comfortable; references: a
sci-fi HUD of dark translucent panels and a compact tutorial card). Dark smoked-glass panels with
rounded corners and a faint hairline rim, bold condensed numbers in Rajdhani (tabular), small
capital kickers above them, slim segmented bars (`SegmentBar`), rounded-square icon tiles
(`IconTile`) and key-chip buttons (`ActionButton`: the main one solid white with dark text). No
orange: the only colour is the current round's (`kRoundColors`, the same as the platforms and
ceiling strips), plus the hunter's colour on Caught.
The HUD has three things: a small glass panel top left (`ROUND n/5`, the round per cent in the
round's colour, a ten-segment bar), the next-turn arrow (top centre, a bare navigation-style
arrow at 60 % opacity, `content/ui/icons/turn_*.png` from `tools/hud_icons.py`) and pause (top
right, a square glass button). It covers the top 10 % of the screen (`setCameraFrame`).
The pause and results cards: an icon tile (pause sign in the round's colour, the hunter's head in
its colour, or a tick when cleared), a kicker over the score, two cells (round with its bar, best),
one white button and key chips (pause: Restart / Menu / Settings, which opens the sliders in the
card). Preview pictures: project files `coin-rush/ui-modern/`.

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
