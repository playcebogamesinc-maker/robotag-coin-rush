# Engine request #15: dead ends in the rail system (rails + robots)

Paste this into the Robotag: Game Engine project. This is a general rails and robots feature: any
game with branches that end can use it. Coin Rush (the expedition prototype) puts artifacts at
the end of dead-end branches. The player drives in, takes the artifact and drives back out, and
a hunter may follow them in.

## What already works (checked in the engine code, Nov 30 2026)

- A node with one rail is a dead end. The grooved profile draws a buffer stop there
  (`rail_mesh.cpp`, `append_buffer_stop`).
- A robot with no plan brakes and parks on the dead-end node. A back swipe while parked makes a
  U-turn. Autopilot robots turn around by themselves (`robots_module.cpp`, `drive`).
- `next_stop_ahead` / `distance_to_next_stop` count dead ends as stops. `rt validate` doesn't
  warn about them.

So dead ends are drivable today. What's missing is making them feel good and treating them as a
normal part of a layout.

## What's needed

### A. "Turn around at the end" premove (the main part)

Today, when the next stop ahead is a dead end, an Up / Left / Right swipe resolves to no exit and
is ignored. The robot parks at the end and waits for a second swipe. A back swipe while moving
reverses at once, in the middle of the rail.

Wanted: when the next stop ahead is a dead end, **Up, Left or Right queues a turnaround at the
end**. The robot keeps its speed, brakes into the end with the normal stop curve, and launches
back at once without waiting, like a late turn does today ("stops and leaves at once from
zero").

- No plan = stops and waits at the end, as today.
- A back swipe while moving still = brake and reverse right now, as today.
- Game drivers (`set_driver`): answering Up / Left / Right at a dead end gives the same
  turnaround, so AI robots don't park there and need a second answer.
- Autopilot robots use it too.
- `plan_name()` reports it (e.g. "turn at end") so a game's HUD can show the queued turnaround.

### B. Robots stop clear of the buffer stop

A robot parked on the dead-end node has its centre on the node, so half its body may sit inside
the buffer stop. Check it, and if it does, make them fit: either the buffer stop sits past the
node by half a robot length plus a small gap, or the robot stops short of it. The engine can
choose which; nothing should overlap.

### C. The turnaround looks like a turn (check first)

If the robot's body flips 180 degrees in one frame on a U-turn, turn it visibly over a short
time instead (about 0.3 s, while it stands at the end or during the stop and launch). The follow
camera should come round with it without a jump. This helps every U-turn, not only dead ends.

### D. Dead ends for game code

- `rails::is_dead_end(graph, node)` (or the existing node shape made public) and the dead-end
  node list, marked stable in `engine-api-for-games/rails.md`. Games place things at the end of
  branches and need to know where they are.
- `robots::next_stop_ahead` marked stable in `robots.md`, with a line saying it can be a dead
  end (game AI and HUD use it).

### E. Docs, tools and tests

- The `rail-layout` skill: dead ends are allowed when a layout wants them. Keep the check that no
  entry gets stuck (an entry with no exit that isn't a dead end, or a one-way rail that traps
  riders).
- `rt validate`: an info line listing dead ends (not a warning), so a layout author sees them.
- The editor's rails overlay marks dead-end nodes.
- The sandbox railway gets one dead-end branch.
- Tests: a turnaround plan returns along the same rail in about stop + launch time; a driver
  asked at a dead end; a robot bounced into a dead end stops cleanly; two robots in the same
  dead end (one following the other) contact as usual.

## Done when

- A player can drive into a dead end with a premove and come straight back out without a second
  swipe, and AI drivers and autopilot do the same.
- Nothing overlaps the buffer stop, and the turnaround doesn't snap.
- `engine-api-for-games` documents dead ends (helpers + turnaround), and `rail-layout` allows
  them.

## Game side once it lands

Coin Rush (milestone E1): maze rules allow dead ends, the hunters' brains answer Up at a dead end,
and the HUD's next-turn plate shows "turn at end". Until it lands, Coin Rush works with what
exists today (park + back swipe).
