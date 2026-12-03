# Engine request #20: follow camera behind robots slower than 6 m/s

Found Dec 3 2026 (Coin Rush's menu, `docs/run-flow.md`). A bug in the robots module, general to
every game: any robot slower than 6 m/s that the follow camera follows (a slow player robot, a
spectated bot, a menu or attract-mode robot).

## What happens

`FollowCamera::update` (`modules/robots/core/follow_camera.cpp`, `follow_rail`) keeps a trail of
where the robot drove and puts the camera over the point `distance` metres back along it. A new
trail point is pushed when the robot is `kTrailStep` (0.1 m) from the newest one, but in the
`follow_rail` branch the newest point is overwritten with the robot's position every tick
(`trail_.front() = {robot.position, robot.up}`). So the distance to it is one tick's drive:
below 0.1 m (6 m/s at 60 ticks a second) no point is ever pushed again. The trail stays two
points, the robot and the place it started from, and `behind()` puts the camera on the straight
line from the robot toward that place, however far and through whatever walls.

Measured on Vlad's PC (`rt render --game --play T`, Coin Rush menu bot at 4 m/s): after its
first turn the robot drives +Z at x = -27, but the camera stays at x = -21 (6 m to the side,
through the corridor wall) and turns toward the robot at only ~11 degrees a second, because it
sits on the line to the robot's spawn. At 9.8 m/s (0.16 m a tick) the same run is correct.

It also shows briefly behind any robot launching from a stop: the trail is stuck until the robot
passes 6 m/s (~0.3 s, ~0.9 m), which is harmless when the robot left the node straight.

## Fix

Push a point when the robot is `kTrailStep` from the last *pushed* point (keep that point apart
from the live front, e.g. compare with `trail_[1]` after overwriting the front, or keep the
front separate from the trail). A test: a robot at 2 m/s through a corner keeps the camera over
the rail behind it.

## Coin Rush until then

The menu bot drives at the player's top speed (9.8 m/s), like the player, so the trail grows
every tick.
