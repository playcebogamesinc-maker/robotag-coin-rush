# Engine request #16: switch a robot off and on during a run (robots)

Paste this into the Robotag: Game Engine project. This is a general robots feature: any game
whose scene holds more robots than one round uses (enemies per difficulty, a guard that shows up
later, a thief robot that leaves) can use it.

## Why

Coin Rush's expeditions (milestone E4, `docs/expedition.md`) share one scene with four hunter
robots. "First Discovery" runs Blinky alone, "Lost Treasure" runs all four. The player picks an
expedition on the start screen, and Play Again / Menu switch between them in the same session.

Today a game can only `set_held` the unused robots. They stay parked and **visible** at their
homes for the whole run. The game already hides their badges and ignores their contacts, but a
player who drives past a hunter's home sees a hunter standing there and may think it's a threat.
`runtime::despawn` hides a robot for good: the Robots system only drives robots that were in the
scene when the run started, so a despawned hunter can't come back for the next expedition.

## What's needed

`robots::set_enabled(robot_id, enabled)` (or any name that fits), applied on the next tick like
`set_held`:

- **Off:** not drawn (body, shadow / blob, outline, WorldUI views over it), not stepped, no
  contacts with anyone, skipped by the follow camera's and other robots' head tracking. Its
  driver and settings (top speed, held) are kept.
- **On:** back where it was switched off (or where `place_robot` put it meanwhile), parked,
  drawn and in contacts again.
- `place_robot` works on a robot that is off (park it at home while hidden).
- Robots start on. `""` = every robot, like `set_held`.

Nice to have: `Robot.enabled` in the scene (start off), so a robot that appears later can be
placed in the editor.

## How Coin Rush will use it

At the start of each run, `set_enabled(hunter, plan.runs(hunter))` for the four hunters; nothing
else changes (`code/core/coin_rush.cpp`, `new_run`). Until then the idle hunters are held at home.

## Tests

A robot switched off: not in the draw list, its position unchanged while others drive through
it (no contact event), on again: drives with its driver. Switching off the player robot: the
follow camera stays where it was.
