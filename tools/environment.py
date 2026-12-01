#!/usr/bin/env python3
"""Coin Rush's level look: Egyptian pyramid tunnels built from basic shapes (docs/environment.md).

Reads the labyrinth (tools/maze_layout.py's nodes, rails, corridor outline and floor heights)
and writes:
  - content/models/env/<kind>/<kind>_<column><row>.glb: every pillar, beam, tile, prop
    and torch flame merged into five kinds of mesh (models/env/<kind>/, REGIONS);
  - OUT/scene.json: rt commands for the environment entities, the lamps, the light and the
    look (ids e_e9a7...; a rerun replaces them).
Only static scenery: rails, artifacts, robots and UI are never touched.

Usage (from the engine root):
  python3 games/coin-rush/tools/environment.py games/coin-rush OUT
  build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json OUT/scene.json

Walls, stone courses, floor slabs and ceiling follow the corridor outline (curves, ramps).
Every rail's straight part is a corridor 5 m wide: station points every ~3 m carry a pillar
pair and a ceiling beam; the bays between them get props by the corridor's theme (THEMES), so
neighbouring corridors look different. The curves and junctions stay free of props."""
import json, math, os, random, struct, sys

from scene_file import load_scene

# The labyrinth's geometry comes from tools/maze_layout.py (imported: the same nodes, rails,
# corridor outline and floor heights it built the railway and the rock from).
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import maze_layout as ml  # noqa: E402
import shapely  # noqa: E402
from shapely.geometry.polygon import orient  # noqa: E402

CEIL_Y = 5.6         # Ceiling height over the floor (walls reach it; it follows the ramps).
WALL_SKIN = 0.02     # The lit wall faces sit this far in front of the rock ("Maze Walls").
HALF = ml.HALF       # Rail centre to wall face (2.5 m).
STATION = 3.0        # Pillar spacing along a corridor.
END = 2.0            # First / last pillar this far in from the end of a corridor's straight part.
SEED = 7
MAZE_MIN = -72.0     # The labyrinth spans about -70..70 m on x and z (tools/maze_layout.py).
# Scenery split into REGIONS x REGIONS squares of REGION m (Mesh.regions). 1 = one mesh per
# kind: 3 x 3 cut overdraw a little but cost 9x the draw calls, which the Debug editor pays for
# dearly (Nov 29 2026). The engine culls off-screen draws now, but from a corridor 2-3 regions
# per kind stay in view, so 3 x 3 still means more draws than 1: keep 1 while the editor is a
# Debug build (engine request #12 A).
REGION = 144.0
REGIONS = 1
AMBIENT = 0.1        # Cool dim fill everywhere (the scene has no sun); the torches are warm.
AMBIENT_COLOR = [0.5, 0.6, 0.85]

# Corridor themes, assigned round-robin over a shuffled corridor list (SEED).
THEMES = ["hall", "gallery", "storage", "glyphs", "steps", "hall", "storage", "glyphs"]

# Material slot -> material file (content/materials/env/); the files are made by the tool too.
# Stone is textured (tools/textures.py, 2 m per image: tiling 0.5). The meshes carry UVs that
# project each face along its main axis in world metres (write_glb: the same picture triplanar
# mapping gave on these boxes, but 2 texture reads per pixel instead of 6), projected from
# above on the floor. base_color tints the image.
SAND = {"base_map": "textures/env/sandstone.png", "normal_map": "textures/env/sandstone_n.png",
        "mapping": "uv", "tiling": [0.5, 0.5], "roughness": 0.9, "rim": False,
        "shadow_tint": [0.42, 0.3, 0.3], "band_softness": 0.25}
OUTLINE = {"outline": 1.2, "outline_color": [0.03, 0.017, 0.01]}
MATERIALS = {
    "wall":    {**SAND, "base_color": [0.82, 0.74, 0.66]},
    "stone":   {**SAND, "base_color": [0.9, 0.8, 0.7], "tiling": [0.7, 0.7]},
    "stone_b": {**SAND, "base_color": [0.74, 0.64, 0.56], "tiling": [0.7, 0.7]},
    "trim":    {**SAND, "base_color": [1.0, 0.9, 0.78], "tiling": [1.0, 1.0]},
    "block":   {**SAND, **OUTLINE, "base_color": [0.86, 0.76, 0.66], "tiling": [0.8, 0.8]},
    "ceiling": {**SAND, "base_color": [0.4, 0.34, 0.3]},
    "tile":    {**SAND, "base_map": "textures/env/slabs.png",
                "normal_map": "textures/env/slabs_n.png", "mapping": "world",
                "base_color": [0.85, 0.76, 0.68]},
    "glyph":   {**SAND, "base_map": "textures/env/glyphs.png",
                "normal_map": "textures/env/glyphs_n.png", "base_color": [0.9, 0.78, 0.66]},
    "statue":  {**SAND, **OUTLINE, "base_color": [1.0, 0.86, 0.7], "tiling": [1.6, 1.6]},
    "clay":    {**OUTLINE, "base_color": [0.42, 0.17, 0.07], "roughness": 0.7, "rim": False,
                "specular": True, "shadow_tint": [0.45, 0.3, 0.3]},
    # Toon with a highlight, not lit metal: metal reflects the sky, and a tomb has none.
    "iron":    {"base_color": [0.07, 0.055, 0.045], "roughness": 0.4, "specular": True,
                "rim": False},
    "gold":    {**OUTLINE, "base_color": [0.85, 0.55, 0.14], "roughness": 0.3,
                "specular": True, "rim": False, "shadow_tint": [0.5, 0.35, 0.25]},
    "flame":   {"family": "emissive", "base_color": [1.0, 0.45, 0.1], "intensity": 3.0,
                "hot_core": False},
}
# Existing materials restyled (the maze wall boxes seen from above in the menu, the ground).
# The wall boxes hide behind the lit wall faces while playing (drawn, then covered), so they
# are as cheap as possible: the stone projected from above (their tops in the menu), no normal
# map.
RESTYLE = {
    "wall":  {"base_map": SAND["base_map"], "mapping": "world", "tiling": [0.5, 0.5],
              "roughness": 0.9, "rim": False, "shadow_tint": [0.42, 0.3, 0.3],
              "band_softness": 0.25, "base_color": [0.6, 0.52, 0.45]},
    "floor": {"base_color": [0.06, 0.04, 0.03], "roughness": 0.9, "rim": False},
    # The grooved track (engine RailNetwork profile "grooved"): worn dark iron with a
    # highlight on the lips, the groove darker.
    "rail":        {"base_color": [0.2, 0.16, 0.13], "roughness": 0.35, "specular": True,
                    "rim": False, "shadow_tint": [0.45, 0.35, 0.3]},
    "rail_groove": {"base_color": [0.1, 0.08, 0.065], "roughness": 0.6, "rim": False},
}
# The railway's look: a wheel track like the reference image. The rails sit RAIL_Y above the
# floor (tools/maze_layout.py), so the sides go down that far (`depth`).
RAIL_Y = 0.12
RAILWAY = {"profile": "grooved", "material": "materials/rail.material.json",
           "groove_material": "materials/rail_groove.material.json", "depth": RAIL_Y,
           "groove_width": 0.26, "lip_width": 0.07, "lip_height": 0.06,
           "foot_width": 0.06, "foot_height": 0.06}
# Torch / fire-bowl light (baked PointLights at every flame).
# HAZE: a faint warm glow in the air around the torches nearest the camera (engine M22; the
# quality profile caps how many: High 4, Medium 1, Low none). Off: it cost about 10% of the
# frame in tests; 0.12 is a subtle value to try.
HAZE = 0.0
TORCH_LIGHT = {"color": [1.0, 0.52, 0.2], "intensity": 1.6, "range": 7.5, "radius": 0.2,
               "haze": HAZE}
BOWL_LIGHT = {"color": [1.0, 0.48, 0.16], "intensity": 1.0, "range": 7.0, "radius": 0.3,
              "haze": HAZE}
# The lamps are instances of these prefabs (content/prefabs/), which hold TORCH_LIGHT /
# BOWL_LIGHT; the tool writes a prefab only when it is missing (edits in the editor stay).
LAMP_PREFABS = {"Torch": "prefabs/torch_light.prefab.json",
                "Fire Bowl": "prefabs/bowl_light.prefab.json"}
FOG = {"fog": 1.0, "fog_start": 7.0, "fog_end": 34.0, "fog_color": [0.016, 0.009, 0.005],
       "fog_from_sky": False}


class Mesh:
    """Triangles per material slot; front faces counter-clockwise, flat normals."""

    def __init__(self):
        self.parts = {}

    def poly(self, mat, pts, n, uvs=None):
        """`uvs`: one per point (metres); none = projected along the face's main axis."""
        pos, nor, idx, uv = self.parts.setdefault(mat, ([], [], [], []))
        base = len(pos)
        pos.extend(pts)
        nor.extend([n] * len(pts))
        uv.extend(uvs if uvs else [face_uv(p, n) for p in pts])
        for i in range(1, len(pts) - 1):
            idx.extend([base, base + i, base + i + 1])

    def quad(self, mat, p, u, v):
        n = norm(cross(u, v))
        self.poly(mat, [p, add(p, u), add(add(p, u), v), add(p, v)], n)

    def box(self, mat, mn, mx, faces=None):
        """`faces`: the world normals to draw (default: all but the bottom). Hidden faces are
        left out: each face is a lightmap chart."""
        x0, y0, z0 = mn
        x1, y1, z1 = mx
        dx, dy, dz = (x1 - x0, 0, 0), (0, y1 - y0, 0), (0, 0, z1 - z0)
        f = faces if faces is not None else {(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, 0, 1),
                                              (0, 0, -1)}
        if (1, 0, 0) in f: self.quad(mat, (x1, y0, z0), dy, dz)
        if (-1, 0, 0) in f: self.quad(mat, (x0, y0, z0), dz, dy)
        if (0, 1, 0) in f: self.quad(mat, (x0, y1, z0), dz, dx)
        if (0, 0, 1) in f: self.quad(mat, (x0, y0, z1), dx, dy)
        if (0, 0, -1) in f: self.quad(mat, (x0, y0, z0), dy, dx)
        if (0, -1, 0) in f: self.quad(mat, (x0, y0, z0), dx, dz)

    def lathe(self, mat, cx, cz, y, profile, sides=8, spin=0.0):
        """Rings (radius, height) bottom to top; caps where the radius isn't 0."""
        rings = []
        for r, h in profile:
            rings.append([(cx + r * math.cos(spin + 2 * math.pi * k / sides), y + h,
                           cz + r * math.sin(spin + 2 * math.pi * k / sides))
                          for k in range(sides)])
        for a, b in zip(rings, rings[1:]):
            for k in range(sides):
                k1 = (k + 1) % sides
                quad = [a[k], b[k], b[k1], a[k1]]
                n = cross(sub(quad[1], quad[0]), sub(quad[2], quad[0]))
                if dot(n, n) < 1e-12:
                    n = cross(sub(quad[2], quad[0]), sub(quad[3], quad[0]))
                mid = [sum(c) / 4 for c in zip(*quad)]
                if dot(n, (mid[0] - cx, 0, mid[2] - cz)) < 0:
                    quad.reverse()
                    n = (-n[0], -n[1], -n[2])
                if dot(n, n) > 1e-12:
                    self.poly(mat, dedupe(quad), norm(n))
        if profile[-1][0] > 0:
            self.poly(mat, list(reversed(rings[-1])), (0, 1, 0))
        if profile[0][0] > 0:
            self.poly(mat, rings[0], (0, -1, 0))

    def tris(self):
        return sum(len(p[2]) for p in self.parts.values()) // 3

    def regions(self):
        """The triangles split into REGION x REGION m squares of the maze (by their centre):
        {(column, row): Mesh}. The renderer draws nearer draws first, so a region in front
        hides the ones behind it before they are shaded (a single maze-sized mesh is drawn in
        whatever order its triangles come), and each region can be skipped when the engine
        culls draws that are off screen."""
        out = {}
        for mat, (pos, nor, idx, uv) in self.parts.items():
            for k in range(0, len(idx), 3):
                tri = idx[k:k + 3]
                cx = sum(pos[i][0] for i in tri) / 3  # noqa
                cz = sum(pos[i][2] for i in tri) / 3
                key = (min(max(int((cx - MAZE_MIN) // REGION), 0), REGIONS - 1),
                       min(max(int((cz - MAZE_MIN) // REGION), 0), REGIONS - 1))
                dst = out.setdefault(key, Mesh()).parts.setdefault(mat, ([], [], [], []))
                for i in tri:
                    dst[2].append(len(dst[0]))
                    dst[0].append(pos[i])
                    dst[1].append(nor[i])
                    dst[3].append(uv[i])
        return out


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def dedupe(pts):
    out = []
    for p in pts:
        if not out or dot(sub(p, out[-1]), sub(p, out[-1])) > 1e-12:
            out.append(p)
    if len(out) > 1 and dot(sub(out[0], out[-1]), sub(out[0], out[-1])) < 1e-12:
        out.pop()
    return out


def face_uv(p, n):
    """World metres projected along the face's main axis, like the engine's triplanar
    mapping (mesh_common.slang): X faces (z, -y), Y faces (x, z), Z faces (x, -y)."""
    ax = max(range(3), key=lambda k: abs(n[k]))
    if ax == 0:
        return (p[2], -p[1])
    if ax == 1:
        return (p[0], p[2])
    return (p[0], -p[1])


def write_glb(path, mesh, origin=(0.0, 0.0, 0.0)):
    """One mesh, a primitive per material slot (named like the slot, for import mapping).
    Positions are relative to `origin` (the entity's position); UVs stay in world metres."""
    blob, views, accessors, prims, mats = bytearray(), [], [], [], []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data),
                      "target": target})
        blob.extend(data)
        return len(views) - 1

    for i, (name, (pos, nor, idx, uv)) in enumerate(sorted(mesh.parts.items())):
        r = lambda v: round(v, 4)
        uvs = [tuple(map(r, t)) for t in uv]
        pos = [tuple(r(p[k] - origin[k]) for k in range(3)) for p in pos]
        nor = [tuple(map(r, n)) for n in nor]
        pv = view(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
        nv = view(b"".join(struct.pack("<3f", *n) for n in nor), 34962)
        tv = view(b"".join(struct.pack("<2f", *t) for t in uvs), 34962)
        iv = view(struct.pack(f"<{len(idx)}I", *idx), 34963)
        accessors += [
            {"bufferView": pv, "componentType": 5126, "count": len(pos), "type": "VEC3",
             "min": [min(p[k] for p in pos) for k in range(3)],
             "max": [max(p[k] for p in pos) for k in range(3)]},
            {"bufferView": nv, "componentType": 5126, "count": len(nor), "type": "VEC3"},
            {"bufferView": tv, "componentType": 5126, "count": len(uvs), "type": "VEC2"},
            {"bufferView": iv, "componentType": 5125, "count": len(idx), "type": "SCALAR"}]
        a = len(accessors) - 4
        prims.append({"attributes": {"POSITION": a, "NORMAL": a + 1, "TEXCOORD_0": a + 2},
                      "indices": a + 3, "material": i})
        c = MATERIALS[name]["base_color"]
        mats.append({"name": name, "pbrMetallicRoughness": {
            "baseColorFactor": c + [1.0], "metallicFactor": 0.0, "roughnessFactor": 0.9}})
    gltf = {"asset": {"version": "2.0", "generator": "coin-rush tools/environment.py"},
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


# --- the maze -------------------------------------------------------------------------------
project, out_dir = sys.argv[1], sys.argv[2]
content = os.path.join(project, "content")
scene_path = os.path.join(content, "scenes/main.scene.json")
scene = load_scene(scene_path)  # With its layer files.


def ground(x, z):
    """Floor height under a world point (the ramps' smoothstep, ml.height_at)."""
    return ml.height_at(x + ml.CX, z + ml.CY)


# Corridors: one per rail, its straight part (the curves at turning nodes and junctions take
# JUNCTION_RADIUS at each end; a dead end runs to its end).
corridors = []
for a, b in ml.edges:
    (ax, ay), (bx, by) = ml.flat(a), ml.flat(b)
    if (bx, by) < (ax, ay):
        a, b, ax, ay, bx, by = b, a, bx, by, ax, ay
    length = math.dist((ax, ay), (bx, by))
    d = ((bx - ax) / length, (by - ay) / length)
    trim = lambda n: ml.JUNCTION_RADIUS if n in ml.turning else (0.0 if len(ml.nb[n]) > 1 else -0.6)
    corridors.append({"a": a, "b": b, "o": (ax - ml.CX, ay - ml.CY), "d": d, "s": (-d[1], d[0]),
                      "L": length, "t0": trim(a), "t1": length - trim(b),
                      "h": (ml.nodes[a][2], ml.nodes[b][2])})

rng = random.Random(SEED)
order = list(range(len(corridors)))
rng.shuffle(order)
for k, i in enumerate(order):
    corridors[i]["theme"] = THEMES[k % len(THEMES)]


# Every mesh but the flames is Static, lit by the bake (the torch lamps). Every face is a
# lightmap chart, so the small details get a lower lightmap density (DETAIL_SCALE).
arch, props, trim, details, ceiling, walls = Mesh(), Mesh(), Mesh(), Mesh(), Mesh(), Mesh()  # Static.
flames = Mesh()                                                 # Emissive, live.
lamps = []                                                      # (name, position, PointLight)
DETAIL_SCALE = 0.4
# Lightmap density per mesh kind (Static.lightmap_scale): the 868 m labyrinth has about 4x the
# old grid's surface, so the dim ceiling and the thin stone courses get fewer texels and the
# walls and floor (where the torch light pools) keep the most.
# The stone courses are thin (0.14 m fronts): below about one texel they bake dark, so they
# get more density than the tall plain walls.
LIGHTMAP_SCALE = {"details": DETAIL_SCALE, "ceiling": 0.25, "walls": 0.6, "trim": 1.5}


class Frame:
    """Corridor-local coordinates: t along the rail from its first node, o across (+-HALF =
    the walls), y up from the floor at t; w = distance in from the wall on side `side`."""

    def __init__(self, c):
        self.c = c

    def world(self, t, o):
        (ox, oz), (dx, dz), (sx, sz) = self.c["o"], self.c["d"], self.c["s"]
        return (ox + dx * t + sx * o, oz + dz * t + sz * o)

    def y(self, t):
        """Floor height at t (smoothstep between the ends' heights, like the rail)."""
        ha, hb = self.c["h"]
        u = max(0.0, min(1.0, t / self.c["L"]))
        return ha + (hb - ha) * (3 * u * u - 2 * u * u * u)

    def lift(self, t0, t1, y0, y1):
        """Local heights -> world: floor things sink into a ramp, ceiling things reach up."""
        lo, hi = min(self.y(t0), self.y(t1)), max(self.y(t0), self.y(t1))
        return (y0 + lo - (0.06 if y0 <= 0.0 and hi > lo else 0.0),
                y1 + (hi if y1 >= CEIL_Y - 1e-6 else lo))

    def dirs(self, side, names):
        """Local face names -> world normals: front (toward the rail), back (the wall),
        ends (along the rail), top, bottom."""
        if names is None:
            return None
        (dx, dz), (sx, sz) = self.c["d"], self.c["s"]
        v = lambda x, z: (int(round(x)), 0, int(round(z)))
        table = {"front": [v(-side * sx, -side * sz)], "back": [v(side * sx, side * sz)],
                 "ends": [v(dx, dz), v(-dx, -dz)], "top": [(0, 1, 0)], "bottom": [(0, -1, 0)]}
        return {n for name in names.split() for n in table[name]}

    def box(self, mesh, mat, t0, t1, o0, o1, y0, y1, faces=None):
        p, q = self.world(t0, o0), self.world(t1, o1)
        y0, y1 = self.lift(t0, t1, y0, y1)
        mesh.box(mat, (min(p[0], q[0]), y0, min(p[1], q[1])),
                 (max(p[0], q[0]), y1, max(p[1], q[1])), self.dirs(1, faces))

    def wbox(self, mesh, mat, side, t0, t1, w0, w1, y0, y1, faces=None):
        p = self.world(t0, side * (HALF - w0))
        q = self.world(t1, side * (HALF - w1))
        y0, y1 = self.lift(t0, t1, y0, y1)
        mesh.box(mat, (min(p[0], q[0]), y0, min(p[1], q[1])),
                 (max(p[0], q[0]), y1, max(p[1], q[1])), self.dirs(side, faces))

    def at(self, side, t, w):
        return self.world(t, side * (HALF - w))


def torch(f, side, t, w):
    """A wall torch on a face `w` in from the wall: iron bracket, cup, flame."""
    f.wbox(details, "iron", side, t - 0.09, t + 0.09, w - 0.02, w + 0.2, 2.42, 2.62)
    f.wbox(details, "iron", side, t - 0.05, t + 0.05, w - 0.02, w + 0.12, 2.1, 2.42)
    x, z = f.at(side, t, w + 0.26)
    y = f.y(t)
    details.lathe("iron", x, z, y + 2.56, [(0.07, 0), (0.12, 0.08), (0.19, 0.24)], 8)
    flames.lathe("flame", x, z, y + 2.74, [(0.14, 0), (0.15, 0.12), (0.0, 0.55)], 5)
    lamps.append(("Torch", (x, y + 3.0, z), TORCH_LIGHT))


def brazier(f, side, t):
    """A fire bowl on a stand on the floor."""
    f.wbox(details, "iron", side, t - 0.14, t + 0.14, 0.31, 0.59, 0.0, 0.62)
    f.wbox(details, "iron", side, t - 0.22, t + 0.22, 0.23, 0.67, 0.0, 0.08)
    x, z = f.at(side, t, 0.45)
    y = f.y(t)
    details.lathe("iron", x, z, y + 0.6, [(0.12, 0), (0.24, 0.1), (0.3, 0.24)], 8)
    flames.lathe("flame", x, z, y + 0.78, [(0.23, 0), (0.25, 0.15), (0.0, 0.75)], 5)
    lamps.append(("Fire Bowl", (x, y + 1.2, z), BOWL_LIGHT))


def blocks(f, side, t, rng):
    """A stack of fallen stone blocks against the wall."""
    w = rng.uniform(0.45, 0.65)
    a = rng.uniform(0.3, 0.55)
    h = rng.uniform(0.35, 0.7)
    tc = t + rng.uniform(-0.35, 0.35)
    f.wbox(props, "block", side, tc - a, tc + a, 0, w, 0, h, "front ends top")
    if rng.random() < 0.6:
        a2 = rng.uniform(0.25, a * 0.9)
        tc2 = tc + rng.uniform(-(a - a2), a - a2)
        f.wbox(props, "block", side, tc2 - a2, tc2 + a2, 0, w * rng.uniform(0.6, 0.9), h,
               h + rng.uniform(0.25, 0.5), "front ends top")
    if rng.random() < 0.5:
        s = rng.uniform(0.18, 0.28)
        t2 = tc + (a + s + 0.05) * rng.choice([-1, 1])
        f.wbox(details, "block", side, t2 - s, t2 + s, 0, 2 * s, 0, 2 * s, "front ends top")


def pots(f, side, t, rng):
    for k in range(rng.randint(1, 3)):
        s = rng.uniform(0.75, 1.25)
        tc = t + (k - 1) * 0.62 + rng.uniform(-0.1, 0.1)
        x, z = f.at(side, tc, 0.38)
        details.lathe("clay", x, z, f.y(tc) - 0.04, [(0.12 * s, 0), (0.25 * s, 0.13 * s),
                                                     (0.29 * s, 0.32 * s), (0.22 * s, 0.52 * s),
                                                     (0.11 * s, 0.62 * s), (0.14 * s, 0.7 * s)],
                      8, rng.random())


def statue(f, side, t):
    """A pharaoh guard: pedestal, robe, torso, crossed arms (gold), head with a headdress."""
    S, vis = side, "front ends top"
    f.wbox(props, "block", S, t - 0.45, t + 0.45, 0, 0.64, 0, 0.5, vis)
    f.wbox(props, "statue", S, t - 0.26, t + 0.26, 0.08, 0.5, 0.5, 1.95, "front ends")
    f.wbox(props, "statue", S, t - 0.37, t + 0.37, 0.06, 0.52, 1.95, 2.72, vis)
    f.wbox(props, "statue", S, t - 0.15, t + 0.15, 0.17, 0.46, 2.78, 3.18, "front ends")
    f.wbox(details, "gold", S, t - 0.31, t + 0.31, 0.04, 0.56, 2.15, 2.33, "front ends top bottom")
    f.wbox(details, "gold", S, t - 0.1, t + 0.1, 0.06, 0.55, 1.2, 1.95, "front ends")
    f.wbox(details, "statue", S, t - 0.1, t + 0.1, 0.2, 0.4, 2.72, 2.8, "front ends")
    f.wbox(details, "gold", S, t - 0.25, t + 0.25, 0.1, 0.4, 2.72, 3.3, vis)
    f.wbox(details, "gold", S, t - 0.17, t + 0.17, 0.14, 0.38, 3.3, 3.4, vis)


def glyph_panel(f, side, t, rng):
    """A carved panel (the glyph texture) in a stone frame."""
    f.wbox(props, "glyph", side, t - 0.85, t + 0.85, 0, 0.09, 0.85, 3.15, "front ends")
    f.wbox(props, "trim", side, t - 0.95, t + 0.95, 0, 0.13, 3.15, 3.3, "front ends top bottom")
    f.wbox(props, "trim", side, t - 0.95, t + 0.95, 0, 0.13, 0.7, 0.85, "front ends top")


def steps(f, side, t):
    for k, (a, w) in enumerate([(0.95, 0.66), (0.68, 0.46), (0.4, 0.26)]):
        f.wbox(props, "block", side, t - a, t + a, 0, w, 0.3 * k, 0.3 * (k + 1), "front ends top")


# --- build: the walls, floor and ceiling follow the corridor outline (curves, ramps) ----------
def wall_rings():
    """The corridor outline's rings in world (x, z), corridor on the left of travel."""
    poly_all = orient(ml.corridors.simplify(0.02), 1.0)
    for poly in getattr(poly_all, "geoms", [poly_all]):
        for ring in [poly.exterior] + list(poly.interiors):
            pts = [(x - ml.CX, y - ml.CY) for x, y in ring.coords]
            out = [pts[0]]
            for (x1, z1), (x2, z2) in zip(pts, pts[1:]):
                # Split only where the floor climbs (ramps), so the courses follow it.
                n = 1
                if abs(ground(x1, z1) - ground(x2, z2)) > 0.01:
                    n = max(1, math.ceil(math.hypot(x2 - x1, z2 - z1) / 2.0))
                out += [(x1 + (x2 - x1) * k / n, z1 + (z2 - z1) * k / n) for k in range(1, n + 1)]
            yield out


STRIP_PIECE = 8.0  # Wall strips are cut into lightmap charts about this long.


def strip(mesh, mat, row_a, row_b, normals, uv_a, uv_b):
    """Quads between two rows of points along a wall (a_i, a_i+1, b_i+1, b_i), with shared
    vertices: one connected surface, so the bake lays it out as one lightmap chart instead of
    a sliver per quad, and smooth normals round the curves."""
    # Pieces of about STRIP_PIECE m: a whole ring as one chart (100 m and more, thin) is
    # squeezed to fit the lightmap and bakes nearly black.
    pos, nor, idx, uv = mesh.parts.setdefault(mat, ([], [], [], []))
    cuts, run = [0], 0.0
    for i in range(1, len(row_a)):
        run += math.dist(row_a[i - 1], row_a[i])
        if run >= STRIP_PIECE and i < len(row_a) - 1:
            cuts.append(i)
            run = 0.0
    cuts.append(len(row_a) - 1)
    for s0, s1 in zip(cuts, cuts[1:]):
        base = len(pos)
        for row, uvs in ((row_a, uv_a), (row_b, uv_b)):
            pos.extend(row[s0:s1 + 1])
            nor.extend(normals[s0:s1 + 1])
            uv.extend(uvs[s0:s1 + 1])
        n = s1 - s0 + 1
        for i in range(n - 1):
            a0, a1, b0, b1 = base + i, base + i + 1, base + n + i, base + n + i + 1
            idx.extend([a0, a1, b1, a0, b1, b0])


def band(mesh, mat, ring, depth, y0, y1, faces=("front", "top", "bottom")):
    """A strip along a wall ring: its front `depth` in from the wall, from y0 to y1 above the
    floor. UVs: metres along the wall, -y."""
    pts = [p for i, p in enumerate(ring) if i == 0 or math.dist(p, ring[i - 1]) > 1e-6]
    closed = math.dist(pts[0], pts[-1]) < 1e-6
    seg_n = []
    for (x1, z1), (x2, z2) in zip(pts, pts[1:]):
        l = math.hypot(x2 - x1, z2 - z1)
        seg_n.append((-(z2 - z1) / l, (x2 - x1) / l))   # Into the corridor (left of travel).
    vn, front, run, runs = [], [], 0.0, []
    for i, (x, z) in enumerate(pts):
        prev = seg_n[i - 1] if i > 0 else (seg_n[-1] if closed else seg_n[0])
        nxt = seg_n[i] if i < len(seg_n) else (seg_n[0] if closed else seg_n[-1])
        nx, nz = prev[0] + nxt[0], prev[1] + nxt[1]
        l = math.hypot(nx, nz) or 1.0
        nx, nz = nx / l, nz / l
        miter = depth / max(0.5, nx * nxt[0] + nz * nxt[1])   # Keeps the depth round a corner.
        vn.append((nx, 0.0, nz))
        front.append((x + nx * miter, z + nz * miter))
        if i > 0:
            run += math.dist(pts[i - 1], pts[i])
        runs.append(run)
    hs = [ground(x, z) for x, z in pts]
    lo = [h + y0 - (0.05 if y0 <= 0 else 0) for h in hs]
    hi = [h + y1 for h in hs]
    if "front" in faces:
        strip(mesh, mat, [(f[0], y, f[1]) for f, y in zip(front, lo)],
              [(f[0], y, f[1]) for f, y in zip(front, hi)], vn,
              [(u, -y) for u, y in zip(runs, lo)], [(u, -y) for u, y in zip(runs, hi)])
    up = [(0.0, 1.0, 0.0)] * len(pts)
    if depth > 0 and "top" in faces:
        strip(mesh, mat, [(f[0], y, f[1]) for f, y in zip(front, hi)],
              [(p[0], y, p[1]) for p, y in zip(pts, hi)], up,
              [(u, depth) for u in runs], [(u, 0.0) for u in runs])
    if depth > 0 and "bottom" in faces:
        strip(mesh, mat, [(p[0], y, p[1]) for p, y in zip(pts, lo)],
              [(f[0], y, f[1]) for f, y in zip(front, lo)], [(0.0, -1.0, 0.0)] * len(pts),
              [(u, 0.0) for u in runs], [(u, depth) for u in runs])


for ring in wall_rings():
    # The lit wall face (the "Maze Walls" rock behind it is not Static: its tops and outer
    # faces would fill the lightmap without ever being seen from the tunnel), then the stone
    # courses: skirting, two bands, cornice.
    band(walls, "wall", ring, WALL_SKIN, 0.0, CEIL_Y, ("front",))
    band(trim, "trim", ring, 0.1, 0.0, 0.35, ("front", "top"))
    band(trim, "trim", ring, 0.07, 1.6, 1.74, ("front", "top"))  # The camera rides above.
    band(trim, "trim", ring, 0.07, 3.2, 3.34, ("front", "top"))
    band(trim, "trim", ring, 0.2, 5.2, CEIL_Y, ("front", "bottom"))

# Floor slabs and ceiling over the whole corridor outline. The ceiling faces down only, so the
# top-down menu view still looks into the maze.
for poly in getattr(ml.corridors, "geoms", [ml.corridors]):
    for c in ml.triangles(shapely.segmentize(poly, 1.0)):
        pts = [(x - ml.CX, ml.height_at(x, y), y - ml.CY) for x, y in c]
        n = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
        up = list(pts) if n[1] > 0 else [pts[0], pts[2], pts[1]]
        arch.poly("tile", [(p[0], p[1] + 0.004, p[2]) for p in up], (0.0, 1.0, 0.0))
        ceiling.poly("ceiling", [(p[0], p[1] + CEIL_Y, p[2]) for p in reversed(up)], (0.0, -1.0, 0.0))

for ci, c in enumerate(corridors):
    f = Frame(c)
    theme = c["theme"]
    rng = random.Random(SEED * 1000 + ci)
    pillar_mat = "stone" if ci % 2 else "stone_b"
    t_lo, t_hi = c["t0"] + END, c["t1"] - END
    # Heavy lintels where the corridor opens into a junction's curves.
    for node, tl in ((c["a"], c["t0"] + 0.3), (c["b"], c["t1"] - 0.3)):
        if len(ml.nb[node]) > 2:
            f.box(arch, "stone_b", tl - 0.3, tl + 0.3, -HALF, HALF, 4.45, CEIL_Y, "ends bottom")
    if t_hi - t_lo < 0:
        continue
    # Stations: pillar pairs + a beam; the middle one of a long corridor is a gate (pylons).
    n = max(1, int(round((t_hi - t_lo) / STATION)) + 1)
    ts = [t_lo + k * (t_hi - t_lo) / (n - 1) for k in range(n)] if n > 1 else [(t_lo + t_hi) / 2]
    gate = n // 2 if (t_hi - t_lo >= 12 and theme in ("hall", "gallery", "steps")) else -1
    for k, t in enumerate(ts):
        heavy = k == gate
        wf = 0.72 if heavy else 0.45   # Pillar front face, in from the wall.
        hw = 0.7 if heavy else 0.4
        for side in (1, -1):
            f.wbox(arch, pillar_mat, side, t - hw, t + hw, 0, wf, 0.45, 4.1, "front ends")
            f.wbox(arch, "trim", side, t - hw - 0.1, t + hw + 0.1, 0, wf + 0.1, 0, 0.45,
                   "front ends top")
            f.wbox(arch, "trim", side, t - hw - 0.12, t + hw + 0.12, 0, wf + 0.14, 4.1, 4.6,
                   "front ends bottom")
            if heavy:
                f.wbox(trim, "trim", side, t - hw + 0.1, t + hw - 0.1, wf, wf + 0.03, 1.2, 3.6,
                       "front ends top bottom")
        bw = 0.6 if heavy else 0.32
        f.box(arch, "stone_b" if heavy else pillar_mat, t - bw, t + bw, -HALF, HALF,
              4.45 if heavy else 4.6, CEIL_Y, "ends bottom")
        # Torches: on every other station; both sides in halls and at gates.
        if k % 2 == 0 or heavy:
            both = theme in ("hall", "gallery") or heavy
            for side in ((1, -1) if both else ((1,) if k % 4 == 0 else (-1,))):
                torch(f, side, t, wf + 0.14 if not heavy else wf)
    # Bays between pillars: the theme's props.
    for k in range(n - 1):
        tb = (ts[k] + ts[k + 1]) / 2
        for side in (1, -1):
            r = rng.random()
            if theme == "gallery" and k % 2 == 0:
                statue(f, side, tb)
            elif theme == "glyphs":
                glyph_panel(f, side, tb, rng)
                if (k + (side > 0)) % 2 == 0:
                    brazier(f, side, tb)
            elif theme == "storage" and r < 0.55:
                pots(f, side, tb, rng)
            elif theme == "steps" and r < 0.5:
                steps(f, side, tb)
            elif r < (0.35 if theme == "gallery" else 0.5):
                blocks(f, side, tb, rng)

models = os.path.join(content, "models/env")
os.makedirs(models, exist_ok=True)
os.makedirs(os.path.join(content, "materials/env"), exist_ok=True)
MESHES = {"architecture": arch, "props": props, "flames": flames, "trim": trim,
          "details": details, "ceiling": ceiling, "walls": walls}
for old in ("grout.glb", "grout.glb.import.json"):     # Made by an earlier version.
    if os.path.exists(os.path.join(models, old)):
        os.remove(os.path.join(models, old))
if os.path.exists(os.path.join(content, "materials/env/grout.material.json")):
    os.remove(os.path.join(content, "materials/env/grout.material.json"))
for name in MESHES:                                     # One maze-sized mesh each before.
    for old in (name + ".glb", name + ".glb.import.json"):
        if os.path.exists(os.path.join(models, old)):
            os.remove(os.path.join(models, old))


def region_centre(key):
    return (MAZE_MIN + (key[0] + 0.5) * REGION, 0.0, MAZE_MIN + (key[1] + 0.5) * REGION)


PIECES = []  # (mesh name, region key, model path) for the scene entities.
for name, mesh in MESHES.items():
    folder = os.path.join(models, name)
    os.makedirs(folder, exist_ok=True)
    for f in os.listdir(folder):
        os.remove(os.path.join(folder, f))
    for key, part in sorted(mesh.regions().items()):
        file = f"{name}_{key[0] + 1}{key[1] + 1}.glb"
        write_glb(os.path.join(folder, file), part, region_centre(key))
        imp = {"type": "model_import", "version": 1,
               "materials": {m: f"materials/env/{m}.material.json" for m in sorted(part.parts)}}
        json.dump(imp, open(os.path.join(folder, file + ".import.json"), "w"), indent=2)
        PIECES.append((name, key, f"models/env/{name}/{file}"))
    print(f"{name}: {mesh.tris()} triangles in {len(mesh.regions())} regions, "
          f"slots {sorted(mesh.parts)}")
for name, fields in MATERIALS.items():
    m = {"type": "material", "version": 2, **fields}
    json.dump(m, open(os.path.join(content, f"materials/env/{name}.material.json"), "w"),
              indent=2)
for name, fields in RESTYLE.items():
    json.dump({"type": "material", "version": 2, **fields},
              open(os.path.join(content, f"materials/{name}.material.json"), "w"), indent=2)

# The lamp prefabs, written only when missing (Vlad may tune them in the editor).
for k, (name, light) in enumerate([("Torch", TORCH_LIGHT), ("Fire Bowl", BOWL_LIGHT)]):
    path = os.path.join(content, LAMP_PREFABS[name])
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        root = {"id": f"e_c01400{3 + k}0", "name": name,
                "components": {"PointLight": {f: v for f, v in light.items() if f != "haze"}}}
        json.dump({"type": "prefab", "version": 1, "entities": [root]}, open(path, "w"), indent=2)

# --- scene commands -------------------------------------------------------------------------
ids = {e["name"]: e["id"] for e in scene["entities"]}
scene_floor = next(e for e in scene["entities"] if e["name"] == "Floor")
# Deleting a group deletes its children too.
cmds = [{"cmd": "entity.delete", "id": e["id"]} for e in scene["entities"]
        if e["id"].startswith("e_e9a7") and not e.get("parent", "").startswith("e_e9a7")]
# The rock ("Maze Walls", tools/maze_layout.py) stays for the menu view, behind the lit wall
# faces: not Static (Env Architecture holds the lit faces), the cheap `wall` material.
for e in scene["entities"]:
    if e["name"] == "Maze Walls" and "Static" in e["components"]:
        cmds.append({"cmd": "component.remove", "id": e["id"], "component": "Static"})
    if "DirectionalLight" in e["components"] and "AmbientLight" not in e["components"]:
        cmds.append({"cmd": "entity.delete", "id": e["id"]})  # No sun underground.


def entity(n, name, comps, layer=""):
    cmds.append({"cmd": "entity.create", "entity": {
        "id": f"e_e9a7{n:04x}", "name": name, "layer": layer, "components": comps}})


names = list(MESHES)
for name, key, path in PIECES:
    comps = {"Transform": {"position": list(region_centre(key))}, "Mesh": {"mesh": path}}
    if name != "flames":
        comps["Static"] = {"lightmap_scale": LIGHTMAP_SCALE[name]} if name in LIGHTMAP_SCALE else {}
    entity(0x200 + names.index(name) * 0x10 + key[0] * REGIONS + key[1],
           f"Env {name.capitalize()} {key[0] + 1}-{key[1] + 1}", comps, "scenery")
# Dark, warm tomb air: no sun (a dungeon), a dim warm fill, fog swallowing the far end of each
# corridor; the torch lamps light it (in the bake).
entity(10, "Atmosphere", {
    "Look": {"exposure": 0.6, "contrast": 1.12, "saturation": 0.95, "warmth": 0.0,
             "vignette": 0.4, "bloom": 0.5, **FOG},
    "BakedLighting": {"texels_per_meter": 8, "max_size": 1400, "samples": 128, "bounces": 2, "sun_samples": 16,
                      "denoise": True, "ao_strength": 0.7, "ao_distance": 0.8}})
# The lamps, grouped under "Env Lights" (the Lighting window lists them).
# Each lamp is an instance of its prefab (LAMP_PREFABS): change a prefab's light in the
# editor and all its lamps follow. Only HAZE, when on, is set per lamp.
entity(11, "Env Lights", {"Transform": {}}, "lights")
for k, (name, p, light) in enumerate(lamps):
    comps = {"Transform": {"position": [round(v, 3) for v in p]}}
    if HAZE:
        comps["PointLight"] = {"haze": HAZE}
    cmds.append({"cmd": "entity.create", "entity": {
        "id": f"e_e9a7{0x100 + k:04x}", "name": f"{name} {k + 1:03d}", "parent": "e_e9a7000b",
        "layer": "lights", "prefab": LAMP_PREFABS[name], "components": comps}})
light = next(e for e in scene["entities"] if "AmbientLight" in e["components"])
cmds.append({"cmd": "component.set", "id": light["id"], "component": "AmbientLight",
             "value": {"color": AMBIENT_COLOR, "intensity": AMBIENT}})
if "DirectionalLight" in light["components"]:  # No sun underground (engine: no sun at all).
    cmds.append({"cmd": "component.remove", "id": light["id"], "component": "DirectionalLight"})
if light["name"] != "Ambient Light":
    cmds.append({"cmd": "entity.rename", "id": light["id"], "name": "Ambient Light"})
railway = next(e for e in scene["entities"] if "RailNetwork" in e["components"])
cmds.append({"cmd": "component.set", "id": railway["id"], "component": "RailNetwork",
             "value": RAILWAY})
if "Static" in scene_floor["components"]:  # Under the lit slabs: needs no lightmap.
    cmds.append({"cmd": "component.remove", "id": ids["Floor"], "component": "Static"})
json.dump(cmds, open(os.path.join(out_dir, "scene.json"), "w"), indent=1)
print(f"{len(corridors)} corridors, {len(lamps)} lamps, "
      f"themes {sorted((c['theme'] for c in corridors))}")
