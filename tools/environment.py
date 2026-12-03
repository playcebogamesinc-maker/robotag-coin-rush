#!/usr/bin/env python3
"""Coin Rush's level look: a dark near-future spaceship interior built from basic shapes
(docs/environment.md; Vlad's concept C "Simple deck", Dec 1 2026).

Reads the maze (main.rails.json) and writes:
  - content/models/env/<kind>/<kind>_11.glb: every panel, frame, prop and lamp strip merged
    into four meshes (architecture, details: Static, lit by the bake; glow: screens;
    ceiling_lights: the strips whose colour follows the round, code/core/coin_rush.cpp);
  - content/materials/env/*.material.json (+ the restyled rail / wall / floor materials);
  - the scene: layers main.scenery.layer.json (the four Env entities) and
    main.lights.layer.json (the baked ceiling lamps, prefab instances) are replaced; in
    main.scene.json the Atmosphere (Look, BakedLighting) and the Ambient Light are set.
Only static scenery: rails, platforms, robots and UI are never touched. Python only (no rt):
the files are written as the engine saves them.

Usage (from the engine root):
  python3 games/coin-rush/tools/environment.py games/coin-rush
Then bake in the editor (Window > Lighting).

Corridors: every rail is a corridor 4 m wide (walls 2 m from the rail), 5.6 m high. Dark steel
wall ribs every ~3.5 m, a portal frame where each corridor meets a junction; between them bays of light grey panels, a dark
kick band, an orange stripe and a dark duct under the ceiling. A lamp strip runs down the middle
of the ceiling in every bay, a ring over every junction. Some bays get a door, a console or an
orange handrail; most stay plain (Vlad: simpler, fewer details). Nothing comes closer than
1.4 m to a rail (consoles), the junction squares stay empty, the lintels start at 4.6 m (the follow
camera rides about 3.9 m up)."""
import json, math, os, random, re, struct, sys

WALL_H = 5.6         # Walls reach the ceiling.
CEIL_Y = 5.6
WALL_SKIN = 0.02     # The lit wall faces sit this far in front of the "Wall NN" boxes.
HALF = 2.0           # Rail centre to wall face.
BAY = 3.5            # About this far between frames.
SEED = 7
MAZE_MIN = -27.0     # The maze spans -27..27 m on x and z (tools/maze_layout.py).
# One mesh per kind (REGIONS 1): Vlad's editor is a Debug build and pays for every draw call
# (3 x 3 regions were tried on Nov 29 2026 and dropped). Mesh.regions keeps the split ready.
REGION = 54.0
REGIONS = 1
AMBIENT = 0.025      # A very dim cool fill everywhere (no sun): the ceiling lamps do the rest.
AMBIENT_COLOR = [0.55, 0.65, 0.9]
# What a side bay holds (weights). Plain = just the panels.
BAY_KINDS = [("plain", 0.55), ("door", 0.15), ("console", 0.12), ("handrail", 0.18)]
# Polish plan S8: a few wall vents breathe steam from the kick band (content/fx/vent_steam.fx.json,
# priority 0: thin far away, paused behind the camera), at least VENT_APART m from each other,
# and the ship hums everywhere (content/sounds/ambience/ship_hum.sound.json on Atmosphere).
VENTS = 6
VENT_APART = 14.0
VENT_Y = 0.25
SHIP_HUM = {"sound": "sounds/ambience/ship_hum.sound.json"}

# Material slot -> material file (content/materials/env/); the files are made by the tool too.
# Textures from tools/textures.py, 2 m per image (tiling 0.5); the meshes carry UVs that project
# each face along its main axis in world metres (write_glb), the floor is projected from above.
# bands 1: lamp light falls off smoothly like the concept renders (toon steps it into rings otherwise).
METAL = {"rim": False, "shadow_tint": [0.45, 0.5, 0.62], "band_softness": 0.3, "bands": 1}
MATERIALS = {
    "wall":    {**METAL, "base_map": "textures/env/panels.png",
                "normal_map": "textures/env/panels_n.png", "mapping": "uv",
                "tiling": [0.5, 0.5], "roughness": 0.55, "base_color": [0.66, 0.67, 0.69]},
    "door":    {**METAL, "base_map": "textures/env/panels.png",
                "normal_map": "textures/env/panels_n.png", "mapping": "uv",
                "tiling": [0.5, 0.5], "roughness": 0.5, "base_color": [0.62, 0.64, 0.67]},
    "floor":   {**METAL, "base_map": "textures/env/plates.png",
                "normal_map": "textures/env/plates_n.png", "mapping": "world",
                "tiling": [0.5, 0.5], "roughness": 0.5, "specular": True,
                "base_color": [0.85, 0.87, 0.9]},
    "ceiling": {**METAL, "base_map": "textures/env/plates.png", "mapping": "uv",
                "tiling": [0.5, 0.5], "roughness": 0.8, "base_color": [0.32, 0.33, 0.36]},
    "frame":   {**METAL, "base_color": [0.085, 0.09, 0.105], "roughness": 0.4, "specular": True},
    # The orange stripes, console bands and handrails glow a little, like the concept's (engine
    # M27 glow: blooms on Medium / High, the same colour on Low). Polish plan S8.
    "orange":  {**METAL, "base_color": [0.85, 0.3, 0.05], "roughness": 0.45, "specular": True,
                "glow": 0.5, "glow_color": [1.0, 0.36, 0.06]},
    "hazard":  {**METAL, "base_map": "textures/env/hazard.png", "mapping": "uv",
                "tiling": [0.5, 0.5], "roughness": 0.7, "base_color": [1.0, 1.0, 1.0]},
    "white":   {**METAL, "base_color": [0.72, 0.73, 0.74], "roughness": 0.45, "specular": True},
    "screen":  {"family": "emissive", "base_color": [0.2, 0.8, 1.0], "intensity": 1.6,
                "hot_core": False},
    # The strips' first-round look; the game swaps in ceiling_light_<colour> each round.
    "ceiling_light": {"family": "emissive", "base_color": [1.0, 0.78, 0.22], "intensity": 1.8,
                      "hot_core": True},
}
# The round colours (tools/platform.py ROUNDS, code/core/coins.hpp kLevels): the ceiling
# strips glow in the colour of the round, like the platforms.
ROUNDS = {
    "yellow": [1.0, 0.78, 0.22],
    "green":  [0.30, 1.0, 0.45],
    "blue":   [0.30, 0.55, 1.0],
    "red":    [1.0, 0.32, 0.16],
    "violet": [0.78, 0.40, 1.0],
    "white":  [1.0, 1.0, 1.0],  # The menu (Vlad, Dec 3 2026): neutral until you tap to play.
}
# Existing materials restyled: the maze wall boxes (their tops = the hull seen in the menu; they
# hide behind the lit wall faces while playing, so they stay cheap: no normal map), the ground
# under the walls, the grooved track (dark steel).
RESTYLE = {
    "wall":  {"base_map": "textures/env/plates.png", "mapping": "world", "tiling": [0.33, 0.33],
              "roughness": 0.7, "rim": False, "shadow_tint": [0.45, 0.5, 0.62],
              "band_softness": 0.3, "base_color": [0.42, 0.44, 0.48]},
    "floor": {"base_color": [0.03, 0.03, 0.035], "roughness": 0.9, "rim": False},
    "rail":        {"base_color": [0.13, 0.135, 0.15], "roughness": 0.3, "specular": True,
                    "rim": False, "shadow_tint": [0.45, 0.5, 0.62]},
    "rail_groove": {"base_color": [0.035, 0.035, 0.04], "roughness": 0.6, "rim": False},
}
# The baked ceiling lamps, white so the panels keep their colour. Tinting their light with the
# round needs engine request #18 (docs/engine-requests/tinted-baked-lights.md); until then only
# the strips change colour.
LAMP_COLOR = [0.86, 0.92, 1.0]
# Vlad, Dec 2 2026: the first bakes (7 / 8, then 3 / 3.5) were too bright; at 1.5 / 1.8 with
# a 150 deg cone (Dec 2) the lamps made no visible light (Vlad, Dec 3). Toon light is linear in
# the bake (no sun = no bands): half the intensity = half as bright. A narrower cone (120 deg)
# puts pools of light on the floor and the walls under each lamp, darker between them.
# Spotlights pointing down (LAMP_ROTATION): a point light only 0.55 m under the ceiling burnt
# bright spots into it (Vlad, Dec 2 2026); the ceiling gets only bounce light.
CEILING_LIGHT = {"color": LAMP_COLOR, "intensity": 2.2, "range": 7.0, "radius": 0.3,
                 "angle": 120.0, "softness": 0.6}
JUNCTION_LIGHT = {"color": LAMP_COLOR, "intensity": 2.6, "range": 7.5, "radius": 0.4,
                  "angle": 120.0, "softness": 0.6}
# Each lamp also has a small real-time light in the round's colour (Vlad, Dec 3 2026: the
# strips should make light): it tints the strip's housing, the ceiling and the upper walls round
# it and glows in the air (haze). The game recolours it each round (code/core/coin_rush.cpp
# light_ceiling); the quality profile draws only the nearest few (max_lights).
ROUND_LIGHT_NAME = "Round Light"
ROUND_LIGHT = {"color": [1.0, 0.78, 0.22], "intensity": 0.3, "range": 3.5, "radius": 0.1,
               "mode": "realtime", "haze": 0.6}
LAMP_KIND = "SpotLight"
LAMP_ROTATION = [-90.0, 0.0, 0.0]   # -Z (the cone's axis) points down.
LAMP_PREFABS = {"Ceiling Light": ("prefabs/ceiling_light.prefab.json", CEILING_LIGHT, "e_c0140050"),
                "Junction Light": ("prefabs/junction_light.prefab.json", JUNCTION_LIGHT, "e_c0140060")}
STRIP_DROP = 0.3     # The strips hang this far below the ceiling (housing).
LAMP_Y = CEIL_Y - STRIP_DROP - 0.25
# fog_end 34: the game stops drawing platforms past 30 m from the player (kCoinDrawDistance).
FOG = {"fog": 1.0, "fog_start": 8.0, "fog_end": 34.0, "fog_color": [0.004, 0.005, 0.008],
       "fog_from_sky": False}
# exposure is in stops (0 = as is, -1 = half as bright): the Egyptian look's 0.6 brightened 1.5x.
LOOK = {"exposure": -0.5, "contrast": 1.1, "saturation": 1.0, "vignette": 0.45, "bloom": 0.5, **FOG}
BAKED = {"max_size": 1400, "ao_strength": 0.7, "ao_distance": 0.8}
DETAIL_SCALE = 0.4   # Lightmap density of the small details (every face is a chart).


class Mesh:
    """Triangles per material slot; front faces counter-clockwise, flat normals."""

    def __init__(self):
        self.parts = {}

    def poly(self, mat, pts, n):
        pos, nor, idx = self.parts.setdefault(mat, ([], [], []))
        base = len(pos)
        pos.extend(pts)
        nor.extend([n] * len(pts))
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
        for mat, (pos, nor, idx) in self.parts.items():
            for k in range(0, len(idx), 3):
                tri = idx[k:k + 3]
                cx = sum(pos[i][0] for i in tri) / 3
                cz = sum(pos[i][2] for i in tri) / 3
                key = (min(max(int((cx - MAZE_MIN) // REGION), 0), REGIONS - 1),
                       min(max(int((cz - MAZE_MIN) // REGION), 0), REGIONS - 1))
                dst = out.setdefault(key, Mesh()).parts.setdefault(mat, ([], [], []))
                for i in tri:
                    dst[2].append(len(dst[0]))
                    dst[0].append(pos[i])
                    dst[1].append(nor[i])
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

    for i, (name, (pos, nor, idx)) in enumerate(sorted(mesh.parts.items())):
        r = lambda v: round(v, 4)
        uvs = [tuple(map(r, face_uv(p, n))) for p, n in zip(pos, nor)]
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
project = sys.argv[1]
content = os.path.join(project, "content")
scene_path = os.path.join(content, "scenes/main.scene.json")
rails = json.load(open(os.path.join(content, "scenes/main.rails.json")))
nodes = {n["id"]: n for n in rails["nodes"]}
# Port angles (unrotated nodes): 0 north (-z), 90 west (-x), 180 south (+z), 270 east (+x).
ANGLE_DIR = {0: (0, -1), 90: (-1, 0), 180: (0, 1), 270: (1, 0)}


def node_dirs(n):
    return {ANGLE_DIR[int(round(a)) % 360] for a in n["ports"]}


corridors = []
for e in rails["edges"]:
    a, b = nodes[e["from"][0]], nodes[e["to"][0]]
    ax, az, bx, bz = a["position"][0], a["position"][2], b["position"][0], b["position"][2]
    assert ax == bx or az == bz, "corridors must be straight: " + e["id"]
    if (bx, bz) < (ax, az):
        a, b, ax, az, bx, bz = b, a, bx, bz, ax, az
    length = abs(bx - ax) + abs(bz - az)
    d = ((bx - ax) / length, (bz - az) / length)
    corridors.append({"a": a, "b": b, "o": (ax, az), "d": d, "s": (-d[1], d[0]), "L": length})
class Frame:
    """Corridor-local coordinates: t along the rail from its first node, o across (+-HALF =
    the walls), y up; w = distance in from the wall on side `side` (+1 / -1)."""

    def __init__(self, c):
        self.c = c

    def world(self, t, o):
        (ox, oz), (dx, dz), (sx, sz) = self.c["o"], self.c["d"], self.c["s"]
        return (ox + dx * t + sx * o, oz + dz * t + sz * o)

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
        mesh.box(mat, (min(p[0], q[0]), y0, min(p[1], q[1])),
                 (max(p[0], q[0]), y1, max(p[1], q[1])), self.dirs(1, faces))

    def wbox(self, mesh, mat, side, t0, t1, w0, w1, y0, y1, faces=None):
        p = self.world(t0, side * (HALF - w0))
        q = self.world(t1, side * (HALF - w1))
        mesh.box(mat, (min(p[0], q[0]), y0, min(p[1], q[1])),
                 (max(p[0], q[0]), y1, max(p[1], q[1])), self.dirs(side, faces))

    def at(self, side, t, w):
        return self.world(t, side * (HALF - w))





arch, details = Mesh(), Mesh()       # Static: lit by the bake.
glow, strips = Mesh(), Mesh()        # Emissive, not Static: screens; the round-coloured strips.
lamps = []                           # (prefab name, position)


def ring(mesh, mat, x, z, y, r0, r1, normal_y, segments=24):
    """A flat ring (annulus) facing up (+1) or down (-1)."""
    for k in range(segments):
        a0, a1 = 2 * math.pi * k / segments, 2 * math.pi * (k + 1) / segments
        p = [(x + r0 * math.cos(a0), y, z + r0 * math.sin(a0)),
             (x + r1 * math.cos(a0), y, z + r1 * math.sin(a0)),
             (x + r1 * math.cos(a1), y, z + r1 * math.sin(a1)),
             (x + r0 * math.cos(a1), y, z + r0 * math.sin(a1))]
        if normal_y > 0:
            p.reverse()
        mesh.poly(mat, p, (0, normal_y, 0))


def door(f, side, tc):
    """A closed sliding door: dark frame, two grey leaves, a hazard band across them."""
    f.wbox(details, "frame", side, tc - 1.0, tc + 1.0, 0, 0.12, 0, 2.9, "front ends top")
    f.wbox(details, "door", side, tc - 0.8, tc - 0.01, 0.12, 0.13, 0, 2.7, "front")
    f.wbox(details, "door", side, tc + 0.01, tc + 0.8, 0.12, 0.13, 0, 2.7, "front")
    f.wbox(details, "hazard", side, tc - 0.8, tc + 0.8, 0.13, 0.135, 1.15, 1.45,
           "front top bottom")


def console(f, side, tc):
    """A wall console: white base, orange band, dark head with a glowing screen."""
    f.wbox(details, "white", side, tc - 0.45, tc + 0.45, 0, 0.6, 0, 0.85, "front ends top")
    f.wbox(details, "orange", side, tc - 0.46, tc + 0.46, 0.5, 0.62, 0.3, 0.4,
           "front ends top bottom")
    f.wbox(details, "frame", side, tc - 0.4, tc + 0.4, 0, 0.5, 0.85, 1.5, "front ends top")
    f.wbox(glow, "screen", side, tc - 0.34, tc + 0.34, 0.5, 0.51, 0.92, 1.42, "front")


def handrail(f, side, t0, t1):
    """An orange handrail on three posts along the wall."""
    for y in (0.55, 1.0):
        f.wbox(details, "orange", side, t0, t1, 0.13, 0.2, y, y + 0.06, "front ends top bottom")
    for k in range(3):
        tp = t0 + 0.05 + (t1 - t0 - 0.1) * k / 2
        f.wbox(details, "orange", side, tp - 0.03, tp + 0.03, 0.14, 0.19, 0, 0.55, "front ends")


rng = random.Random(SEED)
vent_spots = []  # (x, z, inward direction x, z) in plain bays: steam vent candidates.
for ci, c in enumerate(corridors):
    f = Frame(c)
    L = c["L"]
    # Wall bands along each side: the lit panel face, a kick band, an orange stripe, a dark
    # duct under the ceiling. A side runs on to the node where the node has no exit that way
    # (T junctions, corners), so the bands stay unbroken.
    for side in (1, -1):
        ext = []
        for node, t_end, sign in ((c["a"], 0.0, -1), (c["b"], L, 1)):
            sd = (round(c["s"][0] * side), round(c["s"][1] * side))
            if sd in node_dirs(node):
                ext.append(t_end - sign * HALF)       # Stops at the block's corner.
            elif len(node["ports"]) == 2:
                ext.append(t_end + sign * HALF)       # Outer corner: up to the next wall.
            else:
                ext.append(t_end)                     # Wall runs on past the T junction.
        t0, t1 = ext
        f.wbox(arch, "wall", side, t0, t1, WALL_SKIN, WALL_SKIN, 0, 4.15, "front")
        f.wbox(arch, "frame", side, t0, t1, 0, 0.06, 0, 0.38, "front top ends")
        f.wbox(arch, "orange", side, t0, t1, 0, 0.035, 2.55, 2.62, "front top bottom ends")
        f.wbox(arch, "frame", side, t0, t1, 0, 0.18, 4.15, CEIL_Y, "front bottom ends")
    # Portal frames where the corridor opens into a junction: posts + a lintel.
    for tp, s0, s1 in ((HALF, HALF, HALF + 0.35), (L - HALF, L - HALF - 0.35, L - HALF)):
        for side in (1, -1):
            f.wbox(arch, "frame", side, s0, s1, 0, 0.35, 0, CEIL_Y, "front ends")
        f.box(arch, "frame", s0, s1, -HALF + 0.35, HALF - 0.35, 4.6, CEIL_Y, "ends bottom")
    # Bays between ribs.
    n = max(1, round((L - 2 * HALF) / BAY))
    edges = [HALF + k * (L - 2 * HALF) / n for k in range(n + 1)]
    for t in edges[1:-1]:      # Ribs: wall posts (no ceiling beams: they hid the lamp strips).
        for side in (1, -1):
            f.wbox(arch, "frame", side, t - 0.18, t + 0.18, 0, 0.22, 0, CEIL_Y, "front ends")
    for b0, b1 in zip(edges, edges[1:]):
        a0 = b0 + (0.35 if b0 == HALF else 0.18)   # Clear of the portal / rib.
        a1 = b1 - (0.35 if b1 == L - HALF else 0.18)
        mid = (b0 + b1) / 2
        # The lamp strip down the middle of the ceiling and its baked lamp.
        # It hangs in a dark housing STRIP_DROP below the ceiling, so the follow camera sees it
        # down the corridor.
        f.box(details, "frame", a0 + 0.05, a1 - 0.05, -0.22, 0.22, CEIL_Y - STRIP_DROP, CEIL_Y,
              "ends front back")
        f.box(strips, "ceiling_light", a0 + 0.1, a1 - 0.1, -0.15, 0.15,
              CEIL_Y - STRIP_DROP - 0.02, CEIL_Y - STRIP_DROP, "ends bottom front back")
        x, z = f.world(mid, 0)
        lamps.append(("Ceiling Light", (x, LAMP_Y, z)))
        for side in (1, -1):
            kind = rng.choices([k for k, _ in BAY_KINDS], [w for _, w in BAY_KINDS])[0]
            if kind == "door" and a1 - a0 >= 2.3:
                door(f, side, mid)
            elif kind == "console":
                console(f, side, mid)
            elif kind == "handrail":
                handrail(f, side, a0 + 0.15, a1 - 0.15)
            elif kind == "plain":
                vx, vz = f.world(mid, side * (HALF - 0.12))
                vent_spots.append((vx, vz, -c["s"][0] * side, -c["s"][1] * side))
    # The corridor's floor and ceiling. The ceiling faces down only, so the top-down menu view
    # still looks into the maze.
    f.box(arch, "floor", HALF, L - HALF, -HALF, HALF, 0.0, 0.003, "top")
    f.box(arch, "ceiling", HALF, L - HALF, -HALF, HALF, CEIL_Y - 0.003, CEIL_Y, "bottom")

# Junction squares: floor, ceiling, a hazard ring on the floor, a lamp ring above.
for n in nodes.values():
    x, z = n["position"][0], n["position"][2]
    arch.box("floor", (x - HALF, 0.0, z - HALF), (x + HALF, 0.003, z + HALF), {(0, 1, 0)})
    arch.box("ceiling", (x - HALF, CEIL_Y - 0.003, z - HALF), (x + HALF, CEIL_Y, z + HALF),
             {(0, -1, 0)})
    ring(details, "hazard", x, z, 0.006, 1.55, 1.85, 1)
    ring(strips, "ceiling_light", x, z, CEIL_Y - 0.03, 0.9, 1.1, -1)  # flush: no lintel hides it
    lamps.append(("Junction Light", (x, LAMP_Y, z)))

# --- files ----------------------------------------------------------------------------------
models = os.path.join(content, "models/env")
mat_dir = os.path.join(content, "materials/env")
MESHES = {"architecture": arch, "details": details, "glow": glow, "ceiling_lights": strips}
STATIC = {"architecture": {}, "details": {"lightmap_scale": DETAIL_SCALE}}
for kind in os.listdir(models) if os.path.isdir(models) else []:   # Earlier looks' meshes.
    if kind not in MESHES:
        folder = os.path.join(models, kind)
        for f_ in os.listdir(folder):
            os.remove(os.path.join(folder, f_))
        os.rmdir(folder)
os.makedirs(mat_dir, exist_ok=True)
for f_ in os.listdir(mat_dir):
    os.remove(os.path.join(mat_dir, f_))
for name, prefab in (("Torch", "torch_light"), ("Fire Bowl", "bowl_light")):  # Egyptian lamps.
    path = os.path.join(content, f"prefabs/{prefab}.prefab.json")
    if os.path.exists(path):
        os.remove(path)


def region_centre(key):
    return (MAZE_MIN + (key[0] + 0.5) * REGION, 0.0, MAZE_MIN + (key[1] + 0.5) * REGION)


def dump(obj, path):
    """JSON as the engine writes it: 2-space indent, number lists on one line."""
    text = json.dumps(obj, indent=2)
    text = re.sub(r"\[\s+([-0-9.e,\s]+?)\s+\]",
                  lambda m: "[" + ", ".join(v.strip() for v in m.group(1).split(",")) + "]", text)
    with open(path, "w") as fh:
        fh.write(text + "\n")


PIECES = []  # (mesh name, region key, model path) for the scene entities.
for name, mesh in MESHES.items():
    folder = os.path.join(models, name)
    os.makedirs(folder, exist_ok=True)
    for f_ in os.listdir(folder):
        os.remove(os.path.join(folder, f_))
    for key, part in sorted(mesh.regions().items()):
        file = f"{name}_{key[0] + 1}{key[1] + 1}.glb"
        write_glb(os.path.join(folder, file), part, region_centre(key))
        imp = {"type": "model_import", "version": 1,
               "materials": {m: f"materials/env/{m}.material.json" for m in sorted(part.parts)}}
        json.dump(imp, open(os.path.join(folder, file + ".import.json"), "w"), indent=2)
        PIECES.append((name, key, f"models/env/{name}/{file}"))
    print(f"{name}: {mesh.tris()} triangles, slots {sorted(mesh.parts)}")
for name, fields in MATERIALS.items():
    dump({"type": "material", "version": 2, **fields},
         os.path.join(mat_dir, f"{name}.material.json"))
for colour, rgb in ROUNDS.items():
    dump({"type": "material", "version": 2, **MATERIALS["ceiling_light"], "base_color": rgb},
         os.path.join(mat_dir, f"ceiling_light_{colour}.material.json"))
for name, fields in RESTYLE.items():
    dump({"type": "material", "version": 2, **fields},
         os.path.join(content, f"materials/{name}.material.json"))
# The lamp prefabs, written only when missing (Vlad may tune them in the editor: every lamp of
# that kind follows): the baked white spot, and the round-coloured real-time light as a child.
for name, (path, light, pid) in LAMP_PREFABS.items():
    full = os.path.join(content, path)
    if not os.path.exists(full):
        dump({"type": "prefab", "version": 1,
              "entities": [{"id": pid, "name": name,
                            "components": {"Transform": {"rotation": LAMP_ROTATION},
                                           LAMP_KIND: light}},
                           {"id": pid[:-1] + "1", "name": ROUND_LIGHT_NAME, "parent": pid,
                            "components": {"PointLight": ROUND_LIGHT}}]}, full)

# --- scene ----------------------------------------------------------------------------------
scenes = os.path.join(content, "scenes")
scene_id = json.load(open(scene_path))["id"]
names = list(MESHES)
scenery = []
for name, key, path in PIECES:
    comps = {"Transform": {"position": list(region_centre(key))}, "Mesh": {"mesh": path}}
    if all(v == 0 for v in comps["Transform"]["position"]):
        del comps["Transform"]
    if name in STATIC:
        comps["Static"] = STATIC[name]
    title = " ".join(w.capitalize() for w in name.split("_"))
    scenery.append({"id": f"e_e9a7{0x200 + names.index(name) * 0x10 + key[0] * REGIONS + key[1]:04x}",
                    "name": f"Env {title} {key[0] + 1}-{key[1] + 1}", "components": comps})
# Steam vents: spread out, picked with their own seed (the meshes above don't change).
vents = []
for spot in random.Random(SEED + 1).sample(vent_spots, len(vent_spots)):
    if len(vents) == VENTS:
        break
    if all(math.hypot(spot[0] - v[0], spot[1] - v[1]) >= VENT_APART for v in vents):
        vents.append(spot)
for k, (x, z, nx, nz) in enumerate(sorted(vents)):
    yaw = round(math.degrees(math.atan2(nx, nz)), 1)  # The entity's +Z points into the corridor.
    scenery.append({"id": f"e_e9a7{0x300 + k:04x}", "name": f"Env Vent {k + 1}",
                    "components": {"Transform": {"position": [round(x, 3), VENT_Y, round(z, 3)],
                                                 "rotation": [0.0, yaw, 0.0]},
                                   "EffectSource": {"effect": "fx/vent_steam.fx.json"}}})
dump({"type": "layer", "version": 1, "scene": scene_id, "entities": scenery},
     os.path.join(scenes, "main.scenery.layer.json"))
lights = [{"id": "e_e9a7000b", "name": "Env Lights", "components": {}}]
counts = {}
for k, (name, p) in enumerate(lamps):
    counts[name] = counts.get(name, 0) + 1
    lights.append({"id": f"e_e9a7{0x100 + k:04x}", "name": f"{name} {counts[name]:03d}",
                   "parent": "e_e9a7000b", "prefab": LAMP_PREFABS[name][0],
                   "components": {"Transform": {"position": [round(v, 3) for v in p]}}})
dump({"type": "layer", "version": 1, "scene": scene_id, "entities": lights},
     os.path.join(scenes, "main.lights.layer.json"))
# The scene file itself: Atmosphere and the ambient fill.
main = json.load(open(scene_path))
for e in main["entities"]:
    if e["name"] == "Atmosphere":
        e["components"]["Look"] = LOOK
        e["components"]["BakedLighting"] = BAKED
        e["components"]["AudioSource"] = SHIP_HUM
    if "AmbientLight" in e["components"]:
        e["components"]["AmbientLight"] = {"color": AMBIENT_COLOR, "intensity": AMBIENT}
dump(main, scene_path)
print(f"{len(corridors)} corridors, {len(lamps)} lamps "
      f"({', '.join(f'{v} {k}' for k, v in counts.items())})")
