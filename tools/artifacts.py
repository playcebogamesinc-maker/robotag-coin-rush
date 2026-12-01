#!/usr/bin/env python3
"""The expedition's artifacts (milestone E2, docs/artifacts.md): their models, the pedestals they
stand on, their rarity glow and their HUD icons, placed on the labyrinth's pedestal dead ends.

  content/models/artifacts/<id>.glb     vase, scarab, mask, crown, anubis: low-poly, about
                                        0.5 m, base at the origin, colours as vertex colours
  content/models/artifacts/pedestals.glb  the nine stone pedestals (Static, baked)
  content/ui/icons/artifact_<id>.png    the HUD slot's picture of each (128 px)
  <out>/scene.json                      rt commands: layer "artifacts" with the pedestals and,
                                        per pedestal, "Artifact <item>" (the model, spinning)
                                        and "Artifact Glow <item>" (a LightShaft up from it in
                                        its rarity colour); per exit "Exit Light <n>" (daylight
                                        falling in at its end)

The artifacts are drawn `unlit` (materials/artifact.material.json): they move (spin, carried
over the robot) so neither the bake nor the probes light them, and the tunnels are dark. The
light is painted into the vertex colours instead (from above and in front, per face), like the
coin's texture. A fake looks like the real artifact of its rarity (code/core/artifacts.cpp
`item_info`); revealed, the game swaps in materials/artifact_fake.material.json (dull grey).

Run it after tools/maze_layout.py and tools/environment.py (the pedestals stand in the
alcoves behind the pedestal dead ends: maze_layout.py PEDESTAL_AT), from the engine root:
  python3 games/coin-rush/tools/artifacts.py games/coin-rush /tmp/art
  build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json /tmp/art/scene.json
Needs shapely (maze_layout.py) and Pillow."""
import json, math, os, struct, sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(__file__))
import maze_layout as ml  # noqa: E402

# ---- Colours (linear-ish RGB 0..1, before the painted light) ----
GOLD = (0.95, 0.68, 0.2)
GOLD_DARK = (0.62, 0.4, 0.1)
LAPIS = (0.12, 0.22, 0.62)
BLACK = (0.07, 0.065, 0.07)
CLAY = (0.72, 0.34, 0.16)
CLAY_DARK = (0.2, 0.09, 0.05)
CREAM = (0.92, 0.88, 0.76)
RED = (0.66, 0.14, 0.1)
WHITE = (0.95, 0.94, 0.9)
TURQUOISE = (0.2, 0.7, 0.66)

LIGHT = (0.35, 0.8, 0.5)  # Painted light direction (normalised below).
RARITY = {"vase": "common", "scarab": "common", "mask": "uncommon", "crown": "rare",
          "anubis": "legendary"}
# Fakes look like the real artifact of their rarity (code/core/artifacts.cpp item_info).
LOOKS = {"fake_common": "scarab", "fake_uncommon": "mask", "fake_rare": "crown",
         "fake_legendary": "anubis"}
GLOW = {"common": [0.9, 0.88, 0.82], "uncommon": [0.25, 0.95, 0.35],
        "rare": [0.25, 0.55, 1.0], "legendary": [1.0, 0.72, 0.15]}  # = rarity_color()

# The exits' daylight (a LightShaft from the ceiling down onto the robot's stop).
EXIT_TOP = 5.5
EXIT_LIGHT = {"color": [0.8, 0.9, 1.0], "intensity": 0.35, "size": [4.6, 5.5, 2.6], "fade": 0.4,
              "softness": 0.7}
PEDESTAL_TOP = 1.1   # The artifact stands on it, this high over the floor.
SPIN = 40.0          # Degrees per second on the pedestal.
SCALE = 1.35         # The models are drawn this much bigger (they read better next to the robot).


def norm(v):
    l = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / l for c in v)


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


class Mesh:
    """Flat-shaded triangles with a colour per face (front faces counter-clockwise)."""

    def __init__(self):
        self.tris = []  # (p0, p1, p2, colour)

    def poly(self, pts, colour):
        for i in range(1, len(pts) - 1):
            self.tris.append((pts[0], pts[i], pts[i + 1], colour))

    def box(self, mn, mx, colour, faces="xXyYzZ"):
        (x0, y0, z0), (x1, y1, z1) = mn, mx
        f = {
            "X": [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)],
            "x": [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
            "Y": [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)],
            "y": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
            "Z": [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
            "z": [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)]}
        for k in faces:
            self.poly(f[k], colour)

    def lathe(self, profile, colour, sides=12, cx=0.0, cz=0.0, sx=1.0, sz=1.0, spin=0.0):
        """Rings (radius, height, [colour]) bottom to top; radius 0 closes a pole. `sx` / `sz`
        squash it into an oval."""
        rings = []
        for p in profile:
            r, h = p[0], p[1]
            rings.append([(cx + sx * r * math.cos(spin + 2 * math.pi * k / sides), h,
                           cz + sz * r * math.sin(spin + 2 * math.pi * k / sides))
                          for k in range(sides)])
        for j in range(len(rings) - 1):
            a, b = rings[j], rings[j + 1]
            col = profile[j][2] if len(profile[j]) > 2 else colour
            # A step at one height faces up when it narrows (a top), down when it widens.
            flat = abs(profile[j][1] - profile[j + 1][1]) < 1e-9
            up = 1.0 if profile[j + 1][0] < profile[j][0] else -1.0
            for k in range(sides):
                k1 = (k + 1) % sides
                for tri in ([a[k], a[k1], b[k1]], [a[k], b[k1], b[k]]):
                    n = cross(sub(tri[1], tri[0]), sub(tri[2], tri[0]))
                    if dot(n, n) < 1e-14:
                        continue  # Degenerate (a pole).
                    m = tuple(sum(p[i] for p in tri) / 3 for i in range(3))
                    want = (0.0, up, 0.0) if flat else (m[0] - cx, 0.0, m[2] - cz)
                    if dot(n, want) < 0:
                        tri = [tri[0], tri[2], tri[1]]
                    self.tris.append((tri[0], tri[1], tri[2], col))
        if profile[0][0] > 0:
            self.poly(rings[0], profile[0][2] if len(profile[0]) > 2 else colour)
        if profile[-1][0] > 0:
            top = profile[-2][2] if len(profile[-2]) > 2 else colour
            self.poly(list(reversed(rings[-1])), top)

    def map(self, f):
        self.tris = [(f(a), f(b), f(c), col) for a, b, c, col in self.tris]
        return self

    def add(self, other):
        self.tris += other.tris
        return self


def lathe_out(profile, colour, sides=12, cx=0.0, cz=0.0, sx=1.0, sz=1.0, spin=0.0):
    m = Mesh()
    m.lathe(profile, colour, sides, cx, cz, sx, sz, spin)
    return m


# ---- The artifacts (metres, base on y = 0, front toward +z) ----
def vase():
    """Ancient Vase (Common): a terracotta amphora with a black painted band and handles."""
    m = lathe_out([(0.08, 0.0), (0.12, 0.03), (0.17, 0.12), (0.19, 0.2, CLAY_DARK),
                   (0.185, 0.27), (0.15, 0.36), (0.075, 0.43), (0.065, 0.5), (0.1, 0.54),
                   (0.0, 0.55)], CLAY, sides=14)
    for s in (-1, 1):  # Handles: shoulder to neck.
        m.box((s * 0.12 - 0.02, 0.4, -0.025), (s * 0.12 + 0.02, 0.49, 0.025), CLAY)
        x0, x1 = sorted((s * 0.13, s * 0.21))
        m.box((x0, 0.33, -0.025), (x1, 0.37, 0.025), CLAY)
        m.box((s * 0.2 - 0.02, 0.33, -0.025), (s * 0.2 + 0.02, 0.47, 0.025), CLAY)
        x0, x1 = sorted((s * 0.08, s * 0.2))
        m.box((x0, 0.46, -0.025), (x1, 0.49, 0.025), CLAY)
    return m


def scarab():
    """Golden Scarab (Common): a gold beetle on a lapis oval."""
    m = lathe_out([(0.2, 0.0), (0.2, 0.04), (0.0, 0.04)], LAPIS, sides=16, sz=1.25)
    shell = lathe_out([(0.15, 0.04), (0.15, 0.1), (0.12, 0.17), (0.06, 0.21), (0.0, 0.22)],
                      GOLD, sides=14, sz=1.3, cz=-0.03)
    m.add(shell)
    m.box((-0.1, 0.04, 0.12), (0.1, 0.12, 0.2), GOLD)               # Head plate.
    m.box((-0.06, 0.05, 0.2), (0.06, 0.1, 0.25), GOLD_DARK)        # Head.
    for s in (-1, 1):
        for z in (-0.12, 0.0, 0.1):  # Legs.
            x0, x1 = sorted((s * 0.13, s * 0.2))
            m.box((x0, 0.04, z - 0.015), (x1, 0.07, z + 0.015), GOLD_DARK)
    return m.map(lambda p: (p[0] * 1.25, p[1] * 1.25, p[2] * 1.25))


def mask():
    """Golden Mask (Uncommon): a pharaoh's face, the striped gold and lapis headdress."""
    m = Mesh()
    m.box((-0.24, 0.12, -0.12), (0.24, 0.5, 0.0), GOLD)             # Headdress back.
    for i in range(6):  # Stripes on the headdress' sides and top.
        y0 = 0.14 + i * 0.06
        col = LAPIS if i % 2 else GOLD
        m.box((-0.255, y0, -0.1), (-0.24, y0 + 0.06, 0.04), col, "x")
        m.box((0.24, y0, -0.1), (0.255, y0 + 0.06, 0.04), col, "X")
    m.box((-0.24, 0.5, -0.12), (0.24, 0.53, 0.04), GOLD)            # Top.
    for s in (-1, 1):  # The headdress' sides beside the face, down to the chest, striped.
        for i in range(10):
            y0 = 0.0 + i * 0.05
            w = 0.24 + 0.012 * min(i, 6)
            x0, x1 = sorted((s * 0.14, s * w))
            m.box((x0, y0, 0.0), (x1, y0 + 0.05, 0.07), LAPIS if i % 2 else GOLD)
    m.box((-0.15, 0.08, 0.0), (0.15, 0.46, 0.1), GOLD)              # Face.
    m.box((-0.17, 0.4, 0.0), (0.17, 0.5, 0.08), GOLD)               # Brow band.
    m.box((-0.022, 0.5, 0.06), (0.022, 0.58, 0.1), GOLD)            # Cobra on the brow.
    m.box((-0.03, 0.2, 0.1), (0.03, 0.31, 0.15), GOLD)              # Nose.
    for s in (-1, 1):  # Eyes and brows.
        x0, x1 = sorted((s * 0.03, s * 0.12))
        m.box((x0, 0.31, 0.1), (x1, 0.35, 0.11), WHITE)
        xi0, xi1 = sorted((s * 0.06, s * 0.09))
        m.box((xi0, 0.31, 0.1), (xi1, 0.35, 0.115), BLACK)
        m.box((x0, 0.37, 0.1), (x1, 0.39, 0.112), LAPIS)
    m.box((-0.06, 0.15, 0.1), (0.06, 0.18, 0.11), RED)              # Lips.
    m.box((-0.03, -0.06, 0.04), (0.03, 0.08, 0.1), LAPIS)           # Beard.
    m.box((-0.1, -0.06, -0.08), (0.1, 0.12, 0.0), GOLD_DARK)        # Neck.
    return m.map(lambda p: (p[0], p[1] + 0.06, p[2]))


def crown():
    """Pharaoh's Crown (Rare): the double crown, red outside, the white crown rising from it,
    a gold cobra on the front."""
    m = lathe_out([(0.16, 0.0, GOLD), (0.16, 0.03), (0.155, 0.17), (0.0, 0.17)], RED, sides=16)
    m.add(lathe_out([(0.115, 0.17), (0.11, 0.3), (0.08, 0.4), (0.05, 0.46), (0.06, 0.5),
                     (0.0, 0.51)], WHITE, sides=14))
    m.box((-0.12, 0.0, -0.165), (0.12, 0.34, -0.12), RED)            # The red crown's back.
    m.box((0.09, 0.15, 0.08), (0.11, 0.3, 0.1), GOLD)               # Its curl (stylised).
    m.box((-0.025, 0.04, 0.15), (0.025, 0.16, 0.19), GOLD)          # Cobra.
    m.box((-0.035, 0.13, 0.15), (0.035, 0.18, 0.2), GOLD)
    return m


def anubis():
    """Anubis Relic (Legendary): the black jackal lying on a gold shrine."""
    m = Mesh()
    m.box((-0.13, 0.0, -0.26), (0.13, 0.17, 0.26), GOLD)            # Shrine.
    m.box((-0.135, 0.06, -0.265), (0.135, 0.1, 0.265), LAPIS)       # Its band.
    m.box((-0.08, 0.17, -0.2), (0.08, 0.3, 0.1), BLACK)              # Body.
    m.box((-0.065, 0.17, 0.08), (0.065, 0.21, 0.24), BLACK)          # Front legs.
    m.box((-0.06, 0.26, 0.04), (0.06, 0.39, 0.13), BLACK)            # Neck.
    m.box((-0.08, 0.27, 0.0), (0.08, 0.31, 0.12), GOLD)              # Collar.
    m.box((-0.06, 0.37, 0.04), (0.06, 0.46, 0.16), BLACK)            # Head.
    m.box((-0.03, 0.37, 0.16), (0.03, 0.42, 0.26), BLACK)            # Snout.
    for s in (-1, 1):  # Ears: tall points, gold inside.
        x = s * 0.035
        m.poly([(x - 0.025, 0.46, 0.08), (x + 0.025, 0.46, 0.08), (x, 0.58, 0.07)], GOLD)
        m.poly([(x + 0.025, 0.46, 0.06), (x - 0.025, 0.46, 0.06), (x, 0.58, 0.07)], BLACK)
        xe0, xe1 = sorted((s * 0.06, s * 0.062))
        m.box((xe0, 0.41, 0.1), (xe1, 0.43, 0.13), GOLD)             # Eyes.
    m.box((-0.03, 0.2, -0.3), (0.03, 0.24, -0.2), BLACK)             # Tail.
    return m


MODELS = {"vase": vase, "scarab": scarab, "mask": mask, "crown": crown, "anubis": anubis}


def shade(n, colour):
    """The painted light: a soft key from above-front plus a little fill."""
    l = norm(LIGHT)
    k = 0.42 + 0.68 * max(0.0, dot(n, l)) + 0.12 * max(0.0, n[1])
    return tuple(min(1.0, c * k) for c in colour)


def write_glb(path, mesh, uv_scale=None, painted=True, slots=None):
    """One mesh. `slots`: {slot name: [tri indices]} (default one slot "artifact"). Vertex
    colours = the face colour with the painted light (or white: `painted` False)."""
    slots = slots or {"artifact": list(range(len(mesh.tris)))}
    blob, views, accessors, prims, mats = bytearray(), [], [], [], []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data),
                      "target": target})
        blob.extend(data)
        return len(views) - 1

    for si, (name, tri_ids) in enumerate(sorted(slots.items())):
        pos, nor, uvs, cols, idx = [], [], [], [], []
        for t in tri_ids:
            a, b, c, col = mesh.tris[t]
            n = norm(cross(sub(b, a), sub(c, a)))
            rgb = shade(n, col) if painted else (1.0, 1.0, 1.0)
            ax = max(range(3), key=lambda k: abs(n[k]))
            for p in (a, b, c):
                idx.append(len(pos))
                pos.append(tuple(round(v, 4) for v in p))
                nor.append(tuple(round(v, 4) for v in n))
                uv = (p[2], -p[1]) if ax == 0 else (p[0], p[2]) if ax == 1 else (p[0], -p[1])
                uvs.append(tuple(round(v * (uv_scale or 1.0), 4) for v in uv))
                cols.append(tuple(int(round(255 * max(0.0, min(1.0, v)))) for v in rgb) + (255,))
        pv = view(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
        nv = view(b"".join(struct.pack("<3f", *v) for v in nor), 34962)
        tv = view(b"".join(struct.pack("<2f", *v) for v in uvs), 34962)
        cv = view(b"".join(struct.pack("<4B", *v) for v in cols), 34962)
        iv = view(struct.pack(f"<{len(idx)}I", *idx), 34963)
        accessors += [
            {"bufferView": pv, "componentType": 5126, "count": len(pos), "type": "VEC3",
             "min": [min(p[k] for p in pos) for k in range(3)],
             "max": [max(p[k] for p in pos) for k in range(3)]},
            {"bufferView": nv, "componentType": 5126, "count": len(nor), "type": "VEC3"},
            {"bufferView": tv, "componentType": 5126, "count": len(uvs), "type": "VEC2"},
            {"bufferView": cv, "componentType": 5121, "normalized": True, "count": len(cols),
             "type": "VEC4"},
            {"bufferView": iv, "componentType": 5125, "count": len(idx), "type": "SCALAR"}]
        a = len(accessors) - 5
        prims.append({"attributes": {"POSITION": a, "NORMAL": a + 1, "TEXCOORD_0": a + 2,
                                     "COLOR_0": a + 3}, "indices": a + 4, "material": si})
        mats.append({"name": name, "pbrMetallicRoughness": {
            "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.0,
            "roughnessFactor": 0.9}})
    gltf = {"asset": {"version": "2.0", "generator": "coin-rush tools/artifacts.py"},
            "scene": 0, "scenes": [{"nodes": [0]}],
            "nodes": [{"mesh": 0, "name": os.path.basename(path)[:-4]}],
            "meshes": [{"primitives": prims}], "materials": mats,
            "buffers": [{"byteLength": len(blob)}], "bufferViews": views,
            "accessors": accessors}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    while len(blob) % 4:
        blob.append(0)
    out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob))
    out += struct.pack("<II", len(js), 0x4E4F534A) + js
    out += struct.pack("<II", len(blob), 0x004E4942) + bytes(blob)
    open(path, "wb").write(out)
    return len(mesh.tris)


def icon(mesh, path, size=128):
    """The HUD slot's picture: the model turned a little toward the viewer, faces painted back
    to front. Transparent pixels are black (the UI blends premultiplied)."""
    yaw, pitch = math.radians(-28), math.radians(14)

    def view(p):
        x = p[0] * math.cos(yaw) + p[2] * math.sin(yaw)
        z = -p[0] * math.sin(yaw) + p[2] * math.cos(yaw)
        y = p[1] * math.cos(pitch) - z * math.sin(pitch)
        z = p[1] * math.sin(pitch) + z * math.cos(pitch)
        return x, y, z

    tris = [(view(a), view(b), view(c), col, norm(cross(sub(b, a), sub(c, a))))
            for a, b, c, col in mesh.tris]
    xs = [p[0] for t in tris for p in t[:3]]
    ys = [p[1] for t in tris for p in t[:3]]
    span = max(max(xs) - min(xs), max(ys) - min(ys))
    scale = size * 0.84 / span * 4  # Drawn at 4x, then shrunk (smooth edges).
    cx, cy = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    big = Image.new("RGBA", (size * 4, size * 4), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    for a, b, c, col, n in sorted(tris, key=lambda t: sum(p[2] for p in t[:3])):
        vn = view(n)
        if vn[2] <= 0:
            continue
        rgb = shade(n, col)
        srgb = tuple(int(255 * min(1.0, v) ** (1 / 2.2)) for v in rgb)
        d.polygon([(size * 2 + (p[0] - cx) * scale, size * 2 - (p[1] - cy) * scale)
                   for p in (a, b, c)], fill=srgb + (255,))
    img = big.resize((size, size), Image.LANCZOS)
    px = img.load()
    for y in range(size):  # Premultiply: transparent = black.
        for x in range(size):
            r, g, b, al = px[x, y]
            px[x, y] = (r * al // 255, g * al // 255, b * al // 255, al)
    img.save(path)


# ---- The pedestals (in the world, Static) ----
def pedestals():
    """Per pedestal dead end: (item, node, base point (x, floor y, z), facing unit (x, z))."""
    out = []
    for name, role, item, n in ml.spots:
        if role != "pedestal":
            continue
        u = ml.unit(ml.nb[n][0], n)
        x, y, z = ml.world(n)
        floor = y - ml.RAIL_Y
        out.append((item, n, (x + u[0] * ml.PEDESTAL_AT, floor, z + u[1] * ml.PEDESTAL_AT), u))
    return out


def pedestal_mesh():
    """A stepped stone plinth with a gold band under its top slab; hidden bottoms left out
    (each face is a lightmap chart)."""
    m = Mesh()
    slot = []
    for item, n, (x, y, z), u in pedestals():
        def b(h0, h1, r, s, faces="xXYzZ"):
            k = len(m.tris)
            m.box((x - r, y + h0, z - r), (x + r, y + h1, z + r), (1, 1, 1), faces)
            slot.extend([s] * (len(m.tris) - k))
        b(0.0, 0.18, 0.55, "block")
        b(0.18, 0.3, 0.45, "block")
        b(0.3, 0.86, 0.34, "block", "xXzZ")
        b(0.86, 0.92, 0.38, "gold", "xXzZy")
        b(0.92, PEDESTAL_TOP, 0.44, "trim", "xXYzZy")
    slots = {}
    for i, s in enumerate(slot):
        slots.setdefault(s, []).append(i)
    return m, slots


def main():
    project, out_dir = sys.argv[1], sys.argv[2]
    content = os.path.join(project, "content")
    os.makedirs(os.path.join(content, "models/artifacts"), exist_ok=True)
    os.makedirs(out_dir, exist_ok=True)
    for name, make in MODELS.items():
        mesh = make()
        n = write_glb(os.path.join(content, f"models/artifacts/{name}.glb"), mesh)
        icon(mesh, os.path.join(content, f"ui/icons/artifact_{name}.png"))
        ys = [p[1] for t in mesh.tris for p in t[:3]]
        print(f"{name}: {n} triangles, {max(ys) - min(ys):.2f} m tall")
    mesh, slots = pedestal_mesh()
    n = write_glb(os.path.join(content, "models/artifacts/pedestals.glb"), mesh, painted=False,
                  slots=slots)
    json.dump({"type": "model_import", "version": 1, "materials": {
        "block": "materials/env/block.material.json", "gold": "materials/env/gold.material.json",
        "trim": "materials/env/trim.material.json"}},
        open(os.path.join(content, "models/artifacts/pedestals.glb.import.json"), "w"), indent=2)
    print(f"pedestals: {n} triangles")

    from scene_file import load_scene
    scene = load_scene(os.path.join(content, "scenes/main.scene.json"))
    cmds = [{"cmd": "entity.delete", "id": e["id"]} for e in scene["entities"]
            if e["id"].startswith("e_a2710") and not e.get("parent")]
    if not any(l["name"] == "artifacts" for l in scene.get("layers", [])):
        cmds.append({"cmd": "layer.add", "name": "artifacts"})
    r3 = lambda v: round(v, 3)
    cmds.append({"cmd": "entity.create", "entity": {
        "id": "e_a2710001", "name": "Artifact Pedestals", "layer": "artifacts", "components": {
            "Mesh": {"mesh": "models/artifacts/pedestals.glb"}, "Static": {}}}})
    for i, (item, n, (x, y, z), u) in enumerate(pedestals()):
        looks = LOOKS.get(item, item)
        top = r3(y + PEDESTAL_TOP)
        yaw = math.degrees(math.atan2(-u[0], -u[1]))  # The front (+z) toward the node.
        cmds += [
            {"cmd": "entity.create", "entity": {
                "id": f"e_a271{0x100 + i:04x}", "name": f"Artifact {item}", "layer": "artifacts",
                "components": {
                    "Transform": {"position": [r3(x), top, r3(z)], "rotation": [0.0, r3(yaw), 0.0],
                                  "scale": [SCALE, SCALE, SCALE]},
                    "Mesh": {"mesh": f"models/artifacts/{looks}.glb",
                             "material": "materials/artifact.material.json"},
                    "Spin": {"speed": [0.0, SPIN, 0.0]}}}},
            {"cmd": "entity.create", "entity": {
                "id": f"e_a271{0x200 + i:04x}", "name": f"Artifact Glow {item}",
                "layer": "artifacts", "components": {
                    # A LightShaft runs down its -Y: turned over, it rises from the pedestal.
                    "Transform": {"position": [r3(x), r3(top - 0.05), r3(z)],
                                  "rotation": [180.0, 0.0, 0.0]},
                    "LightShaft": {"color": GLOW[RARITY[looks]], "intensity": 1.6,
                                   "size": [0.9, 3.6, 0.9], "fade": 1.4, "softness": 0.9}}}}]
    # The exits: daylight falling in at the end, so an exit reads as a way out from down the
    # corridor (docs/run-flow.md "Escape").
    exits = [n for _, role, _, n in ml.spots if role == "exit"]
    for i, n in enumerate(exits):
        u = ml.unit(ml.nb[n][0], n)
        x, y, z = ml.world(n)
        floor = y - ml.RAIL_Y
        yaw = math.degrees(math.atan2(-u[0], -u[1]))
        cmds.append({"cmd": "entity.create", "entity": {
            "id": f"e_a271{0x300 + i:04x}", "name": f"Exit Light {i + 1}", "layer": "artifacts",
            "components": {
                # A LightShaft runs down its -Y from the entity: from the ceiling to the floor.
                "Transform": {"position": [r3(x + u[0] * 0.3), r3(floor + EXIT_TOP), r3(z + u[1] * 0.3)],
                              "rotation": [0.0, r3(yaw), 0.0]},
                "LightShaft": EXIT_LIGHT}}})
    json.dump(cmds, open(os.path.join(out_dir, "scene.json"), "w"), indent=1)
    print(f"{len(pedestals())} pedestals")


if __name__ == "__main__":
    main()
