#!/usr/bin/env python3
"""Coin Rush's map and HUD icons (docs/map.md): white shapes with a dark outline that the UI
tints (tintColor), pre-rotated because the UI can't rotate images.

  python3 games/coin-rush/tools/map_icons.py
  -> content/ui/icons/marker_<0-7>.png  map arrowhead (player, hunters); k * 45 degrees
                                        clockwise from east (0 east, 2 south, 4 west, 6 north)
     content/ui/icons/turn_<up|right|down|left>.png  the HUD's next-turn arrow
Needs Pillow."""
import math
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "content", "ui", "icons")
SIZE = 64  # Pixels (drawn 4x larger, then shrunk for smooth edges).
SS = 4
OUTLINE = (20, 12, 5, 255)


def save(points, name, outline=6):
    big = SIZE * SS
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    pts = [(big / 2 + x * SS, big / 2 + y * SS) for x, y in points]
    d.polygon(pts, fill=(255, 255, 255, 255))
    d.line(pts + [pts[0]], fill=OUTLINE, width=outline * SS // 2, joint="curve")
    img.resize((SIZE, SIZE), Image.LANCZOS).save(os.path.join(OUT, name), optimize=True)


def turned(points, angle):
    c, s = math.cos(angle), math.sin(angle)
    return [(x * c - y * s, x * s + y * c) for x, y in points]


# Map marker: an arrowhead pointing east, centred on its middle.
MARKER = [(26, 0), (-18, -22), (-8, 0), (-18, 22)]
for k in range(8):
    save(turned([(x - 2, y) for x, y in MARKER], math.radians(45 * k)), f"marker_{k}.png")
# Next-turn block arrow pointing east.
TURN = [(26, 0), (2, -24), (2, -10), (-26, -10), (-26, 10), (2, 10), (2, 24)]
for name, a in (("right", 0), ("down", 90), ("left", 180), ("up", 270)):
    save(turned(TURN, math.radians(a)), f"turn_{name}.png", outline=5)
print("icons in", os.path.normpath(OUT))
