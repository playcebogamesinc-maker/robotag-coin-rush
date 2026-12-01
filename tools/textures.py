#!/usr/bin/env python3
"""Coin Rush's spaceship textures, made with numpy (docs/environment.md): tileable 512 px images
(each covers 2 x 2 m: materials use tiling 0.5), normal maps green-up.

  content/textures/env/panels.png (+ _n): light grey wall panels, 1 m wide, seams at y 0 / 2 / 4 m,
                                          a shallow inset and four bolts on each
  content/textures/env/plates.png (+ _n): 1 m floor plates (seams on whole metres, under the
                                          rails), corner bolts, a faint tread
  content/textures/env/hazard.png:        yellow / black stripes, 45 degrees, a little worn

The images are committed (content); rerun only to change them:
  python3 games/coin-rush/tools/textures.py games/coin-rush
Needs numpy and Pillow."""
import os, sys

import numpy as np
from PIL import Image

N = 512            # Pixels per side = 2 m.
PX = N / 2.0       # Pixels per metre.
SEED = 11


def noise(rng, scale, n=N):
    """Tileable fractal noise in about [-1, 1] (filtered in frequency space: the edges match)."""
    f = np.fft.fftfreq(n)
    r = np.sqrt(f[None, :] ** 2 + f[:, None] ** 2)
    r[0, 0] = 1.0
    amp = r ** -1.6 * (r > 1.0 / (scale * 4)) * np.exp(-(r * scale / 3.0) ** 2)
    w = rng.standard_normal((n, n)) + 1j * rng.standard_normal((n, n))
    out = np.real(np.fft.ifft2(w * amp))
    return out / (np.abs(out).max() + 1e-9)


def normal_map(height, strength):
    """Height (0..1) -> RGB normal map, OpenGL style (green up: +v is up the image)."""
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5 * strength
    dy = (np.roll(height, 1, axis=0) - np.roll(height, -1, axis=0)) * 0.5 * strength
    n = np.stack([-dx, -dy, np.ones_like(height)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return ((n * 0.5 + 0.5) * 255).round().astype(np.uint8)


def srgb(linear):
    linear = np.clip(linear, 0, 1)
    return np.where(linear <= 0.0031308, linear * 12.92, 1.055 * np.power(linear, 1 / 2.4) - 0.055) * 255


def save(path, rgb):
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").save(path, optimize=True)


def grid():
    y, x = np.mgrid[0:N, 0:N] + 0.5
    return x / PX, y / PX     # metres across the image


def edge_dist(u, size):
    """Distance (m) to the nearest seam of a grid of `size` m cells."""
    f = u % size
    return np.minimum(f, size - f)


def cell_tone(ix, iy, rng, spread):
    table = 1 + spread * (rng.random((16, 16)) * 2 - 1)
    return table[ix.astype(int) % 16, iy.astype(int) % 16]


def panels(rng):
    x, y = grid()
    ex, ey = edge_dist(x, 1.0), edge_dist(y, 2.0)
    seam = np.minimum(ex, ey)
    h = np.clip(seam / 0.012, 0, 1)                       # the gap between panels
    inset = (ex > 0.12) & (ey > 0.18)                      # a shallow recessed middle
    bev = np.clip(np.minimum(ex - 0.12, ey - 0.18) / 0.01, 0, 1)
    h = h * (1 - 0.25 * inset * bev)
    bx, by = x % 1.0, y % 2.0
    bolts = np.zeros_like(x, bool)
    for cx in (0.06, 0.94):
        for cy in (0.08, 1.92):
            bolts |= (bx - cx) ** 2 + (by - cy) ** 2 < 0.016 ** 2
    h = np.where(bolts, 1.15, h)
    tone = cell_tone(np.floor(x), np.floor(y / 2), rng, 0.05)
    n = noise(rng, 40) * 0.03 + noise(rng, 6) * 0.015
    grime = np.clip(1 - y / 2.0, 0, 1) ** 3 * 0.12       # a little darker at each panel's foot
    alb = 0.62 * tone * (1 + n) * (1 - grime)
    alb = np.where(seam < 0.012, 0.06, alb)
    alb = np.where(inset, alb * 0.93, alb)
    alb = np.where(bolts, 0.35, alb)
    col = srgb(np.stack([alb * 0.98, alb, alb * 1.02], -1))
    return col, normal_map(h, 3.0)


def plates(rng):
    x, y = grid()
    seam = np.minimum(edge_dist(x, 1.0), edge_dist(y, 1.0))
    h = np.clip(seam / 0.015, 0, 1)
    tread = ((np.abs(((x + y) * 18) % 1 - 0.5) < 0.12) & (np.abs(((x - y) * 18) % 1 - 0.5) < 0.12))
    h = h + 0.15 * tread
    bx, by = x % 1.0, y % 1.0
    bolts = np.zeros_like(x, bool)
    for cx in (0.07, 0.93):
        for cy in (0.07, 0.93):
            bolts |= (bx - cx) ** 2 + (by - cy) ** 2 < 0.018 ** 2
    h = np.where(bolts, 1.2, h)
    tone = cell_tone(np.floor(x), np.floor(y), rng, 0.08)
    n = noise(rng, 50) * 0.06 + noise(rng, 5) * 0.03
    alb = 0.3 * tone * (1 + n)
    alb = np.where(seam < 0.015, 0.03, alb)
    alb = np.where(bolts, 0.18, alb)
    col = srgb(np.stack([alb, alb * 1.01, alb * 1.04], -1))
    return col, normal_map(h, 2.5)


def hazard(rng):
    x, y = grid()
    stripe = ((x + y) / 0.4) % 1.0 < 0.5      # 0.4 m period: 10 per image along the diagonal
    wear = np.clip(noise(rng, 20) * 0.5 + noise(rng, 4) * 0.3, -1, 1)
    worn = wear > 0.55
    yellow = np.array([0.80, 0.52, 0.02])
    black = np.array([0.02, 0.02, 0.02])
    c = np.where(stripe[..., None], yellow, black)
    c = np.where(worn[..., None], np.array([0.22, 0.22, 0.23]), c)
    c = c * (1 + 0.06 * noise(rng, 8))[..., None]
    return srgb(c), None


def main():
    out = os.path.join(sys.argv[1], "content/textures/env")
    os.makedirs(out, exist_ok=True)
    for old in os.listdir(out):                 # the Egyptian stone (before Dec 2026)
        if old.split(".")[0].split("_")[0] in ("sandstone", "slabs", "glyphs"):
            os.remove(os.path.join(out, old))
    for name, fn in (("panels", panels), ("plates", plates), ("hazard", hazard)):
        rng = np.random.default_rng([SEED, len(name), ord(name[0])])
        col, nor = fn(rng)
        save(os.path.join(out, name + ".png"), col)
        if nor is not None:
            save(os.path.join(out, name + "_n.png"), nor)
            with open(os.path.join(out, name + "_n.png.texture.json"), "w") as f:
                f.write('{\n  "type": "texture",\n  "version": 1,\n  "kind": "normal"\n}\n')
        print(name, col.shape)


main()
