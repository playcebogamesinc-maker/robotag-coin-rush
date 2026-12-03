# Engine request #19: hiding a robot

Requested Dec 3 2026 (Coin Rush's menu, `docs/run-flow.md`). General: any game that keeps a
robot in the scene but out of sight (a menu or attract mode, a robot that is "out" for a while,
a respawn delay) needs it.

## What Coin Rush does now

In the menu no robot may be seen: the camera roams the empty deck. The robots stay in the scene
(they are found when the run starts and their drivers and contact rules are set once), held
and fully dissolved with their entity's `MaterialEffect` (`dissolve` 1). That hides every part
of the rig, its outline and its shadow. Two things still show:

- **The contact shadow.** `robots_render.cpp` gives every robot a `blob_radius`, so the dark
  contact patch under it (every profile; on Low also the blob shadow) stays on the floor where
  the invisible robot stands.
- **Its sounds** (Coin Rush hunters' motor loop is heard from 18 m) and robot effects, if the
  robot moves while hidden.

## Ask

One of these, whichever fits the robots module best:

- A robot whose entity's `MaterialEffect.dissolve` is 1 (fully gone) draws no blob / contact
  shadow and plays no robot sounds or effects; or
- A `hidden` flag (component field or `robots::set_hidden(robot_id, bool)`, queued like
  `set_held`) that draws nothing for the robot, no shadows, no sounds, no effects, while it keeps
  its place in the simulation (contacts with a hidden robot are up to the game: a held robot
  still blocks others).

Not blocking: the patch is faint, and a hidden robot in Coin Rush is held (no motor sound while
it stands still).
