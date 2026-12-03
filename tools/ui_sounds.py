#!/usr/bin/env python3
"""Coin Rush's UI sounds (docs/polish-plan.md step S7), synthesised: a short, soft console
"tick" for every button (content/ui/style.tsx pressFeedback).

  content/sounds/ui/click.wav   44.1 kHz, 16-bit mono, 60 ms

  python3 games/coin-rush/tools/ui_sounds.py games/coin-rush
Needs numpy."""
import os, sys, wave

import numpy as np

RATE = 44100


def click():
    t = np.arange(int(0.06 * RATE)) / RATE
    tone = np.sin(2 * np.pi * 1800 * t) * np.exp(-t * 90) + 0.5 * np.sin(2 * np.pi * 900 * t) * np.exp(-t * 60)
    return tone * np.clip(t / 0.001, 0, 1)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = os.path.join(sys.argv[1], "content", "sounds", "ui", "click.wav")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    x = click()
    x = x / np.max(np.abs(x)) * 0.7
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print(path)


if __name__ == "__main__":
    main()
