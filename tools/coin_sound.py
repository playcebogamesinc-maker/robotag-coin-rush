#!/usr/bin/env python3
"""Coin Rush's coin pickup sound (docs/coins.md "Pickup"): a short, bright two-note chime.

  content/sounds/coin.wav: 44.1 kHz, 16-bit mono, about 0.45 s

Two quick notes a fifth apart (E6 then B6), each a small bell: the fundamental, soft 2nd and
3rd harmonics and one inharmonic partial (2.76x, like a struck metal disc) that dies fast, so
it rings like a coin and not like a beep. A 2 ms attack and a tiny filtered-noise tick at the
start give it a "pick" without a click. The second note rings out; the whole sound stays short
because coins come every 3 m (two or three a second at full speed).

Synthesised, no samples: deterministic (fixed noise seed), so rerunning gives the same file.
The wav is committed (content); rerun only to change it:
  python3 games/coin-rush/tools/coin_sound.py games/coin-rush
Needs numpy."""
import os, sys, wave

import numpy as np

RATE = 44100
LENGTH = 0.45       # Seconds.
PEAK = 0.7          # Peak level (0..1): headroom for several coins at once.

# (start s, frequency Hz, decay time constant s, level)
NOTES = [
    (0.000, 1318.5, 0.045, 0.75),   # E6: the short pick-up note.
    (0.060, 1975.5, 0.130, 1.00),   # B6: rings out.
]
# Partials of each note: (frequency ratio, level, decay factor: 1 = the note's own decay).
PARTIALS = [(1.0, 1.0, 1.0), (2.0, 0.30, 0.7), (3.0, 0.10, 0.5), (2.76, 0.14, 0.35)]
ATTACK = 0.002


def note(t, start, freq, tau, level):
    local = t - start
    on = local >= 0.0
    local = np.where(on, local, 0.0)
    attack = np.clip(local / ATTACK, 0.0, 1.0)
    out = np.zeros_like(t)
    for ratio, amp, decay in PARTIALS:
        out += amp * np.sin(2.0 * np.pi * freq * ratio * local) * np.exp(-local / (tau * decay))
    return np.where(on, out * attack * level, 0.0)


def tick(t):
    # A 6 ms burst of noise, high-passed by a first difference and faded out: the "pick".
    rng = np.random.default_rng(7)
    noise = rng.standard_normal(t.shape)
    noise = np.diff(noise, prepend=0.0)
    return noise * np.exp(-t / 0.0015) * 0.08


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    t = np.arange(int(RATE * LENGTH)) / RATE
    signal = tick(t)
    for start, freq, tau, level in NOTES:
        signal += note(t, start, freq, tau, level)
    # The first note stops ringing under the second (a hand-off, no smear of two pitches).
    first_end = NOTES[1][0]
    duck = np.where(t < first_end, 1.0, np.exp(-(t - first_end) / 0.012))
    signal -= note(t, *NOTES[0]) * (1.0 - duck)
    # A 20 ms fade at the end: no click when the clip stops.
    fade = np.clip((LENGTH - t) / 0.02, 0.0, 1.0)
    signal *= fade
    signal *= PEAK / np.max(np.abs(signal))
    pcm = (signal * 32767.0).astype("<i2")

    path = os.path.join(root, "content", "sounds", "coin.wav")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    print(f"wrote {path} ({len(pcm) / RATE:.2f} s, {os.path.getsize(path) // 1024} KB)")


if __name__ == "__main__":
    main()
