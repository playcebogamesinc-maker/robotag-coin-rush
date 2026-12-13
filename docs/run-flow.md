# Run flow and HUD (milestone 5)

How a Coin Rush race starts, pauses and ends (the coin race vs the bot since Dec 8 2026; the
hunters are gone). Design: `gameplay.md` ("Core loop", "Rules", "HUD"). Code: the `Run` system in `code/core/coin_rush.cpp`; screens in
`content/ui/` (`main.tsx`, `hud.tsx`, `screens.tsx`).

## Phases

| Phase | What you see | Robots | Leaves by |
|---|---|---|---|
| `menu` | The follow camera roams the maze behind a hidden menu bot; your wins in a row top left (when you have some), the COIN RUSH title (the O a gold coin, "Grab more coins than the bot" under it; `content/ui/title.tsx`, M2) and "TAP TO PLAY" at the bottom. A tap anywhere plays | all invisible and held (the menu bot drives; the bot waits at its home corner) | Tap -> `playing` at once |
| `playing` | HUD: the race (YOU n · m BOT, race bar, coins left; top left), next-turn arrow (top centre), pause (top right); the bot's badge | you steer, the bot races | Pause, the last coin taken |
| `paused` | Pause card: you : bot, race bar, coins left, best run, **Resume**, **Restart**, **Menu**, Settings | all held | Resume, Restart (= Play), Menu |
| `over` | Results card: **You win** (blue, a tick) or **You lose** (orange, the bot's head), the final coins, wins in a row, best run or **Best run**, **Play again**, **Menu** | all held; the winner plays its victory pose under an orbiting camera | Play again, Menu |

Play / Play again / Restart all start a fresh race: every coin back, 0 : 0. From the menu your
robot starts behind the camera and drives off (it fades in over 0.25 s), steered by you at once.
From the pause or results screen the camera cuts to your robot parked on a random central spawn
(swipe to go). The bot is placed on the spawn farthest from where you start (`bot_spawn`), fades
in over 0.6 s and goes at once. Menu puts every coin back too.

Desktop shortcuts (editor Play, `robotag_player`): **Space** / **Enter** = Play (Again),
**Escape** / **P** = pause / resume.

## The menu and tap to play (Vlad, Dec 3 2026)

No countdown, no intro. On the menu no robot is seen. The bot waits at its home corner (its
`Robot.start_node`, which the menu bot never reaches) and your robot on a central spawn, held and fully dissolved (`MaterialEffect` dissolve 1; the contact shadow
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

On tap (`Run::new_race`, `start_behind_menu_bot`): your robot is placed on an
intersection the menu bot went through at least 7.5 m behind it along its path (behind the
camera, 6 m back): the newest one it went straight over within 20 m, else the newest, else the
oldest it remembers. It arrives the way the bot came and drives off the way the bot went (a driver for that one intersection,
dropped as soon as it rolls; then your swipes steer it). That node is the run's `spawn`. The
menu bot is despawned and `robots::show_follow(0.5)` blends the camera back behind you. Your
robot fades in over 0.25 s, the bot (on the spawn farthest from you) over 0.6 s, and the race is
on.

## The look

`content/ui/style.tsx` (Vlad, Dec 3 2026: modern, simple, cool and comfortable; references: a
sci-fi HUD of dark translucent panels and a compact tutorial card). Dark smoked-glass panels with
rounded corners and a faint hairline rim, bold condensed numbers in Rajdhani (tabular), small
capital kickers above them, slim segmented bars (`SegmentBar`), rounded-square icon tiles
(`IconTile`) and key-chip buttons (`ActionButton`: the main one solid white with dark text). No
orange as the main colour: since the race (Dec 8 2026) the colours are the two sides', your blue
(`kYouColor`) and the bot's orange (`kBotColor`), on the race bar (`RaceBar`) and the numbers.
The HUD has three things: a small glass panel top left (YOU n · m BOT, the race bar, coins
left), the next-turn arrow (top centre, a bare navigation-style
arrow at 60 % opacity, `content/ui/icons/turn_*.png` from `tools/hud_icons.py`) and pause (top
right, a square glass button). It covers the top 10 % of the screen (`setCameraFrame`).
The pause and results cards: an icon tile (pause sign in white, a tick in blue when you win, the
bot's head in orange when you lose), a kicker over the race (you : bot), the race bar, cells
(coins left, wins in a row, best run), one white button and key chips (pause: Restart / Menu / Settings, which opens the sliders in the
card). Preview pictures: project files `coin-rush/ui-modern/`.

## The "run" model

The UI reads one model, `run` (C++ -> TSX), and sends four requests back.

| Field | Meaning |
|---|---|
| `phase` | `menu`, `playing`, `paused`, `over` |
| `you`, `bot` | coins each side has taken this race |
| `coins`, `coins_left` | coins in the race (odd), still out |
| `won` | the race is over and you have more |
| `has_bot` | the scene has a bot |
| `streak`, `best_streak`, `new_best` | wins in a row (saved), the most ever, this win beat it |
| `plan` | the queued premove (`up`, `left`, `right`, `down`, or empty): the HUD arrow |
| `spawn`, `bot_spawn` | the nodes you and the bot started this race on |

Requests: `play` (menu, results, pause menu), `pause` (playing), `resume` (paused), `menu`
(results, pause menu). Anything else, or a request in the wrong phase, is ignored.

## Not yet

- **Auto-pause when the app goes to the background** needs a signal from the engine (engine
  request #6, part B, `engine-requests/save-data.md`).
- "Back to Menu" goes to the start screen; the real main menu with the Events tab belongs to the
  full Robotag app later.
- The next-turn arrow is one of four images (`content/ui/icons/turn_*.png`) that changes with the plan; it pops in, it doesn't rotate.

Wins in a row are saved with the engine's save data (M38): `runtime::save_data("race",
{"streak", "best"})`, loaded when the scene starts, written when a race ends (not in tests or
`rt`, which have no save folder).

Crash reports (engine): the run leaves breadcrumbs (race started at which spawn, race over with
the coins), so a crash issue says what the player was
doing (`crash::breadcrumb` / `set_context` in `coin_rush.cpp`; never every tick). Issues go to
the engine repo until engine request #13 routes `coin_rush` here.
