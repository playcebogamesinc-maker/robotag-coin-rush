#!/usr/bin/env python3
"""Coin Rush's robot sounds (docs/polish-plan.md step S2), synthesised (no samples): a
near-future electric set for the spaceship deck, in place of the engine sandbox's placeholders.

  content/sounds/robot/motor.wav         player motor loop: electric hum + soft servo whine
  content/sounds/robot/hunter_motor.wav  hunters' motor loop: lower, rougher, wobbling buzz
  content/sounds/robot/launch.wav        drives off: a servo spinning up
  content/sounds/robot/brake.wav         brakes: servo winding down + a short air hiss
  content/sounds/robot/clack.wav         rolls onto a junction: two metal knocks in the groove
  content/sounds/robot/turn.wav          turns around: a quick servo swivel up and down
  content/sounds/robot/bump.wav          two robots bump (the race's scuffle, in fx/tag_hit): a
                                         hollow body knock, a bright clank and a short scrape

44.1 kHz, 16-bit mono, peak -3 dBFS (loudness lives in the .sound.json). The loops are exactly
1 s with whole cycles of every partial, so they repeat without a click. Deterministic (fixed
noise seed): rerunning gives the same files.

  python3 games/coin-rush/tools/robot_sounds.py games/coin-rush          # -> content/sounds/robot
  python3 games/coin-rush/tools/robot_sounds.py games/coin-rush --out DIR
Needs numpy."""
import os, sys, wave

import numpy as np

RATE = 44100
PEAK = 0.7
rng = np.random.default_rng(7)


def timeline(length):
    return np.arange(int(RATE * length)) / RATE


def fade(n, attack=0.004, release=0.05):
    t = np.arange(n) / RATE
    a = np.clip(t / attack, 0, 1) if attack > 0 else 1.0
    r = np.clip((n / RATE - t) / release, 0, 1) if release > 0 else 1.0
    return a * r


def lowpass(x, k):
    y = np.empty_like(x)
    acc = 0.0
    for i, s in enumerate(x):
        acc += k * (s - acc)
        y[i] = acc
    return y


def sweep(f0, f1, length, curve=1.0):
    """Phase of a tone gliding from f0 to f1 Hz over `length` s."""
    n = int(RATE * length)
    f = f0 + (f1 - f0) * (np.arange(n) / n) ** curve
    return 2 * np.pi * np.cumsum(f) / RATE


def loop_lowpass(x, k):
    """Low-pass a loop: run the filter twice round and keep the second lap (no seam)."""
    return lowpass(np.concatenate([x, x]), k)[len(x):]


def loop_noise(n, k):
    return loop_lowpass(rng.uniform(-1, 1, n), k)


def motor():
    t = timeline(1.0)
    hum = sum(np.sin(2 * np.pi * 90 * h * t) / h ** 1.3 for h in range(1, 6))
    sub = 0.5 * np.sin(2 * np.pi * 45 * t)
    whine = 0.08 * np.sin(2 * np.pi * 1320 * t) * (0.7 + 0.3 * np.sin(2 * np.pi * 3 * t))
    hiss = 0.06 * loop_noise(len(t), 0.25)
    pulse = 0.85 + 0.15 * np.sin(2 * np.pi * 12 * t)
    return (hum + sub) * pulse + whine + hiss


def hunter_motor():
    t = timeline(1.0)
    # A square-ish buzz at 62 Hz, its brightness wobbling 4 times a second: reads as "not you".
    buzz = sum(np.sin(2 * np.pi * 62 * h * t) / h for h in range(1, 12, 2))
    growl = 0.4 * np.sin(2 * np.pi * 31 * t)
    wobble = 0.65 + 0.35 * np.sin(2 * np.pi * 4 * t)
    grit = 0.12 * loop_noise(len(t), 0.4) * wobble
    return loop_lowpass(buzz * wobble + growl, 0.18) + grit


def launch():
    p = sweep(140, 760, 0.38, 0.6)
    n = len(p)
    tone = np.sin(p) + 0.35 * np.sin(2 * p) + 0.15 * np.sin(3 * p)
    air = 0.25 * lowpass(rng.uniform(-1, 1, n), 0.3) * np.linspace(0.2, 1, n)
    return (tone + air) * fade(n, 0.01, 0.14)


def brake():
    p = sweep(820, 180, 0.42, 0.8)
    n = len(p)
    tone = 0.8 * (np.sin(p) + 0.3 * np.sin(2 * p)) * np.linspace(1, 0.3, n)
    hiss = np.zeros(n)
    m = int(0.22 * RATE)
    hiss[:m] = rng.uniform(-1, 1, m) * np.exp(-np.arange(m) / RATE * 14)
    hiss = hiss - lowpass(hiss, 0.12)  # High-passed: a puff of air, not a rumble.
    return (tone + 0.6 * hiss) * fade(n, 0.004, 0.12)


def clack():
    n = int(0.18 * RATE)
    out = np.zeros(n)
    for start, level in ((0.0, 1.0), (0.06, 0.7)):  # Front and back of the wheel over the joint.
        s = int(start * RATE)
        t = np.arange(n - s) / RATE
        knock = sum(a * np.sin(2 * np.pi * f * t) * np.exp(-t * d)
                    for f, a, d in ((420, 1.0, 45), (1130, 0.5, 70), (2710, 0.25, 110)))
        click = rng.uniform(-1, 1, n - s) * np.exp(-t * 400) * 0.6
        out[s:] += level * (knock + click)
    return out * fade(n, 0.001, 0.03)


def turn():
    n = int(0.3 * RATE)
    x = np.arange(n) / n
    f = 300 + 500 * np.sin(np.pi * x)  # Up and back down: the body swivels and settles.
    p = 2 * np.pi * np.cumsum(f) / RATE
    tone = (np.sin(p) + 0.3 * np.sin(2 * p)) * np.sin(np.pi * x) ** 0.7
    air = 0.3 * lowpass(rng.uniform(-1, 1, n), 0.2) * np.sin(np.pi * x)
    return (tone + air) * fade(n, 0.005, 0.05)


def bump():
    n = int(0.32 * RATE)
    t = np.arange(n) / RATE
    # A hollow body knock: a low tone that drops a little as it rings out.
    f = 150 * (1 + 0.35 * np.exp(-t * 40))
    knock = np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t * 22)
    # The shells clank: a few inharmonic metal partials, dying fast.
    clank = sum(a * np.sin(2 * np.pi * fr * t) * np.exp(-t * d)
                for fr, a, d in ((830, 0.5, 35), (1470, 0.35, 50), (2390, 0.2, 80)))
    # A short scrape as they slide apart.
    scrape = lowpass(rng.uniform(-1, 1, n), 0.25) * np.exp(-((t - 0.07) / 0.05) ** 2) * 0.35
    click = rng.uniform(-1, 1, n) * np.exp(-t * 500) * 0.5
    return (knock + clank + scrape + click) * fade(n, 0.001, 0.08)


# New sounds go at the end: the noise seed is shared, so the earlier files stay the same.
SOUNDS = {"motor": motor, "hunter_motor": hunter_motor, "launch": launch, "brake": brake,
          "clack": clack, "turn": turn, "bump": bump}


def save(path, x):
    x = np.asarray(x, dtype=np.float64)
    x = x / max(1e-9, np.max(np.abs(x))) * PEAK
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print(f"{path}: {len(x) / RATE:.2f} s")


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    out = os.path.join(args[0], "content", "sounds", "robot")
    if "--out" in args:
        out = args[args.index("--out") + 1]
    for name, make in SOUNDS.items():
        save(os.path.join(out, name + ".wav"), make())


if __name__ == "__main__":
    main()
