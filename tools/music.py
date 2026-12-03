#!/usr/bin/env python3
"""Coin Rush's music and stingers (docs/polish-plan.md step S6), synthesised (no samples, no
licences): a dark synth track for the spaceship deck, placeholders until real music.

  content/music/run_intro.wav    2 bars: the pad and the bass fade in
  content/music/run_loop.wav     8 bars at 100 BPM (19.2 s), loops without a seam: kick on 1 and
                                 3, ticking hats, a pulsing sub bass, a slow pad, a cold arpeggio
                                 (A minor: Am - F - C - E)
  content/music/round_clear.wav  stinger: a bright rising arpeggio (a round cleared)
  content/music/caught.wav       stinger: a falling, detuned hit (a hunter got you)
  content/music/win.wav          stinger: a short major fanfare (all five rounds)

44.1 kHz, 16-bit mono, peak -3 dBFS. Deterministic (fixed noise seed).
  python3 games/coin-rush/tools/music.py games/coin-rush
  python3 games/coin-rush/tools/music.py games/coin-rush --out DIR
Needs numpy."""
import os, sys, wave

import numpy as np

RATE = 44100
PEAK = 0.7
BPM = 100
BEAT = 60.0 / BPM
BAR = 4 * BEAT
rng = np.random.default_rng(11)

A = 440.0


def note(name):
    """'A2', 'C#4', ... -> Hz."""
    names = {"C": -9, "C#": -8, "D": -7, "D#": -6, "E": -5, "F": -4, "F#": -3, "G": -2,
             "G#": -1, "A": 0, "A#": 1, "B": 2}
    pitch, octave = name[:-1], int(name[-1])
    return A * 2 ** ((names[pitch] + 12 * (octave - 4)) / 12)


def lowpass(x, k):
    y = np.empty_like(x)
    acc = 0.0
    for i in range(len(x)):
        acc += k * (x[i] - acc)
        y[i] = acc
    return y


def saw(f, t, detune=0.0):
    p = (f * (1 + detune) * t) % 1.0
    return 2 * p - 1


def env_ad(n, attack, decay):
    t = np.arange(n) / RATE
    return np.clip(t / max(attack, 1e-4), 0, 1) * np.exp(-t / decay)


def place(buf, sig, at, wrap):
    """Adds `sig` at sample `at`; with `wrap` what runs past the end comes in at the start."""
    end = at + len(sig)
    if end <= len(buf):
        buf[at:end] += sig
        return
    cut = len(buf) - at
    buf[at:] += sig[:cut]
    if wrap:
        rest = sig[cut:]
        buf[:len(rest)] += rest


# Am - F - C - E, two bars each: root (bass), pad chord, arpeggio notes.
CHORDS = [
    ("A1", ["A3", "C4", "E4"], ["A4", "C5", "E5", "C5"]),
    ("F1", ["F3", "A3", "C4"], ["F4", "A4", "C5", "A4"]),
    ("C2", ["E3", "G3", "C4"], ["G4", "C5", "E5", "C5"]),
    ("E1", ["E3", "G#3", "B3"], ["E4", "G#4", "B4", "G#4"]),
]


def kick():
    n = int(0.35 * RATE)
    t = np.arange(n) / RATE
    f = 45 + 90 * np.exp(-t * 30)
    return np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t * 9)


def hat():
    n = int(0.06 * RATE)
    x = rng.uniform(-1, 1, n)
    x = x - lowpass(x, 0.35)  # Bright: high-passed noise.
    return x * np.exp(-np.arange(n) / RATE * 70) * 0.25


def bass_note(f, length):
    n = int(length * RATE)
    t = np.arange(n) / RATE
    x = saw(f, t) + 0.5 * np.sin(2 * np.pi * f * t)
    return lowpass(x * env_ad(n, 0.005, 0.18), 0.06) * 1.2


def pluck(f, length):
    n = int(length * RATE)
    t = np.arange(n) / RATE
    x = np.sign(np.sin(2 * np.pi * f * t)) * 0.6 + saw(f, t, 0.004) * 0.4
    return lowpass(x * env_ad(n, 0.003, 0.12), 0.18) * 0.22


def pad(chord, length, n_total=None):
    n = int(length * RATE)
    t = np.arange(n) / RATE
    x = sum(saw(note(c), t, d) for c in chord for d in (-0.003, 0.003))
    return x


def track(bars, intro=False):
    n = int(round(bars * BAR * RATE))
    drums = np.zeros(n)
    bass = np.zeros(n)
    arp = np.zeros(n)
    pads = np.zeros(n)
    for bar in range(bars):
        root, chord, notes = CHORDS[(bar // 2) % 4]
        start = bar * BAR
        pads[int(start * RATE):int(start * RATE) + int(BAR * RATE)] += pad(chord, BAR)[:n - int(start * RATE)]
        for eighth in range(8):
            at = int((start + eighth * BEAT / 2) * RATE)
            f = note(root) * (2 if eighth % 4 == 3 else 1)  # An octave hop pulls it along.
            place(bass, bass_note(f, BEAT / 2 * 1.4), at, not intro)
            if not intro:
                place(drums, hat() * (1.0 if eighth % 2 else 0.5), at, True)
        if not intro:
            for beat in (0, 2):
                place(drums, kick(), int((start + beat * BEAT) * RATE), True)
            for six in range(16):  # Sixteenths, up and down the chord.
                at = int((start + six * BEAT / 4) * RATE)
                place(arp, pluck(note(notes[six % 4]), BEAT * 0.6), at, True)
    # The pad: slow and dark (filtered twice round, so the loop has no seam).
    if intro:
        pads = lowpass(pads, 0.02)
    else:
        pads = lowpass(np.concatenate([pads, pads]), 0.02)[n:]
    mix = drums + bass + arp + pads * 0.12
    if intro:  # Fade the pad and bass in over the two bars.
        mix *= np.linspace(0.0, 1.0, n) ** 1.5
    return mix


def stinger(notes, step, length, falling=False):
    n = int(length * RATE)
    out = np.zeros(n)
    for i, name in enumerate(notes):
        at = int(i * step * RATE)
        m = n - at
        t = np.arange(m) / RATE
        f = note(name)
        if falling:
            f = f * np.exp(-t * 0.9)
            ph = 2 * np.pi * np.cumsum(f) / RATE
            x = np.sin(ph) + 0.6 * np.sin(ph * 1.012) + 0.4 * np.sign(np.sin(ph * 0.5))
        else:
            x = np.sin(2 * np.pi * f * t) + 0.4 * saw(f, t, 0.003) + 0.2 * np.sin(4 * np.pi * f * t)
        out[at:] += x * env_ad(m, 0.004, 0.35 if not falling else 0.6)
    if falling:  # A burst of noise under the hit.
        m = int(0.4 * RATE)
        out[:m] += lowpass(rng.uniform(-1, 1, m), 0.1) * np.exp(-np.arange(m) / RATE * 8) * 1.5
    tail = np.clip((n - np.arange(n)) / (0.15 * RATE), 0, 1)
    return lowpass(out, 0.4) * tail


def files():
    return {
        "run_intro": track(2, intro=True),
        "run_loop": track(8),
        "round_clear": stinger(["E5", "A5", "C6", "E6"], 0.07, 1.1),
        "caught": stinger(["A3", "D#3"], 0.0, 1.4, falling=True),
        "win": stinger(["C5", "E5", "G5", "C6", "G5", "C6", "E6"], 0.11, 2.4),
    }


def save(path, x, peak_of=None):
    """`peak_of`: scale by another signal's peak (the intro at the loop's level)."""
    x = np.asarray(x, dtype=np.float64)
    ref = x if peak_of is None else peak_of
    x = np.clip(x / max(1e-9, np.max(np.abs(ref))) * PEAK, -1.0, 1.0)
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
    out = os.path.join(args[0], "content", "music")
    if "--out" in args:
        out = args[args.index("--out") + 1]
    made = files()
    for name, x in made.items():
        same_level = made["run_loop"] if name == "run_intro" else None
        save(os.path.join(out, name + ".wav"), x, same_level)


if __name__ == "__main__":
    main()
