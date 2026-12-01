#!/usr/bin/env python3
"""Coin Rush's coin (docs/coins.md): one small low-poly model and a texture per level.

  content/models/coin/coin.glb:       a 0.42 m minted coin: raised rim, bevelled edge, sunken
                                      field (a lathe, 32 sides, ~550 triangles, one material slot)
  content/textures/coin/coin_<level>.png: the face (top 256 px: rim with beads, an ankh in the
                                      middle, struck relief) and the milled edge (bottom 64 px)

The coins are drawn `unlit`: the tunnels have no sun and the coins move, so neither the bake nor
the probes light them. The light is painted into the texture instead, from above and in front
of the face, in the coin's own space; the coin turns on its upright axis, so "above" stays above
while it spins. No glow: the colours stay at or under 1 (no bloom).

Each level is an Egyptian precious material: gold, malachite, lapis, carnelian, amethyst. The
images are committed (content); rerun only to change them:
  python3 games/coin-rush/tools/coin.py games/coin-rush
Needs numpy and Pillow."""
import json, math, os, struct, sys

import numpy as np
from PIL import Image

# ---- Shape (metres). The coin's face looks along +Z; it spins around +Y. ----
R = 0.21            # Outer radius (0.42 m across).
SIDES = 32
# Lathe profile of the front half, centre to edge: (radius, z). The back mirrors it.
FIELD_R, FIELD_Z = 0.150, 0.012     # The sunken field the ankh is struck on.
RIM_IN, RIM_OUT, RIM_Z = 0.158, 0.188, 0.021   # The raised rim.
EDGE_Z = 0.010      # Half the height of the milled edge band.

# ---- Texture ----
FACE = 256          # Face image (the coin's radius = FACE / 2 px).
EDGE = 64           # Edge strip under it.
H_IMG = FACE + EDGE
LEVELS = {          # Colour ramps: shadow, middle, light, highlight (sRGB 0..255).
    "gold":      [(58, 30, 4), (190, 128, 22), (250, 206, 70), (255, 250, 210)],
    "malachite": [(6, 40, 26), (24, 118, 72), (84, 196, 128), (210, 255, 222)],
    "lapis":     [(10, 18, 66), (34, 66, 168), (88, 132, 232), (214, 230, 255)],
    "carnelian": [(62, 12, 6), (170, 46, 22), (234, 104, 58), (255, 214, 182)],
    "amethyst":  [(36, 12, 60), (112, 46, 168), (178, 110, 232), (240, 220, 255)],
}


def profile():
    """Front profile segments ((r0, z0), (r1, z1)) from the field's edge outwards."""
    pts = [(FIELD_R, FIELD_Z), (RIM_IN, RIM_Z), (RIM_OUT, RIM_Z), (R, EDGE_Z)]
    return list(zip(pts[:-1], pts[1:]))


def face_uv(x, y, back):
    u = 0.5 + (-x if back else x) / (2 * R)
    v = (0.5 - y / (2 * R)) * FACE / H_IMG
    return (u, v)


def build_mesh():
    pos, nor, uvs, idx = [], [], [], []

    def vert(p, n, t):
        pos.append(p); nor.append(n); uvs.append(t)
        return len(pos) - 1

    angles = [2 * math.pi * i / SIDES for i in range(SIDES + 1)]
    for side in (1, -1):
        back = side < 0
        # The field: a fan.
        c = vert((0.0, 0.0, side * FIELD_Z), (0.0, 0.0, side), face_uv(0, 0, back))
        ring = []
        for a in angles[:-1]:
            x, y = FIELD_R * math.cos(a), FIELD_R * math.sin(a)
            ring.append(vert((x, y, side * FIELD_Z), (0.0, 0.0, side), face_uv(x, y, back)))
        for i in range(SIDES):
            a, b = ring[i], ring[(i + 1) % SIDES]
            idx += [c, a, b] if side > 0 else [c, b, a]
        # Rim slope, rim top, bevel: strips with flat profile normals.
        for (r0, z0), (r1, z1) in profile():
            dr, dz = r1 - r0, z1 - z0
            ln = math.hypot(dr, dz)
            nr, nz = dz / ln, -dr / ln          # Outward normal of the profile segment.
            if nz < 0:
                nr, nz = -nr, -nz
            inner, outer = [], []
            for a in angles[:-1]:
                ca, sa = math.cos(a), math.sin(a)
                n = (nr * ca, nr * sa, side * nz)
                for r, z, out in ((r0, z0, inner), (r1, z1, outer)):
                    x, y = r * ca, r * sa
                    out.append(vert((x, y, side * z), n, face_uv(x, y, back)))
            for i in range(SIDES):
                j = (i + 1) % SIDES
                a, b, cc, d = inner[i], inner[j], outer[i], outer[j]
                idx += [a, cc, d, a, d, b] if side > 0 else [a, d, cc, a, b, d]
    # The milled edge band (its own UV strip, seam doubled).
    top, bot = [], []
    for i, a in enumerate(angles):
        ca, sa = math.cos(a), math.sin(a)
        u = i / SIDES
        top.append(vert((R * ca, R * sa, EDGE_Z), (ca, sa, 0.0), (u, FACE / H_IMG)))
        bot.append(vert((R * ca, R * sa, -EDGE_Z), (ca, sa, 0.0), (u, 1.0)))
    for i in range(SIDES):
        a, b, c, d = top[i], top[i + 1], bot[i], bot[i + 1]
        idx += [a, c, d, a, d, b]
    return pos, nor, uvs, idx


def write_glb(path, pos, nor, uvs, idx):
    blob, views = bytearray(), []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data),
                      "target": target})
        blob.extend(data)
        return len(views) - 1

    r = lambda t: tuple(round(v, 5) for v in t)
    pos, nor, uvs = [r(p) for p in pos], [r(n) for n in nor], [r(t) for t in uvs]
    pv = view(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
    nv = view(b"".join(struct.pack("<3f", *n) for n in nor), 34962)
    tv = view(b"".join(struct.pack("<2f", *t) for t in uvs), 34962)
    iv = view(struct.pack(f"<{len(idx)}I", *idx), 34963)
    accessors = [
        {"bufferView": pv, "componentType": 5126, "count": len(pos), "type": "VEC3",
         "min": [min(p[k] for p in pos) for k in range(3)],
         "max": [max(p[k] for p in pos) for k in range(3)]},
        {"bufferView": nv, "componentType": 5126, "count": len(nor), "type": "VEC3"},
        {"bufferView": tv, "componentType": 5126, "count": len(uvs), "type": "VEC2"},
        {"bufferView": iv, "componentType": 5125, "count": len(idx), "type": "SCALAR"}]
    gltf = {"asset": {"version": "2.0", "generator": "coin-rush tools/coin.py"},
            "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "coin"}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1,
                                                       "TEXCOORD_0": 2},
                                        "indices": 3, "material": 0}]}],
            "materials": [{"name": "coin", "pbrMetallicRoughness": {
                "baseColorFactor": [1, 0.8, 0.3, 1], "metallicFactor": 1.0,
                "roughnessFactor": 0.3}}],
            "buffers": [{"byteLength": len(blob)}], "bufferViews": views,
            "accessors": accessors}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    while len(blob) % 4:
        blob.append(0)
    out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob))
    out += struct.pack("<II", len(js), 0x4E4F534A) + js
    out += struct.pack("<II", len(blob), 0x004E4942) + bytes(blob)
    with open(path, "wb") as f:
        f.write(out)


# ---- Texture: a height field of the struck face, lit from above-front. ----

def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def box(x, y, cx, cy, hw, hh, soft=1.5):
    return (smoothstep(-soft, soft, hw - np.abs(x - cx)) *
            smoothstep(-soft, soft, hh - np.abs(y - cy)))


def ankh(x, y):
    """An ankh, 0..1 coverage, centred a little above the middle (px, y down)."""
    loop_cy, rx, ry, t = -27.0, 17.0, 23.0, 5.5     # The loop: an ellipse ring.
    d = np.sqrt((x / rx) ** 2 + ((y - loop_cy) / ry) ** 2)
    ring = smoothstep(-0.08, 0.04, 1.0 - np.abs(d - 1.0) * (rx / t) * 1.0)
    bar = box(x, y, 0.0, 2.0, 34.0, 5.5)            # The cross bar.
    # The stem widens downwards a little.
    w = 5.5 + (y - 8.0) * 0.06
    stem = smoothstep(-1.5, 1.5, w - np.abs(x)) * smoothstep(-1.5, 1.5, y - 2.0) * \
        smoothstep(-1.5, 1.5, 62.0 - y)
    # Flared bar ends.
    flare = box(x, y, 0.0, 2.0, 37.0, 7.5) * smoothstep(28.0, 34.0, np.abs(x))
    return np.clip(np.maximum.reduce([ring, bar, stem, flare]), 0.0, 1.0)


def blur(a, k):
    for _ in range(2):
        p = np.pad(a, k, mode="edge")
        acc = np.zeros_like(a)
        for d in range(-k, k + 1):
            acc += p[k + d:k + d + a.shape[0], k:k + a.shape[1]]
        a = acc / (2 * k + 1)
        p = np.pad(a, k, mode="edge")
        acc = np.zeros_like(a)
        for d in range(-k, k + 1):
            acc += p[k:k + a.shape[0], k + d:k + d + a.shape[1]]
        a = acc / (2 * k + 1)
    return a


def face_shading():
    """Light 0..1 of the face image and a highlight mask (FACE x FACE)."""
    s = FACE / (2 * R)                       # Pixels per metre.
    y, x = np.mgrid[0:FACE, 0:FACE].astype(np.float64) + 0.5
    x -= FACE / 2; y -= FACE / 2
    r = np.hypot(x, y) / s                   # Metres from the centre.
    # Profile height (metres), as the mesh has it.
    h = np.interp(r, [0, FIELD_R, RIM_IN, RIM_OUT, R, R + 0.02],
                  [FIELD_Z, FIELD_Z, RIM_Z, RIM_Z, EDGE_Z, EDGE_Z])
    # Beads on the rim, a fine ring inside the field, the ankh struck up.
    a = np.arctan2(y, x)
    bead_r = (RIM_IN + RIM_OUT) / 2 * s
    ang = (a % (2 * np.pi / 40)) - np.pi / 40
    bd = np.hypot(np.hypot(x, y) - bead_r, ang * bead_r)
    h += 0.003 * smoothstep(3.6, 1.2, bd)
    ring = np.abs(np.hypot(x, y) - 0.136 * s)
    h += 0.0015 * smoothstep(1.6, 0.4, ring)
    glyph = ankh(x, y * 1.0 + 0.0)
    h += 0.004 * blur(glyph, 1)
    # Normals from the height field (metres per pixel).
    gy, gx = np.gradient(h * s)
    n = np.stack([-gx, gy, np.ones_like(h)], axis=-1)     # Image y down -> object +Y up.
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    L = np.array([-0.25, 0.65, 0.72]); L /= np.linalg.norm(L)
    V = np.array([0.0, 0.0, 1.0])
    Hv = (L + V) / np.linalg.norm(L + V)
    diff = np.clip(n @ L, 0, 1)
    spec = np.clip(n @ Hv, 0, 1) ** 24
    # Soft occlusion in the creases (around the ankh, at the rim's foot).
    ao = np.clip(1.0 - (blur(h, 4) - h) * 900.0, 0.55, 1.0)
    # Metal sheen: a broad diagonal reflection band across the face.
    sheen = 0.5 + 0.5 * np.cos((x * 0.6 - y) / FACE * 2 * np.pi * 0.9 - 0.9)
    light = (0.04 + 0.66 * diff ** 1.6 + 0.3 * sheen ** 2) * ao
    return np.clip(light, 0, 1), np.clip(spec * 1.2, 0, 1)


def edge_shading():
    """The milled edge (EDGE rows x FACE columns): ridges across, lit from above (u = angle)."""
    v, u = np.mgrid[0:EDGE, 0:FACE].astype(np.float64) + 0.5
    theta = u / FACE * 2 * np.pi
    up = np.sin(theta)                       # The edge's normal y: up at the top of the coin.
    ridges = 0.5 + 0.5 * np.cos(u / FACE * 2 * np.pi * 96)
    across = 1.0 - 0.35 * (np.abs(v / EDGE - 0.5) * 2) ** 2
    light = (0.32 + 0.38 * np.clip(up, 0, 1) + 0.12 * ridges) * across
    spec = np.clip(up, 0, 1) ** 6 * ridges * 0.5
    return np.clip(light, 0, 1), spec


def ramp(light, spec, stops):
    c = np.array(stops, dtype=np.float64) / 255.0
    t = np.clip(light, 0, 1) * 2.0          # 0..1 shadow -> middle, 1..2 middle -> light.
    lo = np.where(t[..., None] < 1, c[0] + (c[1] - c[0]) * t[..., None],
                  c[1] + (c[2] - c[1]) * (t[..., None] - 1))
    return np.clip(lo + (c[3] - lo) * spec[..., None], 0, 1)


def write_textures(folder):
    fl, fs = face_shading()
    el, es = edge_shading()
    light = np.concatenate([fl, el], axis=0)
    spec = np.concatenate([fs, es], axis=0)
    for name, stops in LEVELS.items():
        rgb = ramp(light, spec, stops)
        img = Image.fromarray((rgb * 255 + 0.5).astype(np.uint8), "RGB")
        img.save(os.path.join(folder, f"coin_{name}.png"), optimize=True)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    content = os.path.join(root, "content")
    models = os.path.join(content, "models", "coin")
    textures = os.path.join(content, "textures", "coin")
    os.makedirs(models, exist_ok=True)
    os.makedirs(textures, exist_ok=True)
    pos, nor, uvs, idx = build_mesh()
    write_glb(os.path.join(models, "coin.glb"), pos, nor, uvs, idx)
    write_textures(textures)
    print(f"coin.glb: {len(pos)} vertices, {len(idx) // 3} triangles; "
          f"{len(LEVELS)} textures {FACE}x{H_IMG}")


if __name__ == "__main__":
    main()
