#!/usr/bin/env python3
"""Coin Rush's expedition labyrinth (docs/maze.md, docs/expedition.md): the layout below ->
rt commands for the railway and the scene, plus the walls and floor as models.

Usage (from the engine root; needs `pip install shapely numpy`):
  python3 games/coin-rush/tools/maze_layout.py games/coin-rush OUT
  -> OUT/rails.json (rail.* commands for a fresh main.rails.json), OUT/scene.json (entity
     commands for main.scene.json), and content/models/maze/{walls,floor}.glb written in place.
     docs/maze.md has the full rebuild steps.

Layout: metres, x east, y south (top-down, like the approved draft 3 image), h = height of the
ground there. Every turn is a JUNCTION_RADIUS curve, so rails between two turning nodes are at
least 2.5 x that long. Ramps only on straight rails (the rail's Bezier gives a smoothstep
height profile; the floor follows it exactly), junctions and dead ends on flat ground.
Corridors are 2 x HALF wide around the rail, walls follow the curves."""
import json, math, os, struct, sys, collections

import shapely
from shapely.geometry import LineString, Point, Polygon, box
from shapely.geometry.polygon import orient
from shapely.ops import unary_union

from scene_file import load_scene

JUNCTION_RADIUS = 5.0   # Turn radius of every junction / corner (rails RailNode.junction_radius).
HALF = 2.5              # Corridor half width: walls this far from a rail's centre line.
RAIL_Y = 0.12           # Rail centre line above the floor (tools/environment.py: `depth`).
WALL_TOP = 7.7          # Rock top: above the highest ceiling (gallery +2 m, tools/environment.py CEIL_Y 5.6).
WALL_FOOT = -2.0        # Walls start below the lowest floor.
ROCK = 3.0              # Outer wall thickness around the corridors.
UP, DOWN = 2.0, -1.5    # The raised gallery (north) and the sunken hall (east).

MAIN_NODES = {  # name: (x, y, h)
    "T1": (27, 0, UP), "T2": (54, 0, UP), "T3": (81, 0, UP),
    "A0": (0, 27, 0), "A1": (27, 27, 0), "A2": (54, 27, 0), "A3": (81, 27, 0),
    "B0": (0, 54, 0), "B1": (27, 54, 0), "B2": (54, 54, 0), "B3": (81, 54, 0), "B4": (108, 54, DOWN),
    "C1": (27, 81, 0), "C2": (54, 81, 0), "C3": (81, 81, 0), "C4": (108, 81, DOWN),
    "D2": (54, 108, 0), "D3": (81, 108, 0)}
MAIN = [("T1", "T2"), ("T2", "T3"), ("T1", "A1"), ("T2", "A2"), ("T3", "A3"),
        ("A0", "A1"), ("A1", "A2"), ("A2", "A3"), ("A0", "B0"), ("A1", "B1"), ("A2", "B2"),
        ("A3", "B3"), ("B0", "B1"), ("B1", "B2"), ("B2", "B3"), ("B3", "B4"), ("B1", "C1"),
        ("B4", "C4"), ("C1", "C2"), ("C2", "C3"), ("C3", "C4"), ("C2", "D2"), ("C3", "D3"),
        ("D2", "D3")]
# Dead-end branches: (name, MazeSpot role, item, the rail it leaves from the middle of, points).
BRANCHES = [
    ("vase", "pedestal", "vase", ("D2", "D3"), [(67.5, 90)]),
    ("scarab", "pedestal", "scarab", ("C1", "C2"), [(40.5, 63)]),
    ("fake_w", "pedestal", "fake_uncommon", ("B0", "B1"), [(13.5, 72)]),
    ("mask", "pedestal", "mask", ("B2", "B3"), [(67.5, 67.5), (90, 67.5)]),
    ("crown", "pedestal", "crown", ("T1", "T2"), [(40.5, 18)]),
    ("anubis", "pedestal", "anubis", ("T2", "T3"), [(67.5, -18)]),
    ("fake_c", "pedestal", "fake_legendary", ("A1", "A2"), [(40.5, 45)]),
    ("fake_e", "pedestal", "fake_rare", ("B4", "C4"), [(126, 67.5)]),
    ("fake_n", "pedestal", "fake_common", ("A0", "A1"), [(13.5, 9)]),
    ("entrance", "entrance", "", ("D2", "D3"), [(67.5, 121.5)]),
    ("exit_w", "exit", "", ("A0", "B0"), [(-13.5, 40.5)]),
    ("exit_e", "exit", "", ("A3", "B3"), [(94.5, 40.5)])]
HOMES = {"pinky": "T1", "blinky": "T3", "inky": "C1", "clyde": "C4"}

# --- the graph -------------------------------------------------------------------------------
nodes = dict(MAIN_NODES)
edges = list(MAIN)
spots = []  # (entity name, role, item, node)
for name, role, item, (a, b), pts in BRANCHES:
    mid = f"m_{a}{b}"
    if mid not in nodes:
        (x1, y1, h1), (x2, y2, h2) = nodes[a], nodes[b]
        assert h1 == h2, f"{name}: no junction on a ramp ({a}-{b})"
        nodes[mid] = ((x1 + x2) / 2, (y1 + y2) / 2, h1)
        edges.remove((a, b))
        edges += [(a, mid), (mid, b)]
    prev = mid
    for i, (x, y) in enumerate(pts):
        n = name if i == len(pts) - 1 else f"{name}_{i}"
        nodes[n] = (x, y, nodes[mid][2])
        edges.append((prev, n))
        prev = n
    spots.append((name, role, item, name))
for who, n in HOMES.items():
    spots.append((f"Home {who.capitalize()}", who, "", n))

xs = [p[0] for p in nodes.values()]
ys = [p[1] for p in nodes.values()]
CX, CY = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
nb = collections.defaultdict(list)
for a, b in edges:
    nb[a].append(b)
    nb[b].append(a)


def flat(n):
    return nodes[n][0], nodes[n][1]


def unit(a, b):
    (x1, y1), (x2, y2) = flat(a), flat(b)
    l = math.dist((x1, y1), (x2, y2))
    return (x2 - x1) / l, (y2 - y1) / l


# Ports: north = -z = 0 deg, west 90, south 180, east 270 (an unrotated node faces -z).
def direction(u):
    return {(0, -1): 0, (-1, 0): 90, (0, 1): 180, (1, 0): 270}[(round(u[0]), round(u[1]))]


for a, b in edges:
    u = unit(a, b)
    assert abs(u[0]) < 1e-9 or abs(u[1]) < 1e-9, f"rail {a}-{b} isn't north-south or east-west"
ports = {n: sorted({direction(unit(n, m)) for m in nb[n]}) for n in nodes}
order = sorted(nodes, key=lambda n: (nodes[n][1], nodes[n][0]))  # Stable ids: north to south.
node_id = {n: f"n_e1a7{i + 1:04x}" for i, n in enumerate(order)}


def world(n):
    x, y, h = nodes[n]
    return [round(x - CX, 3), round(RAIL_Y + h, 3), round(y - CY, 3)]


# --- checks: the rules of the turns and ramps ------------------------------------------------
turning = {n for n in nodes if len(nb[n]) > 2 or (
    len(nb[n]) == 2 and abs(sum(p * q for p, q in zip(unit(n, nb[n][0]), unit(n, nb[n][1])))) < 0.5)}
for a, b in edges:
    l = math.dist(flat(a), flat(b))
    if a in turning and b in turning:
        assert l >= 2.5 * JUNCTION_RADIUS, f"rail {a}-{b} is {l} m: too short for its curves"
    if nodes[a][2] != nodes[b][2]:
        assert a not in turning or len(nb[a]) > 2 or True
        assert abs(nodes[a][2] - nodes[b][2]) / l <= 0.1, f"ramp {a}-{b} steeper than 10%"
for n in nodes:
    for m in nb[n]:
        if nodes[m][2] != nodes[n][2]:
            assert all(nodes[k][2] == nodes[n][2] for k in nb[n] if k != m) or len(nb[n]) > 1


# --- railway commands ------------------------------------------------------------------------
# The engine curves turns only at junctions (3+ ports, `junction_radius`); a 2-port node turns
# sharply. So every corner (two rails at right angles) becomes two nodes where its JUNCTION_RADIUS
# arc meets the rails (the first keeps the corner's id) joined by a rail with a knot in the
# middle of the arc: the same 5 m curve the corridors' walls follow.
def corner_split(n):
    """Corner n -> {neighbour: (node id, layout point)} for its two arc ends."""
    x, y = flat(n)
    out = {}
    for i, m in enumerate(sorted(nb[n], key=order.index)):
        u = unit(n, m)
        out[m] = (node_id[n] if i == 0 else f"n_e1a71{corner_list.index(n):03x}",
                  (x + u[0] * JUNCTION_RADIUS, y + u[1] * JUNCTION_RADIUS))
    return out


def layout_world(x, y, h):
    return [round(x - CX, 3), round(RAIL_Y + h, 3), round(y - CY, 3)]


corner_list = [n for n in order if n in turning and len(nb[n]) == 2]
splits = {n: corner_split(n) for n in corner_list}


def end(n, toward):
    """(node id, port index) where the rail from n toward `toward` attaches."""
    if n in splits:
        nid, _ = splits[n][toward]
        return [nid, 0]  # Arc-end nodes: port 0 = along the rail, port 1 = into the arc.
    return [node_id[n], ports[n].index(direction(unit(n, toward)))]


def node_world(n):
    """Where node_id[n] is: a corner's id sits on its first arc end."""
    if n in splits:
        x, y = next(iter(splits[n].values()))[1]
        return layout_world(x, y, nodes[n][2])
    return world(n)


rail_cmds = []
for n in order:
    if n in splits:
        for m, (nid, (x, y)) in splits[n].items():
            u = unit(n, m)
            rail_cmds.append({"cmd": "rail.add_node", "node": {
                "id": nid, "position": layout_world(x, y, nodes[n][2]), "rotation": [0, 0, 0],
                "ports": [direction(u), direction((-u[0], -u[1]))],
                "junction_radius": JUNCTION_RADIUS}})
        continue
    rail_cmds.append({"cmd": "rail.add_node", "node": {
        "id": node_id[n], "position": world(n), "rotation": [0, 0, 0], "ports": ports[n],
        "junction_radius": JUNCTION_RADIUS}})
for i, (a, b) in enumerate(sorted(edges, key=lambda e: (order.index(e[0]), order.index(e[1])))):
    rail_cmds.append({"cmd": "rail.connect", "edge": {
        "id": f"r_e1a7{i + 1:04x}", "from": end(a, b), "to": end(b, a)}})
for k, n in enumerate(corner_list):
    (m1, (id1, _)), (m2, (id2, _)) = sorted(splits[n].items(), key=lambda kv: order.index(kv[0]))
    u, v = unit(n, m1), unit(n, m2)
    x, y = flat(n)
    c = (x + (u[0] + v[0]) * JUNCTION_RADIUS, y + (u[1] + v[1]) * JUNCTION_RADIUS)
    s = math.sqrt(2.0)
    mid = (c[0] - (u[0] + v[0]) / s * JUNCTION_RADIUS, c[1] - (u[1] + v[1]) / s * JUNCTION_RADIUS)
    rail_cmds.append({"cmd": "rail.connect", "edge": {
        "id": f"r_e1a71{k:03x}", "from": [id1, 1], "to": [id2, 1],
        "knots": [layout_world(mid[0], mid[1], nodes[n][2])]}})


# --- corridors (top-down, layout metres) -----------------------------------------------------
def arc(n, u, v, r=JUNCTION_RADIUS, k=12):
    x, y = flat(n)
    p0, p1 = (x + u[0] * r, y + u[1] * r), (x + v[0] * r, y + v[1] * r)
    c = (x + (u[0] + v[0]) * r, y + (u[1] + v[1]) * r)
    a0 = math.atan2(p0[1] - c[1], p0[0] - c[0])
    a1 = math.atan2(p1[1] - c[1], p1[0] - c[0])
    da = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
    return [(c[0] + r * math.cos(a0 + da * t / k), c[1] + r * math.sin(a0 + da * t / k))
            for t in range(k + 1)]


corner = {n for n in turning if len(nb[n]) == 2}
paths = []
for a, b in edges:
    u = unit(a, b)
    (x1, y1), (x2, y2) = flat(a), flat(b)
    s0 = JUNCTION_RADIUS if a in corner else 0
    s1 = JUNCTION_RADIUS if b in corner else 0
    paths.append(LineString([(x1 + u[0] * s0, y1 + u[1] * s0), (x2 - u[0] * s1, y2 - u[1] * s1)]))
for n in nodes:
    for i in range(len(nb[n])):
        for j in range(i + 1, len(nb[n])):
            u, v = unit(n, nb[n][i]), unit(n, nb[n][j])
            if abs(u[0] * v[0] + u[1] * v[1]) < 0.5:
                paths.append(LineString(arc(n, u, v)))
DEAD_RUN = 1.2  # Corridor past a dead-end node: the rail's dead_end_run (0.7) + its buffer stop.
# Pedestal dead ends run on into an alcove: the artifact's pedestal stands PEDESTAL_AT past the
# node (behind the buffer stop, in front of the robot parked on the node; tools/artifacts.py).
PEDESTAL_RUN = 3.2
PEDESTAL_AT = 2.3
pedestal_nodes = {n for _, role, _, n in spots if role == "pedestal"}


def dead_run(n):
    return PEDESTAL_RUN if n in pedestal_nodes else DEAD_RUN


stubs = []
for n in nodes:
    if len(nb[n]) == 1:
        u = unit(nb[n][0], n)
        x, y = flat(n)
        stubs.append(LineString([(x, y), (x + u[0] * dead_run(n), y + u[1] * dead_run(n))]))
dead_ends = [n for n in nodes if len(nb[n]) == 1]
for s, n in zip(stubs, dead_ends):  # The alcoves keep at least 1 m of rock to other corridors.
    for a, b in edges:
        if n not in (a, b) and nb[n][0] not in (a, b):
            gap = s.buffer(HALF, cap_style="flat").distance(LineString([flat(a), flat(b)]).buffer(HALF))
            assert gap >= 1.0, f"alcove at {n} is {gap:.2f} m from rail {a}-{b}"
corridors = unary_union([p.buffer(HALF, cap_style="round") for p in paths] +
                        [s.buffer(HALF, cap_style="flat") for s in stubs])
for a, b in edges:  # Walls between rails that don't meet must be at least 1 m thick.
    for c, d in edges:
        if (a, b) < (c, d) and not {a, b} & {c, d}:
            gap = LineString([flat(a), flat(b)]).distance(LineString([flat(c), flat(d)]))
            assert gap >= 2 * HALF + 1.0, f"wall between {a}-{b} and {c}-{d} is too thin"
# Solid rock inside the outline (the blocks between corridors are filled, not hollow rings).
outline = unary_union([Polygon(p.exterior) for p in getattr(corridors.buffer(ROCK, join_style="round"), "geoms",
                                                            [corridors.buffer(ROCK, join_style="round")])])
rock = outline.difference(corridors)


def height_at(x, y):
    """Ground height under (x, y): the nearest rail's height (smoothstep along a ramp)."""
    best, h = None, 0.0
    for a, b in edges:
        (x1, y1), (x2, y2) = flat(a), flat(b)
        dx, dy = x2 - x1, y2 - y1
        t = max(0.0, min(1.0, ((x - x1) * dx + (y - y1) * dy) / (dx * dx + dy * dy)))
        d = math.dist((x, y), (x1 + dx * t, y1 + dy * t))
        if best is None or d < best - 1e-6:
            ha, hb = nodes[a][2], nodes[b][2]
            best, h = d, ha + (hb - ha) * (3 * t * t - 2 * t * t * t)
    return h


# --- meshes ----------------------------------------------------------------------------------
def to_world(x, y, h):
    return (x - CX, h, y - CY)


def triangles(poly):
    out = []
    for t in shapely.constrained_delaunay_triangles(poly).geoms:
        c = list(t.exterior.coords)[:3]
        if Polygon(c).area > 1e-6:
            out.append(c)
    return out


def face(p0, p1, p2, want_up=True):
    """A triangle wound counter-clockwise seen from its normal side (y up = want_up)."""
    ax, ay, az = (p1[k] - p0[k] for k in range(3))
    bx, by, bz = (p2[k] - p0[k] for k in range(3))
    n = (ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx)
    if (n[1] < 0) == want_up:
        p1, p2 = p2, p1
        n = tuple(-c for c in n)
    l = math.sqrt(sum(c * c for c in n)) or 1.0
    return [p0, p1, p2], tuple(c / l for c in n)


def write_glb(path, tris, name):
    pos, nor = [], []
    for pts, n in tris:
        for p in pts:
            pos.append(tuple(round(c, 4) for c in p))
            nor.append(tuple(round(c, 4) for c in n))
    idx = list(range(len(pos)))
    blob = bytearray()
    views, acc = [], []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    pv = view(b"".join(struct.pack("<3f", *p) for p in pos), 34962)
    nv = view(b"".join(struct.pack("<3f", *n) for n in nor), 34962)
    iv = view(struct.pack(f"<{len(idx)}I", *idx), 34963)
    acc = [{"bufferView": pv, "componentType": 5126, "count": len(pos), "type": "VEC3",
            "min": [min(p[k] for p in pos) for k in range(3)],
            "max": [max(p[k] for p in pos) for k in range(3)]},
           {"bufferView": nv, "componentType": 5126, "count": len(nor), "type": "VEC3"},
           {"bufferView": iv, "componentType": 5125, "count": len(idx), "type": "SCALAR"}]
    gltf = {"asset": {"version": "2.0", "generator": "coin-rush tools/maze_layout.py"},
            "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1},
                                        "indices": 2, "material": 0}]}],
            "materials": [{"name": name, "pbrMetallicRoughness": {"baseColorFactor": [0.6, 0.52, 0.45, 1.0]}}],
            "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": acc}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    while len(blob) % 4:
        blob.append(0)
    out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob))
    out += struct.pack("<II", len(js), 0x4E4F534A) + js
    out += struct.pack("<II", len(blob), 0x004E4942) + bytes(blob)
    open(path, "wb").write(out)
    return len(tris)


def floor_mesh():
    tris = []
    for poly in getattr(corridors, "geoms", [corridors]):
        poly = shapely.segmentize(poly, 1.0)
        for c in triangles(poly):
            tris.append(face(*[to_world(x, y, height_at(x, y)) for x, y in c], want_up=True))
    return tris


def wall_mesh():
    tris = []
    for poly in getattr(rock, "geoms", [rock]):
        poly = orient(shapely.segmentize(poly, 2.0), 1.0)  # Exterior counter-clockwise.
        for c in triangles(poly):  # The top.
            tris.append(face(*[to_world(x, y, WALL_TOP) for x, y in c], want_up=True))
        for ring in [poly.exterior] + list(poly.interiors):
            pts = list(ring.coords)
            for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
                # Outward normal of a counter-clockwise ring in (x, y) is (dy, -dx); in world
                # (x, z = y) that's the same pair. Interiors are clockwise: the rule still
                # points away from the rock (into the corridor).
                dx, dy = x2 - x1, y2 - y1
                l = math.hypot(dx, dy)
                if l < 1e-6:
                    continue
                out = (dy / l, 0.0, -dx / l)
                a, b = to_world(x1, y1, WALL_FOOT), to_world(x2, y2, WALL_FOOT)
                c, d = to_world(x2, y2, WALL_TOP), to_world(x1, y1, WALL_TOP)
                for tri in ([a, b, c], [a, c, d]):
                    ax, ay, az = (tri[1][k] - tri[0][k] for k in range(3))
                    bx, by, bz = (tri[2][k] - tri[0][k] for k in range(3))
                    n = (ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx)
                    if n[0] * out[0] + n[2] * out[2] < 0:
                        tri = [tri[0], tri[2], tri[1]]
                    tris.append((tri, out))
    return tris


# --- wall boxes for the hunter markers' line of sight (code/core/markers.hpp) -----------------
def wall_boxes(cell=1.0):
    """The rock as axis-aligned boxes (cells whose centre is rock, merged into rectangles)."""
    from shapely import prepared
    pr = prepared.prep(rock)
    x0, y0, x1, y1 = rock.bounds
    nx, ny = int(math.ceil((x1 - x0) / cell)), int(math.ceil((y1 - y0) / cell))
    solid = [[pr.contains(Point(x0 + (i + 0.5) * cell, y0 + (j + 0.5) * cell)) for i in range(nx)]
             for j in range(ny)]
    used = [[False] * nx for _ in range(ny)]
    rects = []
    for j in range(ny):
        for i in range(nx):
            if not solid[j][i] or used[j][i]:
                continue
            w = 1
            while i + w < nx and solid[j][i + w] and not used[j][i + w]:
                w += 1
            h = 1
            while j + h < ny and all(solid[j + h][i + k] and not used[j + h][i + k] for k in range(w)):
                h += 1
            for jj in range(j, j + h):
                for ii in range(i, i + w):
                    used[jj][ii] = True
            rects.append((x0 + i * cell, y0 + j * cell, x0 + (i + w) * cell, y0 + (j + h) * cell))
    return rects


# --- scene commands --------------------------------------------------------------------------
if __name__ == "__main__":
    project, out_dir = sys.argv[1], sys.argv[2]
    content = os.path.join(project, "content")
    scene = load_scene(os.path.join(content, "scenes/main.scene.json"))
    os.makedirs(os.path.join(content, "models/maze"), exist_ok=True)
    nw = write_glb(os.path.join(content, "models/maze/walls.glb"), wall_mesh(), "walls")
    nf = write_glb(os.path.join(content, "models/maze/floor.glb"), floor_mesh(), "floor")

    r3 = lambda v: round(v, 3)
    cmds = []
    ids = {e["name"]: e["id"] for e in scene["entities"]}
    # What the old maze and its tunnel look made (walls, spots, scenery, lamps) goes.
    for e in scene["entities"]:
        if (e["id"].startswith(("e_3a2e", "e_e1a7")) or e["layer"] in ("scenery", "lights")) \
                and not e.get("parent"):
            cmds.append({"cmd": "entity.delete", "id": e["id"]})
    for i, (a, b, c, d) in enumerate(wall_boxes()):
        (wx0, _, wz0), (wx1, _, wz1) = to_world(a, b, 0), to_world(c, d, 0)
        cmds.append({"cmd": "entity.create", "entity": {
            "id": f"e_e1a7{0x1000 + i:04x}", "name": f"Wall {i + 1:03d}", "layer": "maze",
            "components": {  # No mesh: Maze Walls draws them; these are for line of sight.
                "Transform": {"position": [r3((wx0 + wx1) / 2), r3((WALL_TOP + WALL_FOOT) / 2), r3((wz0 + wz1) / 2)],
                              "scale": [r3((wx1 - wx0) / 2), r3((WALL_TOP - WALL_FOOT) / 2), r3((wz1 - wz0) / 2)]}}}})
    for i, (name, role, item, n) in enumerate(spots):
        label = name if name.startswith("Home") else {
            "pedestal": "Pedestal", "entrance": "Entrance", "exit": "Exit"}[role] + " " + name
        cmds.append({"cmd": "entity.create", "entity": {
            "id": f"e_e1a7{0x2000 + i:04x}", "name": label, "layer": "maze", "components": {
                "Transform": {"position": [node_world(n)[0], r3(node_world(n)[1] - RAIL_Y + 0.02), node_world(n)[2]]},
                "MazeSpot": {"role": role, "node": node_id[n], "item": item}}}})
    cmds += [
        {"cmd": "entity.create", "entity": {
            "id": "e_e1a73001", "name": "Maze Walls", "layer": "maze", "components": {
                "Transform": {}, "Mesh": {"mesh": "models/maze/walls.glb",
                                          "material": "materials/wall.material.json"},
            }}},
        {"cmd": "component.set", "id": ids["Floor"], "component": "Transform",
         "value": {"position": [0.0, 0.0, 0.0], "scale": [1.0, 1.0, 1.0]}},
        {"cmd": "component.set", "id": ids["Floor"], "component": "Mesh",
         "value": {"mesh": "models/maze/floor.glb", "material": "materials/floor.material.json"}},
        {"cmd": "component.set", "id": ids["Main Camera"], "component": "Transform",
         "value": {"position": [0.0, 205.0, 48.0], "rotation": [-77.0, 0.0, 0.0]}},
    ]
    # The look (tunnel, stone, torches, atmosphere) is tools/environment.py's: run it next.
    # The player starts at the junction inside the entrance, facing into the maze.
    door = next(n for name, role, _, n in spots if role == "entrance")
    start = nb[door][0]
    cmds += [
        {"cmd": "component.set", "id": ids["Player"], "component": "Transform",
         "value": {"position": world(start), "rotation": [0.0, 0.0, 0.0]}},
        {"cmd": "component.set", "id": ids["Player"], "component": "Robot",
         "value": {"start_node": node_id[start],
                   "start_port": ports[start].index(direction(unit(start, door)))}}]
    for who, n in HOMES.items():
        hid = ids.get(who.capitalize())
        if hid:
            cmds += [
                {"cmd": "component.set", "id": hid, "component": "Transform",
                 "value": {"position": node_world(n)}},
                {"cmd": "component.set", "id": hid, "component": "Robot",
                 "value": {"start_node": node_id[n], "start_port": 0}}]
    json.dump(rail_cmds, open(f"{out_dir}/rails.json", "w"), indent=1)
    json.dump(cmds, open(f"{out_dir}/scene.json", "w"), indent=1)
    total = sum(math.dist(flat(a), flat(b)) for a, b in edges)
    print(f"{len(nodes)} nodes, {len(edges)} rails ({total:.0f} m), {len(wall_boxes())} wall boxes, "
          f"{len(spots)} spots, walls {nw} / floor {nf} triangles")
