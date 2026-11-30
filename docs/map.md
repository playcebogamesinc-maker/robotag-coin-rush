# The hold-to-view map (milestone 6)

Design: [gameplay.md](gameplay.md) "HUD and map". Code: `code/core/map.hpp` (the drawing),
the `Run` system in `code/core/coin_rush.cpp` (open / shut, models), `content/ui/map.tsx`
(the overlay) and `content/ui/hud.tsx` (the button).

## How it plays

- A big round **MAP** button sits at the bottom middle of the HUD, raised above the bottom edge
  so a thumb finds it. Holding it shows the map over a dark backdrop (about 80 % dark); letting
  go shuts it. The HUD stays where it is, dimmed under the backdrop.
- While it is open the robot **keeps driving but takes no input**: swipes do nothing. A premove
  queued before opening is still taken; without one the robot stops at the next intersection,
  as it would with no swipe. That is the risk of checking the map.
- Pausing (Escape / P, or the pause button under the backdrop), a catch or the end of the run
  shuts the map. It only opens in play.

## What it shows

North up, 7 dp per metre (the maze with its walls is about 62 m: a bit wider than a phone, so
the map pans). It pans so the player's marker stays in the centre.

The look (Nov 30 2026, Vlad): a bare overlay map like Path of Exile's, in the tunnels' colours,
with no frame, title or legend. Style concept and mockups: project files
`coin-rush/map-style/` (`hud_gameplay.png`, `map_open.png`).

| Thing | Drawn as |
|---|---|
| Backdrop | `#0a0704` at ~82 % over the whole screen, game and HUD |
| Floor | a faint sand wash inside the outer wall |
| Walls | dark fill, gold outline (2 dp), a soft gold glow outside and a dark edge inside |
| Rails | one turquoise line, 0.4 m wide; straight runs are one box, curves a row of overlapping dots |
| Coins still out | dots in the level's colour (yellow, green, blue, red, violet) with a dark rim |
| Hunters | arrowheads in their colours (Blinky red, Pinky pink, Inky cyan, Clyde orange) pointing the way they drive, over a soft glow |
| Player | a white arrowhead in the centre with a ring, pointing the way it faces |

Arrowheads are images (`content/ui/icons/marker_<k>.png`, 8 directions, tinted with
`tintColor`) because the UI can't rotate elements; `tools/map_icons.py` makes them and the HUD's
next-turn arrows (`turn_<up|right|down|left>.png`).

## The HUD around it

`content/ui/hud.tsx`, same style (dark bronze plates, gold rims): the score in a pill at the top
centre with a coin, the next turn (queued premove) in a round plate under it labelled NEXT TURN,
a round pause button top right, the big round MAP button at the bottom.

## Models

| Model | When | What |
|---|---|---|
| `map` | once, at session start | `width`, `depth` (m), `walls` `[x0, z0, x1, z1]`, `rails` `[x0, z0, x1, z1, round]`, `coins` `[x, z]` |
| `map_coins` | on start, pickups, level change, new run | `level`, `out` (one character per coin: `1` = still there) |
| `map_live` | every other tick, only while the map is open | player `x`, `z`, heading `hx`, `hz`; `hunters` `[{name, x, z, hx, hz}]` |
| `run.map_open` | with the run model | the map is open |

Coordinates are metres from the map's north-west corner (x east, z south). Requests:
`map_open` (button pressed, only in play), `map_close` (let go).

## No engine change

The engine's UI has no line or path drawing, so the map is built from plain UI boxes: walls and
straight rails are rectangles, curves rows of dots. The maze is all straight corridors, so this
is enough. Engine request #7 (map drawing) isn't needed for now.

## Not yet (polish)

- Opening / closing has no fade; the tuning of scale, colours and the backdrop's darkness waits
  for the phone playtest (milestone 7).
- Desktop has no key for the map: hold the button with the mouse.
