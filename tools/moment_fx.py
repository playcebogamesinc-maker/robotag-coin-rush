#!/usr/bin/env python3
"""Coin Rush's "moment" effects (docs/polish-plan.md step S4): what plays when the run turns.

  content/fx/tag_hit.fx.json         a bump (the engine plays "tag_hit" by itself on every robot
                                     contact; in the race: you and the bot scuffling): warm
                                     sparks, a dust puff, a knock, a small shake
  content/fx/race_lost.fx.json       the race lost: the picture drains of colour for a moment
  content/fx/round_<colour>.fx.json  a round cleared, in the NEXT round's colour, around the
                                     player: a wide floor ring, sparks up, a light flash, a nudge
  content/fx/win_burst.fx.json       all five rounds cleared: three violet / gold bursts with
                                     trails over the player, a light, a soft flash
  + their emitters (moment_*.emitter.json)

Colours are the platforms' (content/fx/platform_<colour>.fx.json, docs/platforms.md). No
sounds here: the stingers come with the music (step S6). Rerun to change them:
  python3 games/coin-rush/tools/moment_fx.py games/coin-rush"""
import json, os, sys

COLOURS = {  # The round colours, as the platform light-up flashes use them.
    "yellow": [1.0, 0.78, 0.22],
    "green": [0.3, 1.0, 0.45],
    "blue": [0.3, 0.55, 1.0],
    "red": [1.0, 0.32, 0.16],
    "violet": [0.78, 0.4, 1.0],
}


def lighter(c, k=0.6):
    return [round(v + (1.0 - v) * k, 3) for v in c]


def emitter(**fields):
    return {"type": "emitter", "version": 1, **fields}


def effect(**fields):
    return {"type": "effect", "version": 1, **fields}


def files():
    out = {}
    # A bump (Dec 13 2026): the engine plays "tag_hit" on every robot contact; in the race that's
    # you and the bot scuffling over a coin, not a catch. Warm white sparks thrown sideways, a
    # puff of dust, a knock (sounds/robot/bump, tools/robot_sounds.py), a small shake; no red,
    # no screen flash.
    out["moment_bump_sparks.emitter"] = emitter(
        duration=0.08, rate=0.0, burst=16, max_particles=20, priority=2, shape="sphere",
        radius=0.15, speed=3.2, speed_variation=0.5, lifetime=0.35, lifetime_variation=0.3,
        gravity=1.5, drag=2.5, floor="bounce", bounce=0.3, size_start=0.06, size_end=0.015,
        color_start=[1.0, 0.95, 0.8], color_end=[1.0, 0.7, 0.3], curve="ease_in",
        intensity=1.8, sprite="spark", stretch=0.04, world_space=True)
    out["moment_bump_dust.emitter"] = emitter(
        duration=0.05, rate=0.0, burst=6, max_particles=8, priority=1, shape="ring",
        radius=0.3, speed=1.2, speed_variation=0.4, lifetime=0.5, lifetime_variation=0.3,
        gravity=-0.2, drag=3.0, size_start=0.25, size_end=0.6, color_start=[0.85, 0.85, 0.9],
        color_end=[0.7, 0.7, 0.8], alpha_end=0.0, curve="ease_out", intensity=0.6,
        sprite="smoke", world_space=True)
    out["tag_hit.fx"] = effect(
        priority=2, cooldown=0.3,
        emitters=[{"emitter": "fx/moment_bump_sparks.emitter.json", "offset": [0.0, 0.1, 0.0]},
                  {"emitter": "fx/moment_bump_dust.emitter.json", "offset": [0.0, -0.4, 0.0]}],
        sounds=[{"sound": "sounds/robot/bump.sound.json"}],
        shakes=[{"strength": 0.07, "duration": 0.18, "range": 10.0}])

    # Lost the race: the picture drains of colour and darkens at the edges for a moment, while
    # the camera circles the bot (no flash, no red: a loss, not a punishment).
    out["race_lost.fx"] = effect(
        priority=2, max_instances=1,
        screens=[{"duration": 1.6, "saturation": -0.55, "vignette": 0.4, "exposure": -0.15,
                  "range": 1000.0}])

    # A round cleared: the next colour washes out from the player along the floor.
    for name, c in COLOURS.items():
        out[f"moment_round_{name}_ring.emitter"] = emitter(
            duration=0.05, rate=0.0, burst=1, max_particles=1, priority=2, speed=0.0,
            lifetime=0.7, size_start=0.6, size_end=7.0, color_start=lighter(c), color_end=c,
            alpha_end=0.0, curve="ease_out", intensity=2.5, sprite="ring",
            random_rotation=False)
        out[f"moment_round_{name}_sparks.emitter"] = emitter(
            duration=0.15, rate=0.0, burst=30, max_particles=32, priority=2, shape="ring",
            radius=0.4, cone_angle=25.0, direction=[0.0, 1.0, 0.0], speed=3.2,
            speed_variation=0.4, lifetime=0.8, lifetime_variation=0.3, gravity=0.6, drag=1.5,
            size_start=0.07, size_end=0.015, color_start=lighter(c, 0.4), color_end=c,
            curve="ease_in", intensity=2.5, sprite="spark", stretch=0.04, world_space=True)
        out[f"round_{name}.fx"] = effect(
            priority=2, max_instances=1,
            emitters=[{"emitter": f"fx/moment_round_{name}_ring.emitter.json",
                       "offset": [0.0, 0.05, 0.0]},
                      {"emitter": f"fx/moment_round_{name}_sparks.emitter.json",
                       "offset": [0.0, 0.05, 0.0]}],
            lights=[{"duration": 0.8, "color": c, "intensity": 4.0, "range": 7.0,
                     "offset": [0.0, 1.0, 0.0]}],
            shakes=[{"strength": 0.06, "duration": 0.3, "range": 12.0}],
            screens=[{"duration": 0.5, "flash": 0.15, "flash_color": c, "range": 12.0}])

    # The win: three bursts with trails, violet then gold then violet.
    for name, c0, c1 in (("violet", [1.0, 0.6, 1.0], COLOURS["violet"]),
                         ("gold", [1.0, 0.95, 0.7], COLOURS["yellow"])):
        out[f"moment_win_{name}.emitter"] = emitter(
            duration=0.1, rate=0.0, burst=26, max_particles=26, priority=2, shape="sphere",
            radius=0.1, cone_angle=180.0, speed=2.6, speed_variation=0.25, lifetime=1.0,
            lifetime_variation=0.3, gravity=0.5, drag=1.4, size_start=0.1, size_end=0.02,
            color_start=c0, color_end=c1, intensity=3.0, sprite="spark", trail="particles",
            trail_time=0.25, trail_width=0.05, world_space=True)
    out["win_burst.fx"] = effect(
        priority=2, max_instances=1,
        emitters=[{"emitter": "fx/moment_win_violet.emitter.json", "offset": [0.0, 2.2, 0.0]},
                  {"emitter": "fx/moment_win_gold.emitter.json", "at": 0.35,
                   "offset": [-0.9, 2.6, 0.4]},
                  {"emitter": "fx/moment_win_violet.emitter.json", "at": 0.7,
                   "offset": [0.9, 2.4, -0.4]}],
        lights=[{"duration": 1.4, "color": COLOURS["violet"], "intensity": 3.0, "range": 7.0,
                 "offset": [0.0, 2.0, 0.0]}],
        screens=[{"duration": 0.6, "flash": 0.12, "flash_color": [1.0, 0.85, 1.0],
                  "exposure": 0.2, "range": 12.0}])
    return out


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder = os.path.join(sys.argv[1], "content", "fx")
    for name, doc in files().items():
        path = os.path.join(folder, name + ".json")
        with open(path, "w") as f:
            f.write(json.dumps(doc, indent=2) + "\n")
        print(path)


if __name__ == "__main__":
    main()
