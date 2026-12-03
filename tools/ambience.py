#!/usr/bin/env python3
"""Coin Rush's ambience (docs/polish-plan.md step S8), synthesised: the ship's hum, a quiet
loop under everything (AudioSource on the scene's Atmosphere entity, tools/environment.py).

  content/sounds/ambience/ship_hum.wav   4 s loop: a 50 Hz machine hum with its overtones, a
                                         soft air rush, one slow swell per loop

44.1 kHz, 16-bit mono, peak -3 dBFS; every partial makes whole cycles in 4 s and the noise is
filtered round the loop, so it repeats without a seam. Deterministic.
  python3 games/coin-rush/tools/ambience.py games/coin-rush
Needs numpy."""
import os, sys, wave

import numpy as np

RATE = 44100
LENGTH = 4.0


def loop_lowpass(x, k):
    y = np.empty(2 * len(x))
    acc = 0.0
    xx = np.concatenate([x, x])
    for i in range(len(xx)):
        acc += k * (xx[i] - acc)
        y[i] = acc
    return y[len(x):]


def ship_hum():
    t = np.arange(int(RATE * LENGTH)) / RATE
    hum = sum(a * np.sin(2 * np.pi * f * t) for f, a in ((50, 1.0), (100, 0.55), (150, 0.25),
                                                          (200, 0.12), (300, 0.06)))
    air = loop_lowpass(np.random.default_rng(3).uniform(-1, 1, len(t)), 0.03) * 4.0
    swell = 0.85 + 0.15 * np.sin(2 * np.pi * t / LENGTH)
    return (hum * 0.6 + air) * swell


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = os.path.join(sys.argv[1], "content", "sounds", "ambience", "ship_hum.wav")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    x = ship_hum()
    x = x / np.max(np.abs(x)) * 0.7
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print(path)


if __name__ == "__main__":
    main()
