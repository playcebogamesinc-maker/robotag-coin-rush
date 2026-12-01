#!/usr/bin/env python3
"""Coin Rush's platform buttons (docs/platforms.md): the pads on the rails the player rolls over
to light up. Look: a Clash of Clans TH9 wall laid flat, i.e. dark purple stone blocks on both
sides of the track, a gold frame with gold corner spikes, light strips along the track and a
glowing plate in the groove (Vlad's pick, option A, project files coin-rush/platforms/).

Writes (rerun only to change them; the files are committed):
  content/models/platform/platform.glb    stone + gold, one material slot, vertex colours
  content/models/platform/platform_glow.glb  the parts that light up, one material slot
  content/materials/platform.material.json   unlit, light painted into the vertex colours
  content/materials/platform_off.material.json   glow parts while off (dull bronze glass)
  content/materials/platform_<round>.material.json   emissive glow per round colour
  content/fx/platform_<round>.emitter.json / .fx.json   the light-up burst per round colour
  content/prefabs/platform.prefab.json    body + glow child (off)

Draws: every platform is the same two meshes, so the engine instances them (M25): one draw for
all bodies, one per glow material in view (off + the round colour).

Unlit with painted light, like the coins: platforms are spawned by code (not in the bake) and
the probes along the rails are coarse; the light is painted from above (tops bright, sides
darker, a dark foot where blocks meet the floor), so it reads the same for any rail direction.

Size: 1.0 m across, 0.76 m long, 0.29 m to the spike tips.
Space: the origin is the rail's centre line at the platform's middle = the groove floor, where
the wheel rides (RailNetwork profile "grooved", ride height 0); the track runs along Z; the
floor is RAIL_Y below. Track (tools/environment.py RAILWAY): groove 0.26 m, lips 0.07 m up to
+0.06, feet 0.06 m: the track is 0.52 m across and nothing of the platform touches it except
the plate in the groove (5 mm) and the gold sills across the lips.

  python3 games/coin-rush/tools/platform.py games/coin-rush
Needs numpy."""
import json, math, os, struct, sys

import numpy as np

RAIL_Y = 0.12           # Rail centre line above the floor (tools/environment.py).
FLOOR = -RAIL_Y         # Floor in platform space.
LIP_TOP = 0.06          # Lip tops above the centre line.

# ---- Colours (linear 0..1, before painted light) ----
STONE = (0.22, 0.165, 0.28)         # Dark purple stone (TH9 walls).
STONE_JITTER = 0.07                # +- per block.
GOLD = (1.0, 0.66, 0.16)
GOLD_DARK = (0.55, 0.32, 0.07)
GLOW = (1.0, 1.0, 1.0)             # Glow mesh: white, the material gives the colour.
# The rounds (code/core/coins.hpp levels): yellow first, then the coin order.
ROUNDS = {
    "yellow": (1.0, 0.78, 0.22),
    "green":  (0.30, 1.0, 0.45),
    "blue":   (0.30, 0.55, 1.0),
    "red":    (1.0, 0.32, 0.16),
    "violet": (0.78, 0.40, 1.0),
}
OFF_COLOUR = (0.30, 0.22, 0.17)    # Unlit glass while off: dull, warm.


# ---- Mesh building: flat-shaded faces, each with its own vertices ----
class Mesh:
    def __init__(self):
        self.pos, self.nor, self.col, self.idx = [], [], [], []

    def face(self, pts, colour, light=True):
        pts = [np.asarray(p, float) for p in pts]
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        n = n / (np.linalg.norm(n) + 1e-12)
        base = len(self.pos)
        for p in pts:
            self.pos.append(p); self.nor.append(n)
            self.col.append(paint(colour, n, p[1]) if light else np.asarray(colour, float))
        for i in range(1, len(pts) - 1):
            self.idx += [base, base + i, base + i + 1]

    def check_outward(self, first, centre):
        """Front faces are counter-clockwise seen from outside (the engine culls back faces):
        every face made since index `first` must point away from its part's centre."""
        for i in range(first, len(self.idx), 3):
            a, b, c = (self.pos[k] for k in self.idx[i:i + 3])
            n = np.cross(b - a, c - a)
            assert np.dot(n, (a + b + c) / 3 - centre) > 0, "a face points inwards"

    def box(self, x0, x1, y0, y1, z0, z1, colour, bevel=0.0, light=True, bottom=False):
        """Axis box (CCW faces seen from outside); bevel chamfers the top edges."""
        def ring(y, b):
            return [(x0 + b, y, z1 - b), (x1 - b, y, z1 - b), (x1 - b, y, z0 + b), (x0 + b, y, z0 + b)]
        first = len(self.idx)
        lo, mid = ring(y0, 0), ring(y1 - bevel, 0)
        self.walls(lo, mid, colour, light)
        top = ring(y1, bevel)
        if bevel:
            self.walls(mid, top, colour, light)
        self.face(top, colour, light)
        if bottom:
            self.face(lo[::-1], colour, light)
        self.check_outward(first, np.array(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)))

    def walls(self, lo, hi, colour, light):
        n = len(lo)
        for i in range(n):
            j = (i + 1) % n
            self.face([lo[i], lo[j], hi[j], hi[i]], colour, light)

    def pyramid(self, cx, cz, y0, half, h, colour):
        b = [(cx - half, y0, cz + half), (cx + half, y0, cz + half),
             (cx + half, y0, cz - half), (cx - half, y0, cz - half)]
        top = (cx, y0 + h, cz)
        first = len(self.idx)
        for i in range(4):
            self.face([b[i], b[(i + 1) % 4], top], colour)
        self.check_outward(first, np.array((cx, y0 + h / 3, cz)))


def paint(colour, n, y):
    """Light painted into a vertex colour: from above, sides a little darker, dark at the floor."""
    c = np.asarray(colour, float)
    light = 0.55 + 0.45 * max(n[1], 0.0) + 0.12 * abs(n[0]) * 0.0
    if n[1] < 0.2:                           # Side faces: lighter higher up (fake bounce).
        light = 0.62 + 0.25 * np.clip((y - FLOOR) / 0.3, 0, 1)
    foot = 0.55 + 0.45 * np.clip((y - FLOOR) / 0.06, 0, 1)   # Contact darkening at the floor.
    gold = c[0] > 0.5 and c[2] < 0.3
    if gold and n[1] > 0.3:                  # Gold tops/spike faces catch a highlight.
        light += 0.18
    return np.clip(c * light * foot, 0, 1)


def build(rng=None):
    """Option A. Returns (body, glow) meshes in platform space."""
    rng = rng or np.random.default_rng(9)
    body, glow = Mesh(), Mesh()
    f = FLOOR

    def stone():
        k = 1 + rng.uniform(-STONE_JITTER, STONE_JITTER)
        return tuple(np.clip(np.array(STONE) * k, 0, 1))

    # Sizes (Vlad, Dec 1 2026: "much smaller"): 1.0 m across, 0.76 m long. The stone can't come
    # closer to the rail than the track's edge (0.26 m) + a gap.
    X_IN, X_OUT = 0.29, 0.47        # Stone blocks, from the track side out.
    HALF = 0.36                     # Half the length along the track.
    H_STONE, H_GOLD = 0.13, 0.15    # Heights above the floor.
    for s in (-1, 1):
        # Two stone blocks per side, chamfered (the TH9 wall blocks).
        for zc in (-HALF / 2 + 0.01, HALF / 2 - 0.01):
            xa, xb = sorted((s * X_IN, s * X_OUT))
            body.box(xa, xb, f, f + H_STONE, zc - HALF / 2 + 0.02, zc + HALF / 2 - 0.02, stone(),
                     bevel=0.03)
        # Gold edge band along the outer side.
        xa, xb = sorted((s * X_OUT, s * (X_OUT + 0.03)))
        body.box(xa, xb, f, f + H_GOLD, -HALF, HALF, GOLD)
        # Gold corner posts with spikes.
        for zc in (-HALF + 0.035, HALF - 0.035):
            xc = s * (X_OUT + 0.015)
            body.box(xc - 0.045, xc + 0.045, f, f + H_GOLD + 0.02, zc - 0.045, zc + 0.045, GOLD,
                     bevel=0.012)
            body.pyramid(xc, zc, f + H_GOLD + 0.02, 0.045, 0.12, GOLD)
        # Gold sills at both ends of each side, from the track to the frame.
        for zc in (-HALF, HALF):
            xa, xb = sorted((s * 0.26, s * X_OUT))
            body.box(xa, xb, f, f + 0.025, zc - 0.02, zc + 0.02, GOLD)
        # The light strip facing the track (glow mesh), in a dark gold holder.
        xa, xb = sorted((s * 0.27, s * X_IN))
        body.box(xa, xb, f, f + 0.025, -HALF + 0.04, HALF - 0.04, GOLD_DARK)
        glow.box(xa, xb, f + 0.025, f + 0.11, -HALF + 0.04, HALF - 0.04, GLOW, light=False)
    # Gold sills over the track ends: across the lips and the groove.
    for zc in (-HALF, HALF):
        for s in (-1, 1):
            xa, xb = sorted((s * 0.13, s * 0.26))
            body.box(xa, xb, LIP_TOP, LIP_TOP + 0.01, zc - 0.02, zc + 0.02, GOLD)
        body.box(-0.13, 0.13, 0.0, 0.01, zc - 0.02, zc + 0.02, GOLD)
    # The plate in the groove the wheel rolls over: dark gold rim, glowing middle (1 cm up, so it
    # doesn't flicker against the groove floor).
    body.box(-0.13, 0.13, 0.0, 0.008, -HALF + 0.05, HALF - 0.05, GOLD_DARK)
    glow.box(-0.10, 0.10, 0.008, 0.012, -HALF + 0.08, HALF - 0.08, GLOW, light=False)
    return body, glow


# ---- glTF ----
def write_glb(path, mesh, slot, name):
    pos = [tuple(round(float(v), 5) for v in p) for p in mesh.pos]
    nor = [tuple(round(float(v), 5) for v in n) for n in mesh.nor]
    col = [tuple(float(v) for v in c) + (1.0,) for c in mesh.col]
    blob, views = bytearray(), []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    pv = view(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
    nv = view(b"".join(struct.pack("<3f", *n) for n in nor), 34962)
    cv = view(b"".join(struct.pack("<4f", *c) for c in col), 34962)
    iv = view(struct.pack(f"<{len(mesh.idx)}I", *mesh.idx), 34963)
    accessors = [
        {"bufferView": pv, "componentType": 5126, "count": len(pos), "type": "VEC3",
         "min": [min(p[k] for p in pos) for k in range(3)],
         "max": [max(p[k] for p in pos) for k in range(3)]},
        {"bufferView": nv, "componentType": 5126, "count": len(nor), "type": "VEC3"},
        {"bufferView": cv, "componentType": 5126, "count": len(col), "type": "VEC4"},
        {"bufferView": iv, "componentType": 5125, "count": len(mesh.idx), "type": "SCALAR"}]
    gltf = {"asset": {"version": "2.0", "generator": "coin-rush tools/platform.py"},
            "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "COLOR_0": 2},
                                        "indices": 3, "material": 0}]}],
            "materials": [{"name": slot, "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1]}}],
            "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    while len(blob) % 4:
        blob.append(0)
    out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob))
    out += struct.pack("<II", len(js), 0x4E4F534A) + js
    out += struct.pack("<II", len(blob), 0x004E4942) + bytes(blob)
    with open(path, "wb") as fh:
        fh.write(out)


def write_json(path, data, keep=False):
    if keep and os.path.exists(path):
        return
    with open(path, "w") as fh:
        json.dump(data, fh, indent=2)
        fh.write("\n")


def r3(c):
    return [round(float(v), 3) for v in c]


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    content = os.path.join(root, "content")
    models = os.path.join(content, "models", "platform")
    os.makedirs(models, exist_ok=True)
    body, glow = build()
    write_glb(os.path.join(models, "platform.glb"), body, "platform", "platform")
    write_glb(os.path.join(models, "platform_glow.glb"), glow, "platform_glow", "platform_glow")
    write_json(os.path.join(models, "platform.glb.import.json"),
               {"type": "model_import", "version": 1, "lods": 0,
                "materials": {"platform": "materials/platform.material.json"}})
    write_json(os.path.join(models, "platform_glow.glb.import.json"),
               {"type": "model_import", "version": 1, "lods": 0,
                "materials": {"platform_glow": "materials/platform_off.material.json"}})
    mats = os.path.join(content, "materials")
    # Unlit: the Look brightens unlit ~20% (like the coins), so base 0.85.
    write_json(os.path.join(mats, "platform.material.json"),
               {"type": "material", "version": 2, "family": "unlit", "base_color": [0.85, 0.85, 0.85]})
    write_json(os.path.join(mats, "platform_off.material.json"),
               {"type": "material", "version": 2, "family": "unlit", "base_color": r3(OFF_COLOUR)})
    fx = os.path.join(content, "fx")
    for name, c in ROUNDS.items():
        write_json(os.path.join(mats, f"platform_{name}.material.json"),
                   {"type": "material", "version": 2, "family": "emissive", "base_color": r3(c),
                    "intensity": 2.5, "hot_core": False})
        # Light-up burst: sparks rising from the pad, a ring flash, a short light.
        write_json(os.path.join(fx, f"platform_{name}_sparks.emitter.json"),
                   {"type": "emitter", "version": 1, "duration": 0.6, "rate": 30.0, "burst": 24,
                    "max_particles": 48, "priority": 1, "shape": "sphere", "radius": 0.45,
                    "cone_angle": 15.0, "direction": [0, 1, 0], "speed": 1.6,
                    "speed_variation": 0.5, "lifetime": 0.9, "lifetime_variation": 0.4,
                    "gravity": -0.05, "drag": 1.0, "size_start": 0.07, "size_end": 0.02,
                    "size_variation": 0.4, "color_start": r3(0.5 * np.array(c) + 0.5),
                    "color_end": r3(c), "alpha_start": 1.0, "alpha_end": 0.0,
                    "curve": "ease_out", "intensity": 2.5, "sprite": "glow"})
        write_json(os.path.join(fx, f"platform_{name}_ring.emitter.json"),
                   {"type": "emitter", "version": 1, "duration": 0.05, "rate": 0.0, "burst": 1,
                    "max_particles": 1, "priority": 2, "speed": 0.0, "lifetime": 0.35,
                    "size_start": 0.6, "size_end": 2.2, "color_start": r3(0.4 * np.array(c) + 0.6),
                    "color_end": r3(c), "curve": "ease_out", "intensity": 2.0, "sprite": "ring",
                    "random_rotation": False})
        write_json(os.path.join(fx, f"platform_{name}.fx.json"),
                   {"type": "effect", "version": 1, "priority": 1,
                    "emitters": [{"emitter": f"fx/platform_{name}_sparks.emitter.json",
                                  "offset": [0, 0.05, 0]},
                                 {"emitter": f"fx/platform_{name}_ring.emitter.json",
                                  "offset": [0, 0.1, 0]}],
                    "lights": [{"duration": 0.4, "color": r3(c), "intensity": 3.0, "range": 3.5,
                                "offset": [0, 0.5, 0]}]})
    # Prefab: the body with the glow as a child (off). Code swaps the glow's material.
    write_json(os.path.join(content, "prefabs", "platform.prefab.json"),
               {"type": "prefab", "version": 1, "entities": [
                   {"id": "e_c0150001", "name": "Platform", "components": {
                       "Mesh": {"mesh": "models/platform/platform.glb",
                                "material": "materials/platform.material.json"}}},
                   {"id": "e_c0150002", "name": "Glow", "parent": "e_c0150001", "components": {
                       "Mesh": {"mesh": "models/platform/platform_glow.glb",
                                "material": "materials/platform_off.material.json"}}}]},
               keep=True)
    print(f"platform.glb: {len(body.pos)} vertices, {len(body.idx) // 3} triangles; "
          f"platform_glow.glb: {len(glow.pos)} vertices, {len(glow.idx) // 3} triangles")


if __name__ == "__main__":
    main()
