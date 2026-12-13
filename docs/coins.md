> **Dec 8 2026: coins are back** (the coin race vs the bot, [gameplay.md](gameplay.md)); the
> platform buttons ([platforms.md](platforms.md)) and the five levels are gone.

# Coins

The rules come from [gameplay.md](gameplay.md) ("Rules"); this page is how the game does them
and where to change them.

## How it plays

- **Coins line every rail.** 169 coins, about 2.5 m apart along each rail, the end ones past the
  junction curves (junction radius + 0.5 m), 0.5 m over the track (along the rail's up on
  slopes; the tool follows the curves as the engine bakes them, `tools/rail_curves.py`). They are placed in the
  editor: layer `coins` (`content/scenes/main.coins.layer.json`, instances of
  `content/prefabs/coin.prefab.json` under a "Coins" group), written by `tools/coin_layout.py`
  (rerun to start the layout over; move, add or delete coins in the editor as you like, keeping
  the count odd so there is no draw).
- **Pickup.** A robot within 1 m of a coin (on the ground plane) and within 1.5 m of its height
  (`kPickupHeight`: the skyway's coins are right over a lower rail's) takes it: you or the bot,
  whoever is first (you on the same tick). The coin's mesh goes, `platform_yellow` (a burst)
  and the blip play where it was (yours `coin_pickup_<step>`, the bot's `coin_pickup_bot`).
- **The end.** When the last coin is taken the race is over: more coins wins (`you_win`).
- Only coins within 32 m of the robot the camera follows are drawn (the fog hides the rest).

## Where it lives

- `code/core/coins.hpp/.cpp`: `coin_spots()` (where coins go by the rule above, used by tests
  and the bot), `CoinBoard` (which coins are still out, `collect`), `you_win`. No scene or
  graphics.
- `code/core/bot.hpp/.cpp`: `CoinRoutes` (the coins on each rail) and the bot's brain.
- `code/core/coin_rush.cpp`: finds the placed coins (`find_coins`, prefab instances in name
  order), counts each side's coins, hides taken ones, ends the race.
- Tests (`coin_rush_test`): coin spots on every rail at even spacing; the placed coins odd,
  hovering, off the junctions; the board; a drive takes coins; a whole race the bot wins.

## The coin model (Nov 29 2026)

`tools/coin.py` makes the model and its textures (rerun it to change them; numpy + Pillow):

- `content/models/coin/coin.glb`: a minted coin 0.42 m across and 0.04 m thick, a lathe of
  32 sides (512 triangles, one material slot): sunken field, raised rim, bevel, milled edge.
  One shared mesh for all coins (instanced by the engine since M25).
- `content/textures/coin/coin_<look>.png` (256 x 320, about 75 KB each): the face on top (a
  beaded rim, a ring, an ankh struck in relief) and the milled edge strip under it. Each level
  is an Egyptian precious material: gold, malachite, lapis, carnelian, amethyst.
- The materials are `unlit` with the texture (`base_color` 0.8 to sit right under the scene's
  Look). The tunnels have no sun and coins move, so the bake and the rail probes can't light
  them; the light is painted into the texture instead, from above and in front in the coin's
  own space. Coins turn on their upright axis, so "above" stays above while they spin. No glow
  (the old emissive coins bloomed): nothing goes over 1.

## Pickup (Nov 30 2026)

Taking a coin hides it at once and plays a pickup effect where it was: the sound only. Vlad tried a pop with sparkles, then a rise-and-fade, and chose no animation at all
(Nov 30 2026).

- **The sound** `content/sounds/coin.wav` (0.2 s), made by `tools/coin_sound.py` (numpy,
  deterministic). The tool has six recipes (chime, ping, arcade, clink, blip, sparkle);
  `CHOSEN` is the game's: "blip", a soft round pop sliding up from 600 to 1500 Hz (Vlad's pick).
  `--all DIR` writes every recipe to compare. Rerun to change it:
  `python3 games/coin-rush/tools/coin_sound.py games/coin-rush` (it writes the documents below
  too).
- **The combo** (Dec 13 2026): your coins taken within 0.6 s of each other climb a major scale,
  one step a coin, up to the octave; a pause starts it again (`kComboTicks`, `kComboSteps` in
  `coin_rush.cpp`). One sound document per step, the same clip at another `pitch`
  (`sounds/coin_<1-8>.sound.json`, not 3D, 0.8), each in its effect `fx/coin_pickup_<1-8>`.
- **The bot's coins**: `fx/coin_pickup_bot` (`sounds/coin_bot.sound.json`: pitch 0.75, 0.45,
  3D from the coin, heard up to 35 m), so you hear the bot taking coins near you.
