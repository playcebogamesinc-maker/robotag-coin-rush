# RoboTag: Coin Rush — Gameplay Description

Dec 8, 2026 · Vlad (the coin race; it replaced the Pac-Man chase of Nov 25)

## Concept

Coin Rush is a single-player, fully offline coin race on RoboTag's rails. Two robots share the
maze: you and one bot opponent. Coins line every rail; whoever drives over a coin first takes it.
When the last coin is gone the race is over: if you took more coins you win, otherwise you lose.

It keeps everything that makes RoboTag feel like RoboTag: rail movement, swipe turns, premoves
and the car-like braking and acceleration. What it adds is a race for territory: reading where
the bot is heading, cutting it off, and planning a route that leaves it the scraps.

Plan and status: Claude Doc "Coin race vs bot" (milestones R1 gameplay, R2 the Park circuit
environment, R3 feel and tuning).

## Core loop

1. On the menu the follow camera roams the maze by itself (a hidden robot drives round). Tap to
   play: your robot appears behind the camera and is yours at once; the bot appears on the
   spawn farthest from you and goes for the coins.
2. You both drive round taking coins. The HUD shows the race: "YOU 23 · 19 BOT", a two-colour
   bar and the coins still out.
3. When the last coin is taken the race is over. Everything stops, the winner does its victory
   spin under an orbiting camera, and the results show the final coins and your wins in a row.
4. Play again (a fresh race, every coin back) or go to the menu.

## Rules

- **Coins.** 149 coins, every ~2.5 m along every rail, clear of the junctions (placed in the
  editor: layer `coins`, `tools/coin_layout.py`). An odd number, so a race can't end in a draw
  (a draw would count as a loss). A coin is taken by the first robot within 1 m of it (and
  within 1.5 m of its height, for tracks where a rail crosses over another); on the same tick, you get it.
- **Contacts.** You and the bot bounce off each other like in multiplayer (head-on, crossing and
  rear contacts); nobody loses coins. A bounce costs time, so it is part of the fight.
- **Wins in a row** are saved on the device (engine save data, save `race`: `{"streak", "best"}`).
  The menu shows your current run of wins; the results show it and your best, with "BEST RUN"
  when a win beats it.
- No timer, no lives, no power-ups (yet).

## Player and movement

The player drives a regular RoboTag robot and controls it exactly as in multiplayer matches.

- **Rails only**, **swipe to steer** (a swipe picks the direction at the next intersection, a
  swipe back reverses), **premoves** (queue a turn and flow through the junction), **no input
  means stopping** at the next intersection, **car-like feel** (about 0.5 s launch and stop).
- **Premove arrow.** A bare arrow on the HUD shows the turn you've queued.

## The bot

One AI robot in orange (`content/prefabs/bot.prefab.json`; brain `code/core/bot.hpp`).

- **Decides only at intersections, never stops, never turns back** (the engine asks its driver,
  `robots::set_driver`).
- **Greedy with look-ahead.** At each intersection it values each exit by the coins still out
  along the next 4 legs: nearer coins count more (e^-d/30 m), and coins you are clearly closer to
  count a third (you will likely get them first). It takes the best exit. With nothing in sight
  it heads for the nearest coin still out.
- **Doesn't drive into you when you stand still.** Parked at an intersection or stopped on a
  rail, you would only make it bounce, again and again: it counts the ways that run into you as
  worse than any other (`Blocked` in `bot.hpp`) and goes round. Moving, you are fair game.
- **A little slower than you** (88 % of your top speed since Dec 13 2026, was 92 %: in the CI
  sims a player who routes as well as the bot won 1 race in 4 at 92 %, every one at 85 %) but it never makes a routing mistake:
  good routing and premoves beat it, sloppy driving loses.
- One badge in its colour shows where it is: on the screen edge when off screen, over the robot
  when on screen, hollow behind a wall ([markers.md](markers.md)).

Tuning (speed share, look-ahead, how much it avoids your coins) is milestone R3, after playtests.
CI prints simulated race lengths (`test_race_length`: from every spawn, a player as good as the
bot and a weaker one, at bot speed shares 85 / 92 / 100 %, with all coins and every other one);
races take about 40-50 s (the time to drive the track; halving the coins adds only ~5 s).
Vlad, Dec 13 2026: keep the quick races (no timer, no rounds).

## The arena

R1 raced on the old 54 x 54 m grid maze, R2 dressed it as the Park circuit (engine `style/`).
Since Dec 8 2026 (Vlad's retro arcade refs) the track is free-flowing in a synthwave valley
([environment.md](environment.md)); since Dec 13 (Vlad's playtest: more decisions) it has 19
junctions and 32 rails of 13-30 m, 661 m, about 80 x 80 m, with raised parts in the north, the
middle and the south-west ([maze.md](maze.md)). The bot waits at a home
junction while the menu runs; you and the bot start on spawns far apart.

## HUD

- **The race** (top left, glass panel): your coins in blue, the bot's in orange, the race bar
  (your share from the left, the bot's from the right) and the coins left.
- **Premove arrow** (top centre), **pause** (top right).
- **The bot's badge** (edges / over the robot).

## Open questions

- [ ] Bot speed share and how greedy it is, after the first playtest.
- [x] Race length: about 45 s, kept (Vlad, Dec 13 2026).
- [ ] Difficulty levels or several bots later?
