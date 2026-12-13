#!/usr/bin/env python3
"""Coin Rush's track (Dec 8 2026, the retro arcade level): free-flowing rails between nine
junctions, some up on pillars, a skyway over the middle. Writes the railway and the places the
run needs (docs/maze.md):

  - content/scenes/main.rails.json: nodes (turned so their ports point along the rails) and
    rails with knots every ~KNOT_STEP m (the engine's auto-smooth curve runs through them);
  - layer "maze": the MazeSpots (the four homes, the player spawns), the floor size;
  - layer "robots": where the player and the bot start; the scene camera over the whole track.

Rerun it only to start the layout over (it replaces the railway; tools/coin_layout.py and
tools/environment.py then follow the new rails).

    python3 tools/track_layout.py [game folder]

Layout rules (code/core/maze.hpp check_maze): loops only (no dead ends), every rail 10 m or
longer, turns within 100 degrees of straight at junctions, rails that cross 1.5 m or more apart
in height (the engine's clearance)."""
import json, math, os, re, sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rail_curves import load_rails  # noqa: E402

RAIL_Y = 0.12            # Rail centre line (the groove floor) over the ground / deck.
JUNCTION_RADIUS = 4.0    # Engine default: smooth turns at the free-angled junctions.
KNOT_STEP = 2.0          # Metres between knots along a rail (each with its exact direction).
LEAD = 8.0               # Lead point out of every port (the rail bends from there)...
STRAIGHT = 4.0           # ...but runs straight this far first (the junction curves).
MAX_RADIUS = 16.0        # Bends: arcs of this radius where they fit...
MIN_RADIUS = 5.5         # ...and never tighter than this.
# Junctions (Vlad, Dec 13 2026: more decisions, rails not too long, not too short): ten on an
# outer ring, six round a turned inner square, three on its middle lines. name -> (x, z, height).
# The north (N2, N3) and the middle (M2, C0) are up, the south-west N8 sits on a hill.
NODES = {
    "N1": (-16.98, -36.22, 0.0), "N2": (4.13, -35.63, 3.0), "N3": (24.48, -34.17, 3.0), "N4": (39.69, -10.47, 0.0),
    "N5": (36.10, 18.31, 0.0), "N6": (17.08, 37.12, 0.0), "N7": (-3.12, 35.67, 0.0), "N8": (-24.04, 33.81, 2.5),
    "N9": (-39.58, 10.50, 0.0), "N10": (-36.42, -18.18, 0.0),
    "M1": (-18.92, -16.44, 0.0), "M2": (2.00, -14.35, 2.5), "M3": (22.21, -12.28, 1.0),
    "M4": (-21.82, 12.31, 0.0), "M5": (-0.94, 14.45, 0.0), "M6": (19.22, 16.54, 0.0),
    "W0": (-20.25, -3.07, 0.0), "C0": (0.53, 0.07, 2.0), "E0": (20.63, 3.01, 0.0),
}
# Rails: (from, to, waypoints the rail bends round (x, z), hump in metres). Straight between
# waypoints, arcs at them: a straight rail runs dead straight, a bend is one steady curve.
RAILS = [
    # The outer ring (corners swept round without a junction).
    ("N1", "N2", [], 0.0), ("N2", "N3", [], 0.0), ("N3", "N4", [], 0.0),
    ("N4", "N5", [], 0.0), ("N5", "N6", [], 0.0), ("N6", "N7", [], 0.0),
    ("N7", "N8", [], 0.0), ("N8", "N9", [], 0.0), ("N9", "N10", [], 0.0),
    ("N10", "N1", [], 0.0),
    # Spokes from the ring in.
    ("N1", "M1", [], 0.0), ("N10", "M1", [], 0.0), ("N2", "M2", [], 0.0), ("N3", "M3", [], 0.0),
    ("N4", "M3", [], 0.0), ("N5", "M6", [], 0.0), ("N6", "M6", [], 0.0), ("N7", "M5", [], 0.0),
    ("N8", "M4", [], 0.0), ("N9", "M4", [], 0.0),
    # The inner square and its middle lines.
    ("M1", "M2", [], 0.0), ("M2", "M3", [], 0.0), ("M4", "M5", [], 0.0), ("M5", "M6", [], 0.0),
    ("M1", "W0", [], 0.0), ("W0", "M4", [], 0.0), ("M3", "E0", [], 0.0), ("E0", "M6", [], 0.0),
    ("M2", "C0", [], 0.0), ("C0", "M5", [], 0.0), ("W0", "C0", [], 0.0), ("C0", "E0", [], 0.0),
]
# Rails that run dead straight (Vlad, Dec 13 2026: no slight turning on a straight): their
# junctions are lined up and turned to them exactly; every other rail is a clear bend.
STRAIGHT_RAILS = {("N10", "M1"), ("N4", "M3"), ("N9", "M4"), ("M4", "M5"), ("M5", "M6"), ("N7", "M5"),
            ("N2", "M2"), ("M2", "C0"), ("N5", "M6"), ("N6", "M6"), ("N8", "M4"), ("M1", "W0"),
            ("W0", "M4"), ("M1", "M2"), ("M2", "M3"), ("N1", "M1"), ("N3", "M3"), ("M3", "E0"),
            ("E0", "M6"), ("C0", "M5")}
# The run's places (MazeSpot roles; the names come from the old chase game's hunters).
HOMES = {"blinky": "N3", "pinky": "N10", "inky": "N6", "clyde": "N8"}  # The bot waits at blinky's.
SPAWNS = ["C0", "W0", "E0", "M1", "M6"]  # Player spawns (the bot starts on the one farthest from you).
START = "C0"                    # The player's start in the editor.
NODE_ID = "n_8e71{:04x}"
EDGE_ID = "r_8e71{:04x}"
SPOT_ID = "e_3a2e{:04x}"


def dirv(yaw):  # Engine: yaw 0 = -Z, +90 = -X.
    t = math.radians(yaw)
    return np.array([-math.sin(t), -math.cos(t)])


def yaw_of(d):
    return math.degrees(math.atan2(-d[0], -d[1]))


def angdiff(a, b):
    return (a - b + 180) % 360 - 180


PROBLEMS = []


def fillet_path(pts, keep_first, keep_last):
    """A polyline turned into straights and arcs: (kind, data) pieces and the 2D samples every
    0.05 m (position, unit direction). The first / last `keep` metres stay straight."""
    pts = [np.array(p, float) for p in pts]
    n = len(pts)
    seg = [np.linalg.norm(pts[i + 1] - pts[i]) for i in range(n - 1)]
    avail = []  # Metres each corner may cut from each side.
    corners = []
    for i in range(1, n - 1):
        a, b = pts[i] - pts[i - 1], pts[i + 1] - pts[i]
        a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
        turn = math.atan2(a[0] * b[1] - a[1] * b[0], float(np.dot(a, b)))
        before = seg[i - 1] - (keep_first if i == 1 else seg[i - 1] / 2)
        after = seg[i] - (keep_last if i == n - 2 else seg[i] / 2)
        if abs(turn) < 1e-4:
            corners.append(None)
            continue
        cut = min(before, after if i == n - 2 else seg[i] / 2)
        cut = min(before, after)
        r = min(MAX_RADIUS, cut / math.tan(abs(turn) / 2))
        if r < MIN_RADIUS - 1e-6:
            PROBLEMS.append(f"bend at ({pts[i][0]:.0f}, {pts[i][1]:.0f}): only room for radius {r:.1f} m")
            r = max(r, 0.5)
        d = r * math.tan(abs(turn) / 2)
        corners.append((pts[i] - a * d, pts[i] + b * d, a, b, r, turn))
    out = []
    pos = pts[0]
    for i in range(1, n):
        c = corners[i - 1] if i < n - 1 else None
        end = c[0] if c else pts[i]
        L = np.linalg.norm(end - pos)
        if L > 1e-6:
            d = (end - pos) / L
            for t in np.arange(0, L, 0.05):
                out.append((pos + d * t, d))
        if c:
            p0, p1, a, b, r, turn = c
            left = np.array([-a[1], a[0]])  # 90 degrees from a toward the turn's sign.
            centre = p0 + left * r * math.copysign(1, turn)
            arc = r * abs(turn)
            for t in np.arange(0, arc, 0.05):
                ang = turn * t / arc
                ca, sa = math.cos(ang), math.sin(ang)
                dirn = np.array([a[0] * ca - a[1] * sa, a[0] * sa + a[1] * ca])
                rel = p0 - centre
                q = centre + np.array([rel[0] * ca - rel[1] * sa, rel[0] * sa + rel[1] * ca])
                out.append((q, dirn))
            pos = p1
        else:
            pos = end
    out.append((pts[-1], (pts[-1] - pts[-2]) / np.linalg.norm(pts[-1] - pts[-2])))
    return out


def arc_samples(p0, t0, p1):
    """Samples (point, direction) every 0.05 m of the circle arc leaving p0 along t0 that ends
    at p1 (a straight line when p1 is dead ahead); and its radius (inf = straight)."""
    c = p1 - p0
    cross = t0[0] * c[1] - t0[1] * c[0]
    L = float(np.linalg.norm(c))
    if abs(cross) < 1e-6 * L:
        d = c / L
        return [(p0 + d * t, d) for t in np.arange(0, L, 0.05)], math.inf
    r = L * L / (2 * cross)                       # Signed: > 0 turns toward +90 degrees.
    centre = p0 + np.array([-t0[1], t0[0]]) * r
    a0 = p0 - centre
    a1 = p1 - centre
    ang = math.atan2(a0[0] * a1[1] - a0[1] * a1[0], float(np.dot(a0, a1)))
    if ang * r < 0:  # The long way round.
        ang += math.copysign(2 * math.pi, r)
    out, arc = [], abs(ang * r)
    for t in np.arange(0, arc, 0.05):
        a = ang * t / arc
        ca, sa = math.cos(a), math.sin(a)
        q = centre + np.array([a0[0] * ca - a0[1] * sa, a0[0] * sa + a0[1] * ca])
        d = np.array([t0[0] * ca - t0[1] * sa, t0[0] * sa + t0[1] * ca])
        out.append((q, d))
    return out, abs(r)


def port_path(pa, ta, pb, tb):
    """From node a leaving along ta to node b arriving along tb: STRAIGHT metres straight out
    of each port, a biarc between (two steady bends, or one, or a straight)."""
    p0, p1 = pa + ta * STRAIGHT, pb - tb * STRAIGHT
    v = p1 - p0
    t = ta + tb
    a = 2 * (1 - float(np.dot(ta, tb)))
    if a < 1e-9:
        d = float(np.dot(v, v)) / (4 * float(np.dot(v, tb)))
    else:
        bq = float(np.dot(v, t))
        d = (-bq + math.sqrt(bq * bq + a * float(np.dot(v, v)))) / a
    joint = (p0 + ta * d + p1 - tb * d) / 2
    first, r0 = arc_samples(p0, ta, joint)
    tj = first[-1][1] if first else ta
    back, r1 = arc_samples(p1, -tb, joint)  # The second arc, walked backwards from b.
    second = [(q, -dd) for q, dd in reversed(back)]
    for r in (r0, r1):
        if r < MIN_RADIUS:
            PROBLEMS.append(f"bend near ({joint[0]:.0f}, {joint[1]:.0f}): radius {r:.1f} m")
    del tj
    out = [(pa + ta * s, ta) for s in np.arange(0, STRAIGHT, 0.05)] + first + second
    out += [(p1 + tb * s, tb) for s in np.arange(0, STRAIGHT, 0.05)] + [(pb, tb)]
    return out


def layout():
    """Nodes (yaw, ports) and each rail's ports + its path (3D samples with directions)."""
    p2 = {n: np.array(v[:2], float) for n, v in NODES.items()}
    near = {n: [] for n in NODES}
    for i, (a, b, way, _) in enumerate(RAILS):
        near[a].append((i, p2[b] if not way else np.array(way[0], float), "from"))
        near[b].append((i, p2[a] if not way else np.array(way[-1], float), "to"))
    nodes, port_of = {}, {}
    for n, lst in near.items():
        dirs = [yaw_of(o - p2[n]) for _, o, _ in lst]
        if len(lst) == 4:  # X: the yaw that best fits all four ways out.
            best = min(range(0, 360, 1), key=lambda y: sum(
                min(abs(angdiff(d, y + k)) for k in (0, 90, 180, 270)) ** 2 for d in dirs))
            ports, assign, free = [0, 180, 90, 270], {}, [0, 180, 90, 270]
            for j in sorted(range(4), key=lambda j: min(abs(angdiff(dirs[j], best + k)) for k in free)):
                k = min(free, key=lambda k: abs(angdiff(dirs[j], best + k)))
                assign[j] = ports.index(k)
                free.remove(k)
            yaw = float(best)
            fixed = [angdiff(dirs[j] - ports[assign[j]], 0) for j, (ei, _, _) in enumerate(lst)
                     if RAILS[ei][:2] in STRAIGHT_RAILS]
            if fixed:  # Turned exactly to its straight rails.
                yaw = fixed[0] + sum(angdiff(f, fixed[0]) for f in fixed) / len(fixed)
            else:
                yaw = min(np.arange(best - 1, best + 1, 0.02), key=lambda y: sum(
                    min(abs(angdiff(d, y + k)) for k in (0, 90, 180, 270)) ** 2 for d in dirs))
        else:  # T: the pair closest to opposite goes straight through, the third branches off.
            pairs = [(0, 1), (0, 2), (1, 2)]
            i, j = min(pairs, key=lambda p: abs(abs(angdiff(dirs[p[0]], dirs[p[1]])) - 180))
            k = 3 - i - j
            # The branch leaves at a right angle: the engine joins it to both sides only when
            # each turn is within 100 degrees (rails::kMaxTurnDegrees); a slanted branch loses
            # one turn and its other turn curve runs along the branch (Vlad, Dec 13 2026).
            yaw = dirs[i] + angdiff(dirs[j] + 180, dirs[i]) / 2
            side = 90.0 if angdiff(dirs[k], yaw) > 0 else -90.0
            if RAILS[lst[k][0]][:2] in STRAIGHT_RAILS:  # Turned so the branch is exact.
                yaw = dirs[k] - side
            elif RAILS[lst[i][0]][:2] in STRAIGHT_RAILS:
                yaw = dirs[i]
            elif RAILS[lst[j][0]][:2] in STRAIGHT_RAILS:
                yaw = dirs[j] + 180
            ports = [0, 180, 90 if side > 0 else 270]
            assign = {i: 0, j: 1, k: 2}
        nodes[n] = {"yaw": round(yaw % 360, 2), "ports": ports}
        for j, (ei, _, end) in enumerate(lst):
            port_of[(ei, end)] = assign[j]

    def port_dir(n, p):
        return dirv(nodes[n]["yaw"] + nodes[n]["ports"][p])

    rails = []
    for i, (a, b, way, hump) in enumerate(RAILS):
        pa, pb = port_of[(i, "from")], port_of[(i, "to")]
        da, db = port_dir(a, pa), port_dir(b, pb)
        chord = (p2[b] - p2[a]) / np.linalg.norm(p2[b] - p2[a])
        if (a, b) in STRAIGHT_RAILS:
            off = max(math.degrees(math.acos(min(1.0, float(np.dot(da, chord))))),
                      math.degrees(math.acos(min(1.0, float(np.dot(-db, chord))))))
            if off > 0.3:
                PROBLEMS.append(f"{a}-{b} should be straight but its ports are {off:.2f} degrees off")
            L = float(np.linalg.norm(p2[b] - p2[a]))
            flat = [(p2[a] + chord * t, chord) for t in np.arange(0, L, 0.05)] + [(p2[b], chord)]
        else:
            flat = port_path(p2[a], da, p2[b], -db)
        keep = [0] + [k for k in range(1, len(flat)) if np.linalg.norm(flat[k][0] - flat[k - 1][0]) > 1e-4]
        xz = np.array([flat[k][0] for k in keep])
        d2 = np.array([flat[k][1] for k in keep])
        seg = np.linalg.norm(np.diff(xz, axis=0), axis=1)
        cum = np.concatenate([[0.0], np.cumsum(seg)])
        f = cum / cum[-1]
        y0, y1 = NODES[a][2], NODES[b][2]
        y = y0 + (y1 - y0) * f * f * (3 - 2 * f) + hump * np.sin(np.pi * f) ** 2 + RAIL_Y
        dy = np.gradient(y, cum)
        rails.append({"from": (a, pa), "to": (b, pb), "s": cum, "xz": xz, "dir": d2, "y": y, "dy": dy})
    return nodes, rails


def plan(nodes, rails, path):
    """A top view of the layout (only with PLAN=out.png; needs matplotlib)."""
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    fig, ax = plt.subplots(figsize=(10, 10))
    for (a, b, *_), r in zip(RAILS, rails):
        sc = ax.scatter(r["xz"][:, 0], r["xz"][:, 1], c=r["y"], s=3, cmap="plasma", vmin=0, vmax=5)
        mid = r["xz"][len(r["xz"]) // 2]
        ax.text(mid[0], mid[1], f"{r['s'][-1]:.0f}", fontsize=8, color="blue")
    for n, (x, z, h) in NODES.items():
        ax.text(x + 1, z - 1, f"{n} {h:g}", fontsize=9)
        ax.plot([x], [z], "ko")
    for p in PROBLEMS:
        print("PROBLEM", p)
    ax.set_aspect("equal")
    ax.invert_yaxis()
    ax.grid(alpha=0.3)
    fig.colorbar(sc, ax=ax, shrink=0.6, label="height (m)")
    fig.savefig(path, dpi=80)


def knots_of(r):
    """Knots every ~KNOT_STEP m with their exact direction (pitch, yaw), rounded."""
    cum = r["s"]
    count = max(1, round(cum[-1] / KNOT_STEP))
    out = []
    for k in range(1, count):
        i = int(np.searchsorted(cum, cum[-1] * k / count))
        d = r["dir"][i]
        yaw = yaw_of(d)
        pitch = math.degrees(math.atan(r["dy"][i]))
        out.append({"position": [round(float(r["xz"][i][0]), 3), round(float(r["y"][i]), 3),
                                 round(float(r["xz"][i][1]), 3)],
                    "rotation": [round(pitch, 2), round(yaw % 360, 2), 0.0]})
    return out


def dump(obj, path):
    """JSON like the engine writes it: 2 spaces, number lists on one line."""
    text = json.dumps(obj, indent=2)
    text = re.sub(r"\[\s+([-0-9.e,\s]+?)\s+\]",
                  lambda m: "[" + ", ".join(v.strip() for v in m.group(1).split(",")) + "]", text)
    text = re.sub(r"\[\s+(\"[^\"]*\"),\s+(-?\d+)\s+\]", r"[\1, \2]", text)  # ["node", port]
    with open(path, "w") as f:
        f.write(text + "\n")


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    scenes = os.path.join(root, "content", "scenes")
    nodes, rails = layout()
    if os.environ.get("PLAN"):
        plan(nodes, rails, os.environ["PLAN"])
    assert not PROBLEMS, "\n".join(PROBLEMS)
    ids = {n: NODE_ID.format(i + 1) for i, n in enumerate(NODES)}
    doc = {"type": "rails", "version": 1, "nodes": [], "edges": []}
    for n, (x, z, h) in NODES.items():
        node = {"id": ids[n], "position": [round(float(x), 3), round(h + RAIL_Y, 3), round(float(z), 3)]}
        if nodes[n]["yaw"]:
            node["rotation"] = [0.0, nodes[n]["yaw"], 0.0]
        node["ports"] = [float(p) for p in nodes[n]["ports"]]
        if JUNCTION_RADIUS != 4.0:
            node["junction_radius"] = JUNCTION_RADIUS
        doc["nodes"].append(node)
    for i, r in enumerate(rails):
        doc["edges"].append({"id": EDGE_ID.format(i + 1), "from": [ids[r["from"][0]], r["from"][1]],
                             "to": [ids[r["to"][0]], r["to"][1]], "knots": knots_of(r)})
    rails_path = os.path.join(scenes, "main.rails.json")
    dump(doc, rails_path)

    # Check the curves as the engine bakes them: tightest turn, steepest slope, length.
    total, report = 0.0, []
    for (a, b, *_), c in zip(RAILS, load_rails(rails_path).values()):
        d = np.diff(c.pos, axis=0)
        seg = np.linalg.norm(d, axis=1)
        ang = np.arccos(np.clip((c.tan[1:] * c.tan[:-1]).sum(1), -1, 1))
        radius = float((seg / np.maximum(ang, 1e-9)).min())
        slope = float(np.max(np.abs(d[:, 1]) / np.maximum(np.linalg.norm(d[:, [0, 2]], axis=1), 1e-9)))
        total += c.length
        report.append(f"  {a}{b} {c.id}: {c.length:5.1f} m, tightest {radius:5.1f} m, slope {slope * 100:3.0f}%")
        assert c.length >= 10.0 and radius >= 2.0, report[-1]
    print("\n".join(report))
    print(f"{len(NODES)} junctions, {len(RAILS)} rails, {total:.0f} m of rail")

    # Maze layer: homes and spawns (data only), the floor; no lawn boxes any more.
    maze_path = os.path.join(scenes, "main.maze.layer.json")
    maze = json.load(open(maze_path))
    keep = [e for e in maze["entities"] if not e["id"].startswith("e_3a2e")]
    spots = [(f"Home {h.capitalize()}", h, n) for h, n in HOMES.items()]
    spots += [(f"Spawn {i + 1}", "spawn", n) for i, n in enumerate(SPAWNS)]
    for i, (name, role, n) in enumerate(spots):
        x, z, h = NODES[n]
        spot = {"node": ids[n]} if role == "spawn" else {"role": role, "node": ids[n]}
        keep.append({"id": SPOT_ID.format(0x2000 + i), "name": name, "components": {
            "Transform": {"position": [float(x), round(h + 0.02, 3), float(z)]}, "MazeSpot": spot}})
    for e in keep:
        if e["name"] == "Floor":
            e["components"]["Transform"]["scale"] = [70.0, 1.0, 70.0]
    maze["entities"] = keep
    dump(maze, maze_path)

    # Robots: the player on START (facing its first port), the bot at blinky's home.
    robots_path = os.path.join(scenes, "main.robots.layer.json")
    robots = json.load(open(robots_path))
    for e in robots["entities"]:
        n = START if e["name"] == "Player" else HOMES["blinky"] if e["name"] == "Bot" else None
        if not n:
            continue
        x, z, h = NODES[n]
        e["components"]["Transform"] = {"position": [float(x), round(h + RAIL_Y, 3), float(z)]}
        if nodes[n]["yaw"]:
            e["components"]["Transform"]["rotation"] = [0.0, nodes[n]["yaw"], 0.0]
        e["components"]["Robot"]["start_node"] = ids[n]
        e["components"]["Robot"]["start_port"] = 0
    dump(robots, robots_path)

    # The scene camera: the whole track from above, a little from the south.
    scene_path = os.path.join(scenes, "main.scene.json")
    scene = json.load(open(scene_path))
    for e in scene["entities"]:
        if e["name"] == "Main Camera":
            e["components"]["Transform"] = {"position": [0.0, 120.0, 40.0], "rotation": [-72.0, 0.0, 0.0]}
    dump(scene, scene_path)


if __name__ == "__main__":
    main()
