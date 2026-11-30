#!/usr/bin/env python3
"""Coin Rush's HUD icons: white shapes the UI tints (tintColor), pre-rotated because the UI
can't rotate images.

  python3 games/coin-rush/tools/hud_icons.py
  -> content/ui/icons/turn_<up|right|down|left>.png  the next-turn arrow (dark outline)
     content/ui/icons/edge_<0-15>.png   a hunter badge's pointer (docs/markers.md): a wedge
                                        k * 22.5 degrees clockwise from up, 72 dp square, the
                                        badge (40 dp) sits in its middle
     content/ui/icons/hunter_head.png   the robot head inside a hunter badge
     content/ui/icons/ring_dashed.png   a hidden hunter's dashed rim (40 dp)
     content/ui/icons/glow.png          the danger glow: a soft white blob
Needs Pillow."""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "content", "ui", "icons")
SS = 4
OUTLINE = (20, 12, 5, 255)
WHITE = (255, 255, 255, 255)


def canvas(px):
    return Image.new("RGBA", (px * SS, px * SS), (0, 0, 0, 0))


def save(img, px, name):
    img.resize((px, px), Image.LANCZOS).save(os.path.join(OUT, name), optimize=True)


def turned(points, angle):
    c, s = math.cos(angle), math.sin(angle)
    return [(x * c - y * s, x * s + y * c) for x, y in points]


# Next-turn block arrow pointing east (64 px, shown at 30 dp).
TURN = [(26, 0), (2, -24), (2, -10), (-26, -10), (-26, 10), (2, 10), (2, 24)]
for name, a in (("right", 0), ("down", 90), ("left", 180), ("up", 270)):
    img = canvas(64)
    d = ImageDraw.Draw(img)
    pts = [(32 * SS + x * SS, 32 * SS + y * SS) for x, y in turned(TURN, math.radians(a))]
    d.polygon(pts, fill=WHITE)
    d.line(pts + [pts[0]], fill=OUTLINE, width=5 * SS // 2, joint="curve")
    save(img, 64, f"turn_{name}.png")

# Badge pointer: 72 dp drawn at 3 px per dp. A wedge from under the badge's rim to a tip 34 dp
# from the centre, k * 22.5 degrees clockwise from up.
P = 216
for k in range(16):
    img = canvas(P)
    d = ImageDraw.Draw(img)
    c = P * SS / 2
    a = math.radians(k * 22.5 - 90)  # Screen: 0 = right, + = clockwise.
    tip = (c + math.cos(a) * 34 * 3 * SS, c + math.sin(a) * 34 * 3 * SS)
    side = lambda s: (c + math.cos(a + s) * 17 * 3 * SS, c + math.sin(a + s) * 17 * 3 * SS)
    d.polygon([tip, side(0.62), side(-0.62)], fill=WHITE)
    save(img, P, f"edge_{k}.png")

# Robot head: rounded box, two eye holes, antenna (shown at 24 dp, 72 px).
H = 72
img = canvas(H)
d = ImageDraw.Draw(img)
S = lambda v: v * SS
d.line((S(36), S(22), S(36), S(10)), fill=WHITE, width=S(5))
d.ellipse((S(31), S(5), S(41), S(15)), fill=WHITE)
d.rounded_rectangle((S(10), S(22), S(62), S(62)), radius=S(13), fill=WHITE)
for ex in (24, 48):
    d.ellipse((S(ex - 6), S(36), S(ex + 6), S(50)), fill=(0, 0, 0, 0))
save(img, H, "hunter_head.png")

# Dashed rim: 40 dp at 3 px per dp, 3 dp thick, 14 dashes.
R = 120
img = canvas(R)
d = ImageDraw.Draw(img)
for i in range(14):
    a0 = 360 / 14 * i
    d.arc((S(2), S(2), S(R - 2), S(R - 2)), a0, a0 + 360 / 14 * 0.6, fill=WHITE, width=S(9))
save(img, R, "ring_dashed.png")

# Glow: a soft white blob (stretched by the UI). Colour = alpha (black where see-through):
# the UI blends as if premultiplied, so white see-through pixels would still show.
G = 128
mask = Image.new("L", (G, G), 0)
ImageDraw.Draw(mask).ellipse((24, 24, G - 24, G - 24), fill=255)
mask = mask.filter(ImageFilter.GaussianBlur(18))
img = Image.merge("RGBA", (mask, mask, mask, mask))
img.save(os.path.join(OUT, "glow.png"), optimize=True)
print("icons in", os.path.normpath(OUT))
