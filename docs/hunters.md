# The hunters

Milestone 4, brains rebuilt Dec 1 2026 (Vlad: "all chasers are really trying to catch,
interrupt, prevent player movement"). The first rules came from [gameplay.md](gameplay.md)
("Hunters", Pac-Man style targets in a straight line); this page is how the code hunts now.

## In the maze

Four robots named `Blinky`, `Pinky`, `Inky` and `Clyde` in `content/scenes/main.scene.json`,
each parked on its home corner (the `MazeSpot` of the same role), tinted in its colour
(`materials/hunter_<name>.material.json` body, `home_<name>` accents). The run finds them by
name, so keep the names.

Their Robots have `contact_group: "hunters"` (they pass through each other) and
`bounce: false` (touching the player is logged, nobody bounces).

The run (`code/core/coin_rush.cpp`) drives them: at the start it holds each hunter at home
(`robots::set_held`), gives each its brain as the robot's driver (`robots::set_driver`: at each
intersection `ChaseMap::choose()` towards its goal) and sets the expedition's speed
(`robots::set_top_speed`). Every tick it releases hunters on time and gives each its goal
(`plan_chase()`). A touch from a hunter ends the run: the first player-hunter contact in the
robots' contact log sets `caught` in the `run` model, every robot is held and the results show
"Lost".

## Per expedition (E4)

Which hunters run, how fast, when they leave home and how cunning they are come from the
expedition ([expedition.md](expedition.md) "Expeditions", `ExpeditionPlan` in
`code/core/expeditions.hpp`): First Discovery runs Blinky alone at half the player's speed and
cunning 0.5, Lost Treasure all four at 0.6 and cunning 1. Release order is the expedition's list
order. Hunters not in the expedition stay held at home, get no badge and can't catch (engine
request #16 will hide them).

## The brains

`code/core/chase.hpp`, pure logic with tests in `coin_rush_test`.

**Real routes.** `ChaseMap` turns the railway into "arrivals" (a robot reaching a node by one
of its ports) and keeps every shortest distance between them, the way in included: a hunter
can't turn back, so the shortest way for it depends on which way it is going. Turning around
at the end of a dead end is allowed but costs 6 m (`kTurnaroundCost`: a stop and a launch), so
a hunter uses a dead end to turn only when that is really shorter. A hunter decides each turn
3 m before the intersection's early line (`kDecideAhead`), on fresh positions, and always early
enough to turn at full speed: it never stops.

**What they know.** Where the player is on the rails and which way it drives, its queued turn
(the premove), and where it is probably heading: the nearest exit when it carries an artifact,
else the nearest artifact still on a pedestal. From that, `ChaseMap::route()` gives the
player's likely route and when it reaches each node.

**Roles** (`plan_chase()`, every tick, in this order so later hunters avoid earlier aims):

| Hunter | Role | Goal |
|---|---|---|
| Blinky | Chaser | The shortest way to touch the player: catching up from behind or meeting it head-on, whichever is quicker. Pressure from behind. |
| Pinky | Ambusher | The first node on the player's likely route (within 40 m, `kAmbushHorizon`) that she reaches at least 0.2 s before the player, coming in by another way than the player's; from that node she drives head-on at it. Nothing to win: she chases. |
| Inky | Cutter | The same on the route the player would take to get around Pinky's node and Blinky: when you dodge one, he is on the way out. Falls back to the likely route, then to chasing. |
| Clyde | Guard | The node nearest the player's goal on its route that he reaches first (else the goal itself): he waits in front of the exit, or the artifact you are going for. |

- **Close up** (8 m along the rails, `kCloseChase`) every hunter goes straight for the player.
- **Alone** (First Discovery): Blinky ambushes when he can get ahead of you, else chases.
- **Cunning** (expedition, 0..1): the share of 2 s spells in which a hunter plays its role; in
  the others it just chases (still by the shortest real route).
- Hunters ignore each other (`contact_group: "hunters"`), two never aim at the same node.
- Scatter is off by default (`Expedition.scatter` 0 s): a hunter hunts as soon as it leaves
  home. Set it above 0 to send them to their corners first.

Planning cost (docs/perf-plan.md P2): `steer_hunters` runs `plan_chase` again only when
something it depends on changed (a robot's node, way in or parked state, the player's queued
turn or goals, a hunter's mode) or every `kReplanTicks` (6) ticks; `ChaseMap::moves` lists are
made once with the map.

## Tests and tuning

`coin_rush_test` checks: the routes (at every intersection and way in, aiming at the next node
of an exit takes that exit, never back; distances from behind and head-on), the roles in one
moment (Pinky and Inky coming down side rails ambush at their nodes, Clyde guards, Blinky
chases, everyone goes straight in close up, cunning 0 = plain chasing), and simulated chases on
the real maze: each hunter alone catches a player waiting at the start (13-29 s at 0.8 of the
player's speed), all four catch a player that keeps fleeing from them (about 14 s), and no
hunter ever stops or turns back away from a dead end. In a run, Lost Treasure catches a player
standing still at the start in about 20 s.

To tune: speed and cunning per expedition in the editor (Inspector on "Expedition 1" / "2");
the role numbers (`kCloseChase`, `kAmbushHorizon`, `kAmbushMargin`, `kDecideAhead`,
`kTurnaroundCost`) at the top of `code/core/chase.hpp`.
