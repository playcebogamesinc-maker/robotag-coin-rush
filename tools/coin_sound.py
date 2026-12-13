#!/usr/bin/env python3
"""Coin Rush's coin pickup sound (docs/coins.md "Pickup"), synthesised (no samples).

  content/sounds/coin.wav: 44.1 kHz, 16-bit mono, under half a second

Several recipes; CHOSEN is the one the game uses. Each is short because coins come every 3 m
(two or three a second at full speed), starts with a 2 ms attack (no click) and ends with a
fade. Deterministic (fixed noise seed): rerunning gives the same file.

  chime    two quick bell notes a fifth apart (E6, B6), a metallic partial that dies fast
  ping     one bright bell (B6), very short: the lightest
  arcade   retro square-wave pair (B5, E6), softened: classic coin box
  clink    two small metal discs touching: inharmonic partials, a second quieter clink
  blip     a soft round pop whose pitch sweeps up (600 -> 1500 Hz)
  sparkle  quick rising arpeggio (C7, E7, G7), soft sine bells

The combo (Dec 13 2026, docs/coins.md "Pickup"): your coins taken in quick succession climb a
major scale, one step each, up to an octave. The same clip at 8 pitches = 8 sound documents
(content/sounds/coin_<n>.sound.json) and 8 effects (content/fx/coin_pickup_<n>.fx.json); the
game plays coin_pickup_<step>. The bot's coins: coin_bot.sound.json (lower, softer, heard from
where it is, 3D) in fx/coin_pickup_bot.fx.json. This script writes those documents too.

The wav is committed (content); rerun to change it:
  python3 games/coin-rush/tools/coin_sound.py games/coin-rush            # CHOSEN -> coin.wav
  python3 games/coin-rush/tools/coin_sound.py games/coin-rush --all DIR  # every recipe -> DIR
Needs numpy."""
import os, sys, wave

import numpy as np

CHOSEN = "blip"
RATE = 44100
PEAK = 0.7          # Peak level (0..1): headroom for several coins at once.
ATTACK = 0.002


def timeline(length):
    return np.arange(int(RATE * length)) / RATE


def envelope(t, start, tau):
    """0 before `start`, a 2 ms rise, then an exponential decay with time constant `tau`."""
    local = t - start
    on = local >= 0.0
    local = np.where(on, local, 0.0)
    return np.where(on, np.clip(local / ATTACK, 0.0, 1.0) * np.exp(-local / tau), 0.0), local


def bell(t, start, freq, tau, partials):
    """A struck tone: (ratio, level, decay factor) partials, each decaying at tau * factor."""
    out = np.zeros_like(t)
    for ratio, level, decay in partials:
        env, local = envelope(t, start, tau * decay)
        out += level * env * np.sin(2.0 * np.pi * freq * ratio * local)
    return out


BELL = [(1.0, 1.0, 1.0), (2.0, 0.30, 0.7), (3.0, 0.10, 0.5), (2.76, 0.14, 0.35)]


def tick(t, level=0.08):
    """A 6 ms burst of high noise: the "pick" at the start."""
    noise = np.diff(np.random.default_rng(7).standard_normal(t.shape), prepend=0.0)
    return noise * np.exp(-t / 0.0015) * level


def chime():
    t = timeline(0.45)
    first = bell(t, 0.0, 1318.5, 0.045, BELL) * 0.75
    hand_off = np.where(t < 0.06, 1.0, np.exp(-(t - 0.06) / 0.012))  # E6 stops under B6.
    return t, tick(t) + first * hand_off + bell(t, 0.06, 1975.5, 0.13, BELL)


def ping():
    t = timeline(0.3)
    return t, tick(t, 0.06) + bell(t, 0.0, 1975.5, 0.07, BELL)


def arcade():
    t = timeline(0.4)
    out = np.zeros_like(t)
    for start, freq, tau, length in [(0.0, 987.8, 0.5, 0.07), (0.07, 1318.5, 0.11, 1.0)]:
        env, local = envelope(t, start, tau)
        env = env * (local < length)
        # A square wave from its first five odd harmonics: retro but not harsh.
        wave_ = sum(np.sin(2 * np.pi * freq * k * local) / k for k in (1, 3, 5, 7, 9))
        out += env * wave_
    return t, out


def clink():
    t = timeline(0.35)
    disc = [(1.0, 1.0, 1.0), (2.32, 0.6, 0.6), (4.25, 0.35, 0.4), (6.63, 0.2, 0.3)]
    return t, (tick(t, 0.12) + bell(t, 0.0, 2350.0, 0.06, disc) +
               0.45 * bell(t, 0.055, 2620.0, 0.05, disc))


def blip():
    t = timeline(0.2)
    env, _ = envelope(t, 0.0, 0.045)
    freq = 600.0 + 900.0 * (1.0 - np.exp(-t / 0.03))  # Sweeps up fast, then settles.
    phase = 2.0 * np.pi * np.cumsum(freq) / RATE
    return t, env * (np.sin(phase) + 0.15 * np.sin(2.0 * phase))


def sparkle():
    t = timeline(0.45)
    soft = [(1.0, 1.0, 1.0), (2.0, 0.15, 0.6)]
    out = np.zeros_like(t)
    for i, freq in enumerate([2093.0, 2637.0, 3136.0]):
        out += bell(t, 0.045 * i, freq, 0.08 + 0.03 * i, soft) * (0.8 + 0.1 * i)
    return t, out


# Loudness trims after peak normalising (a square wave sounds much louder at the same peak).
GAIN = {"arcade": 0.5}

RECIPES = {"chime": chime, "ping": ping, "arcade": arcade, "clink": clink, "blip": blip,
           "sparkle": sparkle}


def render(name, path):
    t, signal = RECIPES[name]()
    length = t[-1] + 1.0 / RATE
    signal = signal * np.clip((length - t) / 0.02, 0.0, 1.0)  # 20 ms fade: no click at the end.
    signal = signal * PEAK * GAIN.get(name, 1.0) / np.max(np.abs(signal))
    pcm = (signal * 32767.0).astype("<i2")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    print(f"{name}: wrote {path} ({len(pcm) / RATE:.2f} s, {os.path.getsize(path) // 1024} KB)")


def main():
    args = sys.argv[1:]
    root = args[0] if args else os.path.join(os.path.dirname(__file__), "..")
    if "--all" in args:
        out = args[args.index("--all") + 1]
        for i, name in enumerate(RECIPES):
            render(name, os.path.join(out, f"{i + 1}_{name}.wav"))
        return
    render(CHOSEN, os.path.join(root, "content", "sounds", "coin.wav"))
    write_documents(root)


COMBO = [0, 2, 4, 5, 7, 9, 11, 12]  # Semitones: a major scale up to the octave.


def write_documents(root):
    import json

    def put(rel, doc):
        path = os.path.join(root, "content", rel)
        with open(path, "w") as f:
            f.write(json.dumps(doc, indent=2) + "\n")
        print(f"wrote {path}")

    for i, semis in enumerate(COMBO):
        put(f"sounds/coin_{i + 1}.sound.json", {
            "type": "sound", "version": 1, "clip": "sounds/coin.wav", "volume": 0.8,
            "pitch": round(2 ** (semis / 12), 4), "pitch_variation": 0.01, "spatial": False,
            "max_instances": 3})
        put(f"fx/coin_pickup_{i + 1}.fx.json", {
            "type": "effect", "version": 1, "priority": 1,
            "sounds": [{"sound": f"sounds/coin_{i + 1}.sound.json"}]})
    put("sounds/coin_bot.sound.json", {
        "type": "sound", "version": 1, "clip": "sounds/coin.wav", "volume": 0.45,
        "pitch": 0.75, "pitch_variation": 0.03, "min_distance": 3.0, "max_distance": 35.0,
        "max_instances": 2})
    put("fx/coin_pickup_bot.fx.json", {
        "type": "effect", "version": 1, "priority": 0,
        "sounds": [{"sound": "sounds/coin_bot.sound.json"}]})


if __name__ == "__main__":
    main()
