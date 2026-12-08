#!/usr/bin/env python3
"""Coin Rush's level look: the "Park circuit" (Vlad chose concept A, Dec 8 2026) dressed with
the engine's Robotag house style (engine style/: daylight, toon props, grass / asphalt).
docs/environment.md.

Reads the maze (main.rails.json + the "Wall NN" boxes of main.maze.layer.json) and writes:
  - content/models/park/track_bed.glb: asphalt under every rail with red / white curbs (the
    style's make_track_bed.py on our rails);
  - content/models/park/<chunk>.glb: many small props merged into one model per area (one draw
    call each on phones): red / white barriers round every block and the outside, tyre stacks,
    trees and rocks in the blocks, the tree belt, hills, canyon mesas, clouds;
  - the scene: main.scenery.layer.json is replaced (the chunks, the big props as style prefab
    instances: grandstands, shops, towers, billboards, the start gate, balloons; ponds); in
    main.maze.layer.json the Floor turns to grass and the Wall boxes into 0.1 m lawns (the
    blocks between the rails); main.scene.json gets the style's daylight prefab (sun, sky, look,
    bake settings) instead of the spaceship's Atmosphere, Ambient Light and lamps layer.
Rails, coins, robots and UI are never touched. Python only (no rt): the files are written as
the engine saves them. Needs numpy + shapely (pip install numpy shapely) and the engine's style/
next to the game (games/coin-rush in the engine checkout).

Usage (from the engine root):
  python3 games/coin-rush/tools/environment.py games/coin-rush
Then bake in the editor (Window > Lighting) and re-bake for Android.

Nothing taller than the barriers (0.7 m) stands within 3 m of a rail, so the follow camera
(about 3 m behind, 1.2 m up) never looks through a prop; the blocks hold the tall things."""
import hashlib, json, math, os, random, re, subprocess, sys

# tools/platform.py would shadow Python's own platform module (shapely imports it).
sys.path = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]

from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

GAME = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), ".."))
ENGINE = os.path.abspath(os.path.join(GAME, "..", ".."))
if not os.path.isdir(os.path.join(ENGINE, "style", "tools")):
    ENGINE = os.environ.get("ROBOTAG_ENGINE", ENGINE)
sys.path.insert(0, os.path.join(ENGINE, "style", "tools"))
import make_props as mp  # noqa: E402
from meshkit import Mesh, rot_y  # noqa: E402

P = mp.P
CONTENT = os.path.join(GAME, "content")
SCENES = os.path.join(CONTENT, "scenes")
MODELS = os.path.join(CONTENT, "models", "park")
SEED = 2026
HALF = 2.0           # Rail centre line to the edge of a block (tools/maze_layout.py WALL_GAP).
EXTENT = 27.0        # The outer rails run at +-27 m.
LAWN = 0.1           # The blocks are lawns this high (the "Wall NN" boxes).
BARRIER_IN = 0.3     # Barriers stand this far inside a block's edge (2.3 m from the rail).
BARRIER_PIECE = 2.0  # Red / white pieces this long.
OUTER = EXTENT + HALF + BARRIER_IN  # The barrier round the outside of the outer rails.
# Trees in the belt round the town (each ~330 triangles; Low's budget is 140k on screen).
TREES = 50
TEXELS = 4.0         # Lightmap detail (the level is about 120 x 120 m with its town).

rnd = random.Random(SEED)


def eid(name):
    return "e_" + hashlib.sha1(("coin-rush-park/" + name).encode()).hexdigest()[:8]


def dump(obj, path):
    """JSON as the engine writes it: 2-space indent, number lists on one line."""
    text = json.dumps(obj, indent=2)
    text = re.sub(r"\[\s+([-0-9.e,\s]+?)\s+\]",
                  lambda m: "[" + ", ".join(v.strip() for v in m.group(1).split(",")) + "]", text)
    with open(path, "w") as fh:
        fh.write(text + "\n")


def r3(v):
    return round(float(v), 3)


# --- the maze ---------------------------------------------------------------------------------
rails = json.load(open(os.path.join(SCENES, "main.rails.json")))
nodes = {n["id"]: n["position"] for n in rails["nodes"]}
lines = [LineString([(nodes[e["from"][0]][0], nodes[e["from"][0]][2]),
                     (nodes[e["to"][0]][0], nodes[e["to"][0]][2])]) for e in rails["edges"]]
corridors = unary_union([ln.buffer(HALF, cap_style=3, join_style=2) for ln in lines])
square = Polygon([(-EXTENT - HALF, -EXTENT - HALF), (EXTENT + HALF, -EXTENT - HALF),
                  (EXTENT + HALF, EXTENT + HALF), (-EXTENT - HALF, EXTENT + HALF)])
rest = square.difference(corridors)
blocks = sorted([g for g in (rest.geoms if hasattr(rest, "geoms") else [rest]) if g.area > 4],
                key=lambda g: (round(g.centroid.y), round(g.centroid.x)))


def near_rail(x, z, clear):
    return min(ln.distance(Point(x, z)) for ln in lines) < clear


# --- merged props -----------------------------------------------------------------------------
BUILDERS = {
    "tree_round": lambda: mp.tree_round(11), "tree_round_tall": lambda: mp.tree_round(23, 1.3),
    "tree_pine": lambda: mp.tree_pine(31), "bush": lambda: mp.bush(41),
    "rock_small": lambda: mp.rock(51, (1.0, 0.7, 0.8)), "rock_large": lambda: mp.rock(52, (2.4, 1.6, 2.0)),
    "hill": lambda: mp.hill(101), "mesa_a": lambda: mp.mesa(61, 14.0, 9.0),
    "mesa_b": lambda: mp.mesa(62, 18.0, 10.0), "cloud": lambda: mp.cloud(91),
    "tyre_stack": mp.tyre_stack, "chevron_sign": mp.chevron_sign,
    "flag_red": lambda: mp.flag_pole(P["red"], 1), "flag_teal": lambda: mp.flag_pole(P["teal"], 2),
}
_built = {}
chunks = {}  # name -> Mesh


def quadrant(x, z):
    return ("n" if z < 0 else "s") + ("e" if x > 0 else "w")


def sector(x, z, n=8):
    """Which of n slices round the centre (1..n): keeps each background model under the
    engine's 5000-triangle LOD hint and its bounds small."""
    return int((math.atan2(z, x) + math.pi) / (2 * math.pi) * n) % n + 1


def merge(chunk, prefab, x, z, rot=0.0, scale=1.0, y=0.0):
    if prefab not in _built:
        _built[prefab] = BUILDERS[prefab]()
    chunks.setdefault(chunk, Mesh()).add(_built[prefab], offset=(x, y, z), rot=rot_y(rot),
                                         scale=(scale, scale, scale))


def barrier_line(line, y):
    """Red / white crash barrier pieces along a line (low enough to see the track over)."""
    length = line.length
    n = max(1, int(round(length / BARRIER_PIECE)))
    for i in range(n):
        p0, p1 = line.interpolate(i * length / n), line.interpolate((i + 1) * length / n)
        dx, dz = p1.x - p0.x, p1.y - p0.y
        ln = math.hypot(dx, dz)
        if ln < 1e-6:
            continue
        cx, cz = (p0.x + p1.x) / 2, (p0.y + p1.y) / 2
        m = Mesh()
        col = P["red"] if i % 2 == 0 else P["white"]
        m.box((0, 0.32, 0), (ln, 0.5, 0.4), col)
        m.box((0, 0.6, 0), (ln, 0.08, 0.28), col)
        m.box((0, 0.035, 0), (ln, 0.07, 0.5), P["dark"])
        chunks.setdefault("barriers_" + quadrant(cx, cz), Mesh()).add(
            m, offset=(cx, y, cz), rot=rot_y(-math.degrees(math.atan2(dz, dx))))


def ring_lines(poly):
    return [LineString(poly.exterior.coords)] + [LineString(r.coords) for r in poly.interiors]


def scatter(poly, n, kinds, chunk_prefix="nature", scale=(0.8, 1.1), margin=1.8, keep_out=()):
    inner = poly.buffer(-margin)
    if inner.is_empty:
        return
    x0, z0, x1, z1 = inner.bounds
    placed, tries, spots = 0, 0, []
    while placed < n and tries < n * 60:
        tries += 1
        x, z = rnd.uniform(x0, x1), rnd.uniform(z0, z1)
        if not inner.contains(Point(x, z)) or any(k.contains(Point(x, z)) for k in keep_out):
            continue
        if any(math.hypot(x - a, z - b) < 2.2 for a, b in spots):
            continue
        spots.append((x, z))
        merge(chunk_prefix + "_" + quadrant(x, z), rnd.choice(kinds), x, z, rnd.uniform(0, 360),
              rnd.uniform(*scale), y=LAWN)
        placed += 1


# --- scene entities ---------------------------------------------------------------------------
entities = []
groups = {}


def group(name):
    groups[name] = eid("group/" + name)
    entities.append({"id": groups[name], "name": name, "components": {}})


def transform(pos, rot=0.0, scale=1.0):
    tr = {"position": [r3(v) for v in pos]}
    if rot:
        tr["rotation"] = [0.0, r3(rot), 0.0]
    if scale != 1.0:
        tr["scale"] = [r3(v) for v in (scale if isinstance(scale, (list, tuple)) else [scale] * 3)]
    return tr


counts = {}


def place(prefab, x, z, rot=0.0, scale=1.0, y=0.0, grp="Buildings"):
    counts[prefab] = counts.get(prefab, 0) + 1
    name = f"{prefab.replace('_', ' ').capitalize()} {counts[prefab]}"
    entities.append({"id": eid(name), "name": name, "parent": groups[grp],
                     "prefab": f"style/prefabs/{prefab}.prefab.json",
                     "components": {"Transform": transform((x, y, z), rot, scale)}})


def plain(name, grp, comps):
    entities.append({"id": eid(name), "name": name, "parent": groups[grp], "components": comps})


def pond(name, x, z, rx, rz, y=LAWN):
    """Water on a sand rim (the style's simple water on the built-in grid)."""
    plain(name + " Sand", "Nature",
          {"Transform": transform((x, y + 0.02, z), 0.0, [rx + 0.9, 0.02, rz + 0.9]),
           "Mesh": {"mesh": "cylinder", "material": "style/materials/sand.material.json"},
           "Static": {}})
    plain(name, "Nature",
          {"Transform": transform((x, y + 0.05, z), 0.0, [rx, 1.0, rz]),
           "Mesh": {"mesh": "grid", "material": "style/materials/water_simple.material.json"}})


for g in ("Track", "Buildings", "Nature", "Background", "Sky"):
    group(g)

# Ground far out (the maze's Floor is the near grass) and the track bed.
plain("Ground Far", "Background",
      {"Transform": {"position": [0.0, -0.03, 0.0], "scale": [160.0, 1.0, 160.0]},
       "Mesh": {"mesh": "plane", "material": "style/materials/grass.material.json"},
       "Static": {"lightmap_scale": 0.05}})
os.makedirs(MODELS, exist_ok=True)
for f in os.listdir(MODELS):
    os.remove(os.path.join(MODELS, f))
bed = os.path.join(MODELS, "track_bed.glb")
subprocess.check_call([sys.executable, os.path.join(ENGINE, "style/tools/make_track_bed.py"),
                       os.path.join(SCENES, "main.rails.json"), bed])
plain("Track Bed", "Track", {"Mesh": {"mesh": "models/park/track_bed.glb"}, "Static": {}})

# --- barriers: round every block and round the outside ----------------------------------------
for b in blocks:
    for ln in ring_lines(b.buffer(-BARRIER_IN, join_style=2)):
        barrier_line(ln, LAWN)
outer = Polygon([(-OUTER, -OUTER), (OUTER, -OUTER), (OUTER, OUTER), (-OUTER, OUTER)])
barrier_line(LineString(outer.exterior.coords), LAWN)  # On the outer verge (Wall 09-12).
# Chevrons outside the four outer corners (facing the corner), tyre stacks inside every block's
# corners (some).
for sx in (-1, 1):
    for sz in (-1, 1):
        x, z = sx * (OUTER + 1.2), sz * (OUTER + 1.2)
        for k in (-1, 1):
            # Two signs per corner, one facing each straight that meets there.
            if k < 0:
                merge("barriers_" + quadrant(x, z), "chevron_sign", x - sx * 5.0, z, 0 if sz < 0 else 180)
            else:
                merge("barriers_" + quadrant(x, z), "chevron_sign", x, z - sz * 5.0, 90 if sx > 0 else -90)
for b in blocks:
    for (x, z) in list(b.buffer(-1.2, join_style=2).exterior.coords)[:-1]:
        if rnd.random() < 0.5:
            merge("barriers_" + quadrant(x, z), "tyre_stack", x, z, rnd.uniform(0, 360), 0.8, y=LAWN)

# --- the blocks: a park and a little town -----------------------------------------------------
# Style props face -Z at rotation 0; rot_y(a) turns -Z to (-sin a, -cos a): 90 faces -X.
# Blocks from north (-z) to south, west to east. What each holds (concept A: ponds, shops, orange
# rocks, trees, flags).


def block_at(x, z):
    return next(b for b in blocks if b.contains(Point(x, z)))


def features():
    # North row: z -25..-5.
    b = block_at(-18, -15)   # NW: orange rocks and pines.
    place("rock_large", -20.0, -18.5, 30, 1.1, LAWN, "Nature")
    place("rock_large", -15.5, -11.0, 200, 0.9, LAWN, "Nature")
    place("rock_small", -14.5, -19.5, 80, 1.0, LAWN, "Nature")
    scatter(b, 7, ["tree_pine", "tree_pine", "bush", "rock_small"],
            keep_out=[Point(-20, -18.5).buffer(3.2), Point(-15.5, -11).buffer(3), Point(-14.5, -19.5).buffer(1.6)])
    b = block_at(0, -15)     # North middle: two shops back to back.
    place("shop_yellow", 0.0, -19.0, 0, 1.0, LAWN)
    place("shop_blue", 0.0, -11.0, 180, 1.0, LAWN)
    scatter(b, 4, ["bush", "tree_round"], keep_out=[Polygon([(-4.5, -23.5), (4.5, -23.5), (4.5, -6.5), (-4.5, -6.5)])])
    b = block_at(18, -15)    # NE: a pond.
    pond("Pond North", 18.0, -15.0, 3.2, 5.0)
    scatter(b, 6, ["tree_round", "tree_round_tall", "bush"], keep_out=[Point(18, -15).buffer(1).buffer(5.5)])
    # Middle row: z -1..7 at the sides (small).
    b = block_at(-18, 3)     # West: flags and bushes.
    merge("nature_sw", "flag_red", -22.0, 3.0, 90, 1.0, LAWN)
    merge("nature_sw", "flag_teal", -14.0, 3.0, 90, 1.0, LAWN)
    scatter(b, 3, ["bush", "rock_small"], keep_out=[Point(-22, 3).buffer(1.5), Point(-14, 3).buffer(1.5)], margin=1.6)
    b = block_at(18, 3)      # East: the same, mirrored.
    merge("nature_se", "flag_teal", 22.0, 3.0, -90, 1.0, LAWN)
    merge("nature_se", "flag_red", 14.0, 3.0, -90, 1.0, LAWN)
    scatter(b, 3, ["bush", "rock_small"], keep_out=[Point(22, 3).buffer(1.5), Point(14, 3).buffer(1.5)], margin=1.6)
    # The big middle block (z -1..25): a pond with trees round it.
    b = block_at(0, 12)
    pond("Pond Park", 0.0, 13.0, 3.6, 6.0)
    scatter(b, 10, ["tree_round", "tree_round_tall", "tree_pine", "bush", "bush"],
            keep_out=[Point(0, 13).buffer(1).buffer(5.8), Point(0, 23.4).buffer(1.5)])
    # South row: z 11..25.
    b = block_at(-18, 18)    # SW: the tall teal tower, a landmark to steer by.
    place("tower_teal", -18.0, 18.0, 20, 1.0, LAWN)
    scatter(b, 5, ["tree_round", "bush"], keep_out=[Point(-18, 18).buffer(4.2)])
    b = block_at(18, 18)     # SE: the pink tower and a rock.
    place("tower_pink", 18.5, 18.5, -15, 1.0, LAWN)
    place("rock_large", 15.0, 14.0, 120, 0.8, LAWN, "Nature")
    scatter(b, 4, ["tree_pine", "bush"], keep_out=[Point(18.5, 18.5).buffer(4.2), Point(15, 14).buffer(2.6)])


features()
# The start gate over the south straight, between the two middle junctions (cosmetic: the race
# starts wherever the spawns are).
place("start_gate", 0.0, EXTENT, 90, 1.0, 0.0, "Track")

# --- the trackside town round the maze --------------------------------------------------------
E = OUTER
stands = [(-15, -E - 8.5, 180), (0, -E - 8.5, 180), (15, -E - 8.5, 180),   # North, facing the track.
          (E + 8.5, -12, 90), (E + 8.5, 10, 90)]                          # East.
for x, z, r in stands:
    place("grandstand", x, z, r, grp="Buildings")
town = [("pit_garages", -E - 6.5, -14, -90), ("pit_garages", -E - 6.5, -6, -90),
        ("shop_yellow", -E - 7.0, 6, -90), ("shop_blue", -E - 7.0, 16, -90),
        ("tower_purple", -E - 11, 28, 0), ("tower_teal", E + 12, 28, 0),
        ("tower_purple", E + 11, -30, 30), ("tower_pink", -E - 12, -30, 10),
        ("billboard_orange", -10, E + 6, 0), ("billboard_blue", 10, E + 6, 0),
        ("billboard_blue", -E - 6, -24, -90), ("billboard_orange", E + 6, 24, 90)]
for prefab, x, z, r in town:
    place(prefab, x, z, r)
for i, x in enumerate((-22, -7.5, 7.5, 22)):
    merge("flags", "flag_red" if i % 2 else "flag_teal", x, -E - 3.0, 0)
for i, z in enumerate((-22, -1, 21)):
    merge("flags", "flag_teal" if i % 2 else "flag_red", E + 3.0, z, 90)
taken = [(x, z, 8.0) for x, z, _ in stands] + [(x, z, 5.5) for _, x, z, _ in town]

# Tree belt round the town, hills and canyon mesas behind it.
n, tries = 0, 0
while n < TREES and tries < 6000:
    tries += 1
    a, r = rnd.uniform(0, 2 * math.pi), rnd.uniform(36, 60)
    x, z = r * math.cos(a), r * math.sin(a)
    if max(abs(x), abs(z)) < E + 4 or any(math.hypot(x - tx, z - tz) < tr for tx, tz, tr in taken):
        continue
    merge(f"background_{sector(x, z)}", rnd.choice(["tree_round", "tree_round_tall", "tree_pine",
                                                      "tree_pine", "bush"]),
          x, z, rnd.uniform(0, 360), rnd.uniform(0.9, 1.4))
    taken.append((x, z, 2.0))
    n += 1
for k in range(12):
    a = math.radians(k * 30 + rnd.uniform(-8, 8))
    r = rnd.uniform(72, 86)
    merge("hills_" + ("n" if math.sin(a) < 0 else "s"), "hill", r * math.cos(a), r * math.sin(a),
          rnd.uniform(0, 360), rnd.uniform(0.9, 1.3))
for k in range(12):
    a = math.radians(k * 30 + 15 + rnd.uniform(-8, 8))
    r = rnd.uniform(96, 118)
    merge("canyon_" + quadrant(r * math.cos(a), r * math.sin(a)), "mesa_a" if k % 2 else "mesa_b",
          r * math.cos(a), r * math.sin(a), rnd.uniform(0, 360), rnd.uniform(1.0, 1.6))
for k in range(10):
    a = math.radians(k * 36 + rnd.uniform(-10, 10))
    r = rnd.uniform(70, 120)
    merge("clouds_" + quadrant(r * math.cos(a), r * math.sin(a)), "cloud", r * math.cos(a), r * math.sin(a),
          rnd.uniform(0, 360), rnd.uniform(1.6, 2.6), y=rnd.uniform(28, 44))
for x, y, z, r, s in ((-40, 18, -52, 0, 1.3), (44, 22, -40, 40, 1.4), (52, 16, 30, 80, 1.2)):
    place("balloon", x, z, r, s, y, "Sky")

# Nothing tall may stand near a rail (the follow camera): the block props keep 1.8 m inside the
# lawns' edge (3.8 m from the rail) and the town starts outside the outer barrier.
for _, x, z, _ in town:
    assert not near_rail(x, z, 6.0), (x, z)

# --- write the merged chunks ------------------------------------------------------------------
STATIC = {"barriers": {}, "nature": {"lightmap_scale": 0.5}, "flags": {"lightmap_scale": 0.5},
          "background": {"lightmap_scale": 0.2}, "hills": {"lightmap_scale": 0.1},
          "canyon": {"lightmap_scale": 0.1}, "clouds": {"lightmap_scale": 0.05, "cast_shadows": False}}
GROUP = {"barriers": "Track", "flags": "Buildings", "nature": "Nature", "clouds": "Sky"}
total = 0
for chunk in sorted(chunks):
    kind = chunk.split("_")[0]
    path = os.path.join(MODELS, chunk + ".glb")
    tris = chunks[chunk].write_glb(path)
    total += tris
    material = "cloud" if kind == "clouds" else "props"
    with open(path + ".import.json", "w") as f:
        f.write('{\n  "type": "model_import",\n  "version": 1,\n  "lods": 0,\n  "materials": {\n'
                '    "props": "style/materials/%s.material.json"\n  }\n}\n' % material)
    title = " ".join(w.capitalize() if len(w) > 2 else w.upper() for w in chunk.split("_"))
    plain(title, GROUP.get(kind, "Background"),
          {"Mesh": {"mesh": f"models/park/{chunk}.glb"}, "Static": STATIC[kind]})
    print(f"{chunk}: {tris} triangles")
with open(bed + ".import.json", "w") as f:
    f.write('{\n  "type": "model_import",\n  "version": 1,\n  "lods": 0,\n  "materials": {\n'
            '    "props": "style/materials/track.material.json"\n  }\n}\n')

# The rails: light steel with a dark groove (the ship had near-black ones).
RAIL_MATERIALS = {
    "rail": {"base_color": [0.46, 0.49, 0.55], "roughness": 0.35, "specular": True, "rim": False,
             "shadow_tint": [0.6, 0.62, 0.9]},
    "rail_groove": {"base_color": [0.09, 0.095, 0.11], "roughness": 0.7, "rim": False},
}
for name, fields in RAIL_MATERIALS.items():
    dump({"type": "material", "version": 2, **fields},
         os.path.join(CONTENT, "materials", name + ".material.json"))

# --- scene files ------------------------------------------------------------------------------
scene_path = os.path.join(SCENES, "main.scene.json")
main = json.load(open(scene_path))
scene_id = main["id"]
dump({"type": "layer", "version": 1, "scene": scene_id, "entities": entities},
     os.path.join(SCENES, "main.scenery.layer.json"))
# The spaceship's lamps layer, ambient fill and Atmosphere go; the daylight prefab brings the
# sun, ambient light, sky, look and bake settings.
lamps = os.path.join(SCENES, "main.lights.layer.json")
if os.path.exists(lamps):
    os.remove(lamps)
main["layers"] = [l for l in main["layers"] if l["name"] != "lights"]
main["entities"] = [e for e in main["entities"]
                    if e["name"] not in ("Atmosphere", "Ambient Light", "Daylight")]
main["entities"].append({"id": eid("Daylight"), "name": "Daylight",
                         "prefab": "style/prefabs/daylight.prefab.json",
                         "components": {"BakedLighting": {"texels_per_meter": TEXELS}}})
dump(main, scene_path)
# The maze layer: grass floor, the blocks as lawns (same boxes: code/core/coin_rush.cpp only
# counts boxes taller than 1.5 m as hiding the bot, so the open park hides nothing).
maze_path = os.path.join(SCENES, "main.maze.layer.json")
maze = json.load(open(maze_path))
for e in maze["entities"]:
    c = e["components"]
    if e["name"] == "Floor":
        c["Transform"] = {"scale": [50.0, 1.0, 50.0]}
        c["Mesh"] = {"mesh": "plane", "material": "style/materials/grass.material.json"}
        c["Static"] = {"lightmap_scale": 0.3}
    elif e["name"].startswith("Wall "):
        t = c["Transform"]
        t["position"][1] = LAWN / 2
        t["scale"][1] = LAWN / 2
        c["Mesh"] = {"mesh": "cube", "material": "style/materials/grass.material.json"}
        c["Static"] = {"lightmap_scale": 0.5}
dump(maze, maze_path)
print(f"{len(blocks)} blocks, {len(chunks)} merged models ({total} triangles), "
      f"{sum(1 for e in entities if 'prefab' in e)} prefab instances")
