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
KNOT_STEP = 6.0          # Metres between knots along a rail.
# Junctions: name -> (x, z, height of the track there). About 84 x 84 m (the old maze: 58 x 58).
NODES = {
    "A": (-32, -32, 0.0), "B": (0, -42, 4.0), "C": (34, -26, 4.0), "D": (40, 8, 0.0),
    "E": (18, 40, 0.0), "F": (-18, 38, 0.0), "G": (-42, 4, 0.0), "H": (-16, -4, 0.0),
    "I": (16, 4, 0.0),
}
# Rails: (from, to, bend, hump). bend pushes the middle sideways (m), hump lifts it (m).
RAILS = [
    ("A", "B", 5.0, 0.0), ("B", "C", 4.0, 1.0), ("C", "D", 5.0, 0.0), ("D", "E", 6.0, 1.0),
    ("E", "F", -5.0, 0.0), ("F", "G", 6.0, 0.0), ("G", "A", 5.0, 0.0),
    ("A", "H", -3.0, 0.0), ("G", "H", 3.0, 0.0), ("H", "I", -3.0, 0.0),
    ("C", "I", 3.0, 0.0), ("D", "I", -2.0, 0.0), ("E", "I", 3.0, 0.0),
    ("B", "F", 4.0, 5.0),  # The skyway: over the middle on pillars, 7 m above H-I.
]
# The run's places (MazeSpot roles; the names come from the old chase game's hunters).
HOMES = {"blinky": "C", "pinky": "A", "inky": "E", "clyde": "F"}  # The bot waits at blinky's.
SPAWNS = ["H", "I", "G", "D"]   # Player spawns (the bot starts on the one farthest from you).
START = "H"                     # The player's start in the editor.
NODE_ID = "n_8e70{:04x}"
EDGE_ID = "r_8e70{:04x}"
SPOT_ID = "e_3a2e{:04x}"


def dirv(yaw):  # Engine: yaw 0 = -Z, +90 = -X.
    t = math.radians(yaw)
    return np.array([-math.sin(t), -math.cos(t)])


def yaw_of(d):
    return math.degrees(math.atan2(-d[0], -d[1]))


def angdiff(a, b):
    return (a - b + 180) % 360 - 180


def layout():
    """Nodes (yaw, ports) and each rail's ports + a smooth 2D/height curve (200 samples)."""
    near = {n: [] for n in NODES}
    for i, (a, b, *_) in enumerate(RAILS):
        near[a].append((i, b, "from"))
        near[b].append((i, a, "to"))
    p2 = {n: np.array(v[:2], float) for n, v in NODES.items()}
    nodes, port_of = {}, {}
    for n, lst in near.items():
        dirs = [yaw_of(p2[o] - p2[n]) for _, o, _ in lst]
        if len(lst) == 4:  # X: the yaw that best fits all four ways out.
            best = min(range(0, 360, 2), key=lambda y: sum(
                min(abs(angdiff(d, y + k)) for k in (0, 90, 180, 270)) ** 2 for d in dirs))
            ports, assign, free = [0, 180, 90, 270], {}, [0, 180, 90, 270]
            for j in sorted(range(4), key=lambda j: min(abs(angdiff(dirs[j], best + k)) for k in free)):
                k = min(free, key=lambda k: abs(angdiff(dirs[j], best + k)))
                assign[j] = ports.index(k)
                free.remove(k)
            yaw = best
        else:  # T: the pair closest to opposite goes straight through, the third branches off.
            pairs = [(0, 1), (0, 2), (1, 2)]
            i, j = min(pairs, key=lambda p: abs(abs(angdiff(dirs[p[0]], dirs[p[1]])) - 180))
            k = 3 - i - j
            yaw = dirs[i] + angdiff(dirs[j] + 180, dirs[i]) / 2
            ports = [0, 180, 90 if angdiff(dirs[k], yaw) > 0 else 270]
            assign = {i: 0, j: 1, k: 2}
        nodes[n] = {"yaw": round(yaw % 360, 1), "ports": ports}
        for j, (ei, _, end) in enumerate(lst):
            port_of[(ei, end)] = assign[j]

    def port_dir(n, p):
        return dirv(nodes[n]["yaw"] + nodes[n]["ports"][p])

    rails = []
    s = np.linspace(0, 1, 200)
    for i, (a, b, bend, hump) in enumerate(RAILS):
        pa, pb = port_of[(i, "from")], port_of[(i, "to")]
        p0, p1 = p2[a], p2[b]
        length = np.linalg.norm(p1 - p0)
        t0, t1 = port_dir(a, pa) * length * 1.1, -port_dir(b, pb) * length * 1.1
        s2, s3 = s * s, s * s * s
        xy = ((2 * s3 - 3 * s2 + 1)[:, None] * p0 + (s3 - 2 * s2 + s)[:, None] * t0 +
              (-2 * s3 + 3 * s2)[:, None] * p1 + (s3 - s2)[:, None] * t1)
        chord = (p1 - p0) / length
        xy = xy + np.array([-chord[1], chord[0]])[None] * (bend * np.sin(np.pi * s) ** 2)[:, None]
        y0, y1 = NODES[a][2], NODES[b][2]
        y = y0 + (y1 - y0) * s * s * (3 - 2 * s) + hump * np.sin(np.pi * s) ** 2 + RAIL_Y
        rails.append({"from": (a, pa), "to": (b, pb), "points": np.stack([xy[:, 0], y, xy[:, 1]], 1)})
    return nodes, rails


def knots_of(points):
    """Interior points every ~KNOT_STEP m along a polyline (rounded to mm)."""
    seg = np.linalg.norm(np.diff(points, axis=0), axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg)])
    count = max(1, round(cum[-1] / KNOT_STEP))
    out = []
    for k in range(1, count):
        d = cum[-1] * k / count
        i = int(np.clip(np.searchsorted(cum, d) - 1, 0, len(seg) - 1))
        f = (d - cum[i]) / seg[i]
        out.append([round(float(v), 3) for v in points[i] + (points[i + 1] - points[i]) * f])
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
    ids = {n: NODE_ID.format(i + 1) for i, n in enumerate(NODES)}
    doc = {"type": "rails", "version": 1, "nodes": [], "edges": []}
    for n, (x, z, h) in NODES.items():
        node = {"id": ids[n], "position": [float(x), round(h + RAIL_Y, 3), float(z)]}
        if nodes[n]["yaw"]:
            node["rotation"] = [0.0, nodes[n]["yaw"], 0.0]
        node["ports"] = [float(p) for p in nodes[n]["ports"]]
        if JUNCTION_RADIUS != 4.0:
            node["junction_radius"] = JUNCTION_RADIUS
        doc["nodes"].append(node)
    for i, r in enumerate(rails):
        doc["edges"].append({"id": EDGE_ID.format(i + 1), "from": [ids[r["from"][0]], r["from"][1]],
                             "to": [ids[r["to"][0]], r["to"][1]], "knots": knots_of(r["points"])})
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
