#!/usr/bin/env python3
"""Coin Rush's level look: the retro arcade valley (Vlad's synthwave refs, Dec 8 2026; it
replaced the Park circuit). docs/environment.md.

Reads the railway (content/scenes/main.rails.json, as the engine bakes it: tools/rail_curves.py)
and writes:
  - content/models/retro/*.glb: the neon track (a purple deck under every rail with glowing
    yellow edges, junction pads, pillars where the track is up), purple low-poly rocks with lime
    tops, palms, glowing cubes, arcade cabinets, pixel-art signs, chevrons, the checkered arch,
    waterfalls, mountains and the striped sunset sun; many small props merged into one model per
    area (one draw each on phones), lit parts in their own glowing models;
  - content/materials/retro/*.material.json, the rail materials;
  - the scene: main.scenery.layer.json is replaced, the Floor (layer maze) turns to the purple
    valley floor, main.scene.json gets the "Retro Sunset" entity (sun, purple ambient, sky,
    look with bloom and fog, bake settings) in place of the style's daylight prefab.
Rails, coins, robots and UI are never touched. Python only (no rt): the files are written as
the engine saves them. Needs numpy + shapely and the engine's style/tools (meshkit) next to the
game (games/coin-rush in the engine checkout) or ROBOTAG_ENGINE.

    python3 games/coin-rush/tools/environment.py games/coin-rush
Then bake in the editor (Window > Lighting) and re-bake for Android.

Pillars are for now our own boxes under the deck; the engine's pillar system (Vlad asked for it,
Dec 8 2026) can replace them. Nothing taller than the neon edges stands within 3 m of a rail
(the follow camera is about 3 m behind and 1.2 m up)."""
import hashlib, json, math, os, random, re, sys

# tools/platform.py would shadow Python's own platform module (shapely imports it).
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path = [p for p in sys.path if os.path.abspath(p or ".") != HERE]

import numpy as np  # noqa: E402
from shapely.geometry import LineString, Point  # noqa: E402

GAME = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, ".."))
ENGINE = os.path.abspath(os.path.join(GAME, "..", ".."))
if not os.path.isdir(os.path.join(ENGINE, "style", "tools")):
    ENGINE = os.environ.get("ROBOTAG_ENGINE", ENGINE)
sys.path.insert(0, os.path.join(ENGINE, "style", "tools"))
from meshkit import Mesh, rot_y, rot_z, shade, srgb  # noqa: E402

sys.path.append(HERE)
from rail_curves import load_rails  # noqa: E402

CONTENT = os.path.join(GAME, "content")
SCENES = os.path.join(CONTENT, "scenes")
MODELS = os.path.join(CONTENT, "models", "retro")
MATERIALS = os.path.join(CONTENT, "materials", "retro")
SEED = 2026
DECK_HALF = 1.25     # Deck half width (the robot is ~1 m wide).
DECK_DROP = 0.07     # Deck top under the rail's centre line (the groove floor; foot top -0.06).
DECK_DEPTH = 0.45    # Deck slab thickness.
EDGE = 0.25          # Neon edge width ...
EDGE_HEIGHT = 0.12   # ... and height over the deck.
PAD = 4.3            # Junction pad radius (the junction curves with radius 4 stay on it).
PILLAR_EVERY = 7.0   # Metres between pillars where the deck is up.
CAMERA_CLEAR = 3.0   # Nothing tall closer to a rail than this.
TEXELS = 4.0         # Lightmap detail.
STEP = 0.75          # Deck mesh: metres per segment along a rail...
PIECE = 3            # ...and segments per separate piece (see deck_for).
NEAR = 8.0           # Props whose middle is this close to a rail go in small models that can fade.
CELL = 8.0           # Their models: one per CELL x CELL metres (the engine fades models up to 16 m).

rnd = random.Random(SEED)
C = {k: srgb(v) for k, v in {
    "deck": "#5b4a8c", "deck_side": "#3e2f6a", "deck_bottom": "#2c2050", "neon": "#ffd23c",
    "pillar": "#4a3878", "pillar_dark": "#33265a", "glow": "#ff9a2e",
    "rock1": "#5a2fa8", "rock2": "#7a45c8", "rock3": "#9a5ee0", "rock_dark": "#3a1d70",
    "lime": "#8ee03c", "lime_dark": "#5fae2a", "trunk": "#8a5530", "trunk2": "#6e4024",
    "frond": "#7fd23a", "frond2": "#4fa02a", "pink": "#ff4fd8", "magenta": "#d63cff",
    "cyan": "#38e8ff", "white": "#f4eeff", "black": "#160f2a", "cab": "#3a2a8a",
    "water": "#46d8ff", "mount1": "#4b2a8f", "mount2": "#6a3aaf", "checker_w": "#ffffff",
    "checker_b": "#1b1530", "sun_top": "#ffe14a", "sun_bottom": "#ff3d8b",
}.items()}


def eid(name):
    return "e_" + hashlib.sha1(("coin-rush-retro/" + name).encode()).hexdigest()[:8]


def dump(obj, path):
    """JSON as the engine writes it: 2-space indent, number lists on one line."""
    text = json.dumps(obj, indent=2)
    text = re.sub(r"\[\s+([-0-9.e,\s]+?)\s+\]",
                  lambda m: "[" + ", ".join(v.strip() for v in m.group(1).split(",")) + "]", text)
    with open(path, "w") as fh:
        fh.write(text + "\n")


def r3(v):
    return round(float(v), 3)


def quadrant(x, z):
    return ("n" if z < 0 else "s") + ("e" if x > 0 else "w")


def sector(x, z, n=8):
    """Which of n slices round the centre (1..n): keeps far models small (LOD hint, bounds)."""
    return int((math.atan2(z, x) + math.pi) / (2 * math.pi) * n) % n + 1


# --- the railway ------------------------------------------------------------------------------
rails_doc = json.load(open(os.path.join(SCENES, "main.rails.json")))
curves = load_rails(os.path.join(SCENES, "main.rails.json"))
nodes = {n["id"]: n for n in rails_doc["nodes"]}
samples = {cid: c.sample(STEP) for cid, c in curves.items()}
plan = [LineString([(p[0], p[2]) for _, p, _, _ in s]) for s in samples.values()]


def rail_distance(x, z):
    return min(ln.distance(Point(x, z)) for ln in plan)


def clear(x, z, r):
    """Room for a prop of radius r: CAMERA_CLEAR from every rail, high or low."""
    return rail_distance(x, z) > r + CAMERA_CLEAR


chunks = {}  # name -> Mesh


def near(kind, x, z, far_chunk):
    """The model a prop goes in: near a rail, a small one per CELL (the engine fades a model
    standing between the follow camera and the robot, but only one up to 16 m across); further
    out, `far_chunk` (big merged models, fewer draws)."""
    if rail_distance(x, z) >= NEAR:
        return far_chunk
    ix, iz = int(math.floor(x / CELL)), int(math.floor(z / CELL))
    tag = lambda v: ("p" if v >= 0 else "m") + str(abs(v))
    return f"{kind}_c{tag(ix)}{tag(iz)}"


def add(chunk, mesh, offset=(0, 0, 0), rot=0.0, scale=1.0):
    s = scale if isinstance(scale, (list, tuple)) else (scale, scale, scale)
    chunks.setdefault(chunk, Mesh()).add(mesh, offset=offset, rot=rot_y(rot), scale=s)


def side_of(t):
    s = np.cross(t, [0.0, 1.0, 0.0])
    n = np.linalg.norm(s)
    return s / n if n > 1e-6 else np.array([1.0, 0, 0])


# --- the track: deck, neon edges, pads, pillars -----------------------------------------------
def deck_for(curve, rows):
    """Deck slab and neon edges along one rail, from the pad's edge at each end."""
    deck, neon = Mesh(), Mesh()
    inside = [r for r in rows if PAD - 0.6 <= r[0] <= curve.length - (PAD - 0.6)]
    neon_rows = [r for r in rows if PAD <= r[0] <= curve.length - PAD]
    frames = []
    for s, p, t, up in inside:
        side = side_of(t)
        frames.append((s, p - up * DECK_DROP, side, up))
    # The deck and its edges come in short pieces (PIECE segments each), every other one a few
    # millimetres lower and narrower: no corner is shared, so the engine's camera sees a row of
    # small boxes along the rail, not one box over a whole ramp (which it takes for a roof and
    # pulls the follow camera in under it).
    def piece(j):
        return 0.004 if (j // PIECE) % 2 else 0.0
    for j, ((s0, a, sa, ua), (s1, b, sb, ub)) in enumerate(zip(frames, frames[1:])):
        o = piece(j)
        a, b = a - ua * o, b - ub * o
        half = DECK_HALF - o
        top = lambda q, sd, w: q + sd * w
        # Top, both sides, bottom.
        deck.quad(top(a, sa, -half), top(b, sb, -half), top(b, sb, half), top(a, sa, half),
                  C["deck"], out=tuple(ua))
        for k in (-1, 1):
            a0, b0 = a + sa * k * half, b + sb * k * half
            deck.quad(a0, b0, b0 - ub * DECK_DEPTH, a0 - ua * DECK_DEPTH, C["deck_side"], out=tuple(sa * k))
        deck.quad(a - sa * half - ua * DECK_DEPTH, a + sa * half - ua * DECK_DEPTH,
                  b + sb * half - ub * DECK_DEPTH, b - sb * half - ub * DECK_DEPTH,
                  C["deck_bottom"], out=tuple(-ua))
    edge = [f for f in frames if neon_rows and neon_rows[0][0] - 1e-6 <= f[0] <= neon_rows[-1][0] + 1e-6]
    for j, ((s0, a, sa, ua), (s1, b, sb, ub)) in enumerate(zip(edge, edge[1:])):
        o = piece(j)
        a, b = a - ua * o, b - ub * o
        for k in (-1, 1):
            o0, o1 = k * (DECK_HALF - o), k * (DECK_HALF - EDGE - o)
            h = EDGE_HEIGHT
            neon.quad(a + sa * o0 + ua * h, b + sb * o0 + ub * h, b + sb * o1 + ub * h, a + sa * o1 + ua * h,
                      C["neon"], out=tuple(ua))
            neon.quad(a + sa * o1 + ua * h, b + sb * o1 + ub * h, b + sb * o1, a + sa * o1, C["neon"],
                      out=tuple(-sa * k))
            neon.quad(a + sa * o0, b + sb * o0, b + sb * o0 + ub * h, a + sa * o0 + ua * h, C["neon"],
                      out=tuple(sa * k))
    return deck, neon


def low_rails_near(x, z, top, own):
    """Another rail passes under this spot lower than `top` (a pillar there would block it)."""
    for cid, rows in samples.items():
        if cid == own:
            continue
        for _, p, _, _ in rows[::2]:
            if p[1] < top and math.hypot(p[0] - x, p[2] - z) < CAMERA_CLEAR + 0.6:
                return True
    return False


pillars = 0
for cid, curve in curves.items():
    rows = samples[cid]
    mid = curve.at(curve.length / 2)[0]
    deck, neon = deck_for(curve, rows)
    add("track_" + quadrant(mid[0], mid[2]), deck)
    add("neon_" + quadrant(mid[0], mid[2]), neon)
    for s in np.arange(PILLAR_EVERY / 2, curve.length - 2.0, PILLAR_EVERY):
        if s < PAD + 0.5 or s > curve.length - PAD - 0.5:
            continue
        p, t, up = curve.at(s)
        h = p[1] - DECK_DROP - DECK_DEPTH
        if h < 0.8 or low_rails_near(p[0], p[2], p[1] + 0.5, cid):
            continue
        yaw = math.degrees(math.atan2(-t[0], -t[2]))
        pm, gm = Mesh(), Mesh()
        pm.box((0, h / 2, 0), (1.1, h, 1.1), C["pillar"], top=C["pillar_dark"])
        pm.box((0, h - 0.12, 0), (2.2, 0.24, 1.3), C["pillar_dark"])
        pm.box((0, 0.15, 0), (1.5, 0.3, 1.5), C["pillar_dark"])
        gm.box((0, min(h - 0.6, h * 0.6), 0), (1.16, 0.22, 1.16), C["glow"])
        add("track_" + quadrant(p[0], p[2]), pm, (p[0], 0, p[2]), yaw)
        add("neon_" + quadrant(p[0], p[2]), gm, (p[0], 0, p[2]), yaw)
        pillars += 1
for n in nodes.values():
    x, y, z = n["position"]
    top = y - DECK_DROP - 0.02  # A hair under the decks running onto it.
    pad = Mesh()
    pad.cylinder((0, top - DECK_DEPTH, 0), PAD, DECK_DEPTH, C["deck_side"], seg=20, top=C["deck"], smooth=False)
    if top - DECK_DEPTH > 0.8:
        h = top - DECK_DEPTH
        pad.box((0, h / 2, 0), (1.8, h, 1.8), C["pillar"], top=C["pillar_dark"])
        pad.box((0, 0.15, 0), (2.4, 0.3, 2.4), C["pillar_dark"])
        ring = Mesh()
        ring.box((0, h * 0.6, 0), (1.86, 0.24, 1.86), C["glow"])
        add("neon_" + quadrant(x, z), ring, (x, 0, z))
    add("track_" + quadrant(x, z), pad, (x, 0, z))


# --- props ------------------------------------------------------------------------------------
def rock(w, h, top=True):
    """Low-poly purple rock / plateau: a tapered jagged prism, a lime cap on most."""
    m, n = Mesh(), rnd.randint(5, 7)
    ang = sorted(rnd.uniform(0, 2 * math.pi) for _ in range(n))
    poly = [(math.cos(a) * w * rnd.uniform(0.75, 1.0), math.sin(a) * w * rnd.uniform(0.75, 1.0)) for a in ang]
    shrink = rnd.uniform(0.7, 0.9)
    tp = [(x * shrink, z * shrink) for x, z in poly]
    cols = [C["rock1"], C["rock2"], C["rock3"], C["rock_dark"]]
    m.prism(poly, 0, h, lambda i: cols[(i * 7 + n) % 4], top=C["lime"] if top else C["rock3"], top_poly=tp)
    if top:
        m.prism([(x * 0.98, z * 0.98) for x, z in tp], h, h + 0.25, C["lime_dark"], top=C["lime"])
    return m


def palm(h=5.0):
    m, lean, segs = Mesh(), rnd.uniform(-0.25, 0.25), 6
    for i in range(segs):
        y = i * h / segs
        m.box((lean * y * y / h, y + h / segs / 2, 0), (0.42 - i * 0.03, h / segs * 0.95, 0.42 - i * 0.03),
              C["trunk"] if i % 2 else C["trunk2"])
    top = (lean * h, h, 0)
    for k in range(7):
        a = k * 2 * math.pi / 7 + rnd.uniform(-0.2, 0.2)
        f = Mesh()
        f.tri((0, 0, -0.35), (0, 0, 0.35), (2.4, -0.7, 0), C["frond"] if k % 2 else C["frond2"])
        f.tri((0, 0.15, 0), (0, 0, -0.35), (2.4, -0.7, 0), C["frond2"])
        f.tri((0, 0.15, 0), (2.4, -0.7, 0), (0, 0, 0.35), C["frond"])
        m.add(f, offset=top, rot=rot_y(math.degrees(a)))
    m.box(top, (0.6, 0.5, 0.6), C["frond2"])
    return m


def arcade_cabinet(col):
    m, s = Mesh(), Mesh()
    m.box((0, 0.9, 0), (0.9, 1.8, 0.8), C["cab"])
    m.box((0, 1.35, -0.25), (0.92, 0.7, 0.4), C["cab"])
    m.box((0, 0.95, -0.42), (0.92, 0.12, 0.25), col)
    m.box((-0.47, 1.0, 0), (0.04, 1.9, 0.82), col)
    m.box((0.47, 1.0, 0), (0.04, 1.9, 0.82), col)
    s.box((0, 1.4, -0.46), (0.68, 0.48, 0.02), C["cyan"])
    s.box((0, 1.92, -0.43), (0.86, 0.2, 0.05), col)
    return m, s


INVADER = ["..X.....X..", "...X...X...", "..XXXXXXX..", ".XX.XXX.XX.", "XXXXXXXXXXX",
           "X.XXXXXXX.X", "X.X.....X.X", "...XX.XX..."]
PAD_ART = ["..XXXXXXXXXXX..", ".XXXXXXXXXXXXX.", "XX.X.XXXXXX.XXX", "X...XXXXXXX.X.X",
           "XX.X.XXXXXXX.XX", "XXXXXXX.XXXXXXX", ".XXX.......XXX."]


def pixel_sign(pattern, px_col, frame_col, cell=0.45):
    """A big pixel-art board on two posts, facing -Z."""
    w, h = len(pattern[0]) * cell + 0.9, len(pattern) * cell + 0.9
    board, glow = Mesh(), Mesh()
    board.box((0, 3.0 + h / 2, 0.08), (w, h, 0.25), C["black"])
    for xo in (-w / 2 + 0.3, w / 2 - 0.3):
        board.box((xo, 1.5, 0.25), (0.35, 3.0, 0.35), C["pillar_dark"])
    for cx, cy, sx, sy in ((0, 3.1, w, 0.2), (0, 3.0 + h - 0.1, w, 0.2), (-w / 2 + 0.1, 3.0 + h / 2, 0.2, h),
                           (w / 2 - 0.1, 3.0 + h / 2, 0.2, h)):
        glow.box((cx, cy, -0.07), (sx, sy, 0.06), frame_col)
    for r, row in enumerate(pattern):
        for c, ch in enumerate(row):
            if ch == "X":
                glow.box((-len(row) * cell / 2 + (c + 0.5) * cell, 3.0 + h - 0.45 - (r + 0.5) * cell, -0.07),
                         (cell * 0.9, cell * 0.9, 0.06), px_col)
    return board, glow


def chevron_sign():
    b, g = Mesh(), Mesh()
    b.box((0, 1.7, 0), (2.6, 1.1, 0.2), C["black"])
    for xo in (-1.0, 1.0):
        b.box((xo, 0.6, 0.12), (0.18, 1.2, 0.18), C["pillar_dark"])
    for cx, cy, sx, sy in ((0, 1.2, 2.6, 0.1), (0, 2.2, 2.6, 0.1), (-1.25, 1.7, 0.1, 1.1), (1.25, 1.7, 0.1, 1.1)):
        g.box((cx, cy, -0.12), (sx, sy, 0.06), C["magenta"])
    for k in range(3):
        x0 = -0.7 + k * 0.55
        g.tri((x0, 1.4, -0.14), (x0 + 0.35, 1.7, -0.14), (x0, 2.0, -0.14), C["neon"])
    return b, g


def flag_arch():
    """A neon arch over the track (5 m high inside) with checkered flags on its posts."""
    b, g = Mesh(), Mesh()
    r, seg, foot = 3.6, 14, 1.6
    for i in range(seg):
        a0, a1 = math.pi * i / seg, math.pi * (i + 1) / seg
        x0, y0, x1, y1 = math.cos(a0) * r, foot + math.sin(a0) * r, math.cos(a1) * r, foot + math.sin(a1) * r
        piece = Mesh()
        piece.box((0, 0, 0), (math.hypot(x1 - x0, y1 - y0) + 0.05, 0.5, 0.6), C["neon"] if i % 2 == 0 else C["glow"])
        g.add(piece, offset=((x0 + x1) / 2, (y0 + y1) / 2, 0), rot=rot_z(math.degrees(math.atan2(y1 - y0, x1 - x0))))
    for s in (-1, 1):
        b.box((s * r, foot / 2, 0), (0.6, foot, 0.6), C["pillar"])
        b.box((s * (r + 0.5), 4.0, 0), (0.12, 4.0, 0.12), C["white"])
        for i in range(4):
            for j in range(3):
                b.box((s * (r + 0.5) + s * (0.3 + i * 0.4), 5.5 - j * 0.4, 0), (0.4, 0.4, 0.04),
                      C["checker_w"] if (i + j) % 2 == 0 else C["checker_b"])
    return b, g


def mountain(r, h):
    m, n = Mesh(), 7
    poly = [(math.cos(2 * math.pi * k / n) * r * rnd.uniform(0.7, 1.0),
             math.sin(2 * math.pi * k / n) * r * rnd.uniform(0.7, 1.0)) for k in range(n)]
    apex = (rnd.uniform(-0.15, 0.15) * r, h, rnd.uniform(-0.15, 0.15) * r)
    cols = [C["mount1"], C["mount2"], C["rock1"]]
    for k in range(n):
        a, b = poly[k], poly[(k + 1) % n]
        m.tri((a[0], 0, a[1]), (b[0], 0, b[1]), apex, cols[k % 3])
    return m


def sunset_sun(radius=46.0, stripes=7):
    """The striped synthwave sun: a disc facing +Z, yellow at the top to pink at the bottom,
    cut by gaps that widen towards the bottom."""
    m, seg = Mesh(), 40
    cuts = [(-radius + (k + 0.5) * radius / stripes * 1.0, 0.6 + k * 0.5) for k in range(stripes)]

    def solid(y):
        return all(not (c - w / 2 < y < c + w / 2) for c, w in cuts)
    rows = np.linspace(-radius, radius, 60)
    for y0, y1 in zip(rows, rows[1:]):
        if not solid((y0 + y1) / 2):
            continue
        w0, w1 = math.sqrt(max(radius ** 2 - y0 ** 2, 0)), math.sqrt(max(radius ** 2 - y1 ** 2, 0))
        f = (y0 + radius) / (2 * radius)
        col = [C["sun_bottom"][i] * (1 - f) + C["sun_top"][i] * f for i in range(3)]
        m.quad((-w0, y0, 0), (w0, y0, 0), (w1, y1, 0), (-w1, y1, 0), col, out=(0, 0, 1))
    del seg
    return m


# Rocks and plateaus: small near the track, big ones far out, lime tops.
placed = []


def free(x, z, r):
    return clear(x, z, r) and not any(math.hypot(x - a, z - b) < r + c for a, b, c in placed)


for k in range(520):
    x, z = rnd.uniform(-78, 78), rnd.uniform(-78, 78)
    near_middle = abs(x) < 52 and abs(z) < 52
    w = rnd.uniform(1.5, 3.5) if near_middle else rnd.uniform(2.5, 7.0)
    if not free(x, z, w):
        continue
    h = rnd.uniform(0.8, 3.0) if near_middle else rnd.uniform(3.0, 12.0)
    chunk = near("rocks", x, z, "rocks_" + quadrant(x, z)) if near_middle else f"far_{sector(x, z)}"
    add(chunk, rock(w, h, top=rnd.random() < 0.7), (x, 0, z), rnd.uniform(0, 360))
    placed.append((x, z, w))
    if rnd.random() < 0.35 and w > 2.5:
        add(chunk, palm(rnd.uniform(4, 6.5)), (x, h + 0.25, z), rnd.uniform(0, 360))
n = 0
while n < 45:
    x, z = rnd.uniform(-56, 56), rnd.uniform(-56, 56)
    if free(x, z, 1.0):
        add(near("palms", x, z, "palms_" + quadrant(x, z)), palm(rnd.uniform(4.5, 7)), (x, 0, z), rnd.uniform(0, 360))
        placed.append((x, z, 1.0))
        n += 1
# Glowing cubes (pink / magenta / yellow), lit on top.
n = 0
while n < 22:
    x, z = rnd.uniform(-50, 50), rnd.uniform(-50, 50)
    s = rnd.uniform(1.2, 2.4)
    if free(x, z, s * 0.75):
        col, yaw = rnd.choice([C["pink"], C["magenta"], C["neon"]]), rnd.uniform(0, 90)
        cube, lit = Mesh(), Mesh()
        cube.box((0, s / 2, 0), (s, s, s), shade(col, 0.55), top=shade(col, 0.8))
        lit.box((0, s + 0.01, 0), (s * 0.6, 0.02, s * 0.6), C["white"])
        add(near("rocks", x, z, "rocks_" + quadrant(x, z)), cube, (x, 0, z), yaw)
        add(near("glow", x, z, "glow_" + quadrant(x, z)), lit, (x, 0, z), yaw)
        placed.append((x, z, s))
        n += 1
# Arcade cabinets in little rows, screens facing the track.
for gx, gz in ((-28, 14), (30, -8), (2, 24), (-30, -10), (26, 26)):
    for k in range(3):
        x, z = gx + k * 1.1, gz
        if not free(x, z, 0.7):
            continue
        body, screen = arcade_cabinet(rnd.choice([C["pink"], C["cyan"], C["neon"]]))
        yaw = 180.0 if rail_distance(x, z + 3) < rail_distance(x, z - 3) else 0.0
        add(near("rocks", x, z, "rocks_" + quadrant(x, z)), body, (x, 0, z), yaw)
        add(near("glow", x, z, "glow_" + quadrant(x, z)), screen, (x, 0, z), yaw)
        placed.append((x, z, 0.7))
# Pixel-art signs round the valley, facing the middle.
for x, z, art, col in ((-56, -22, INVADER, C["cyan"]), (54, -38, PAD_ART, C["white"]), (-44, 50, PAD_ART, C["white"]),
                       (57, 30, INVADER, C["pink"]), (0, -62, INVADER, C["cyan"]), (10, 60, INVADER, C["lime"])):
    if not clear(x, z, 4.0):
        continue
    board, lit = pixel_sign(art, col, C["magenta"])
    yaw = math.degrees(math.atan2(x, z))  # -Z face towards the middle.
    add(f"far_{sector(x, z)}", board, (x, 0, z), yaw)
    add("glow_" + quadrant(x, z), lit, (x, 0, z), yaw)
# Chevrons on the outside of some bends, 3.6 m out; the checkered arch over the eastern straight.
rail_ids = list(curves)
for idx, frac in ((0, 0.5), (2, 0.55), (3, 0.5), (5, 0.45), (6, 0.5)):
    c = curves[rail_ids[idx]]
    p, t, _ = c.at(c.length * frac)
    if p[1] > 0.6:
        continue
    s_ahead = c.at(min(c.length, c.length * frac + 3.0))[1]
    turn = np.cross(t, s_ahead)[1]  # > 0: bending left (seen from above, x right, z down).
    side = side_of(t) * (1 if turn > 0 else -1)
    q = p + side * (CAMERA_CLEAR + 0.6)
    if not free(q[0], q[2], 0.2):
        continue
    board, lit = chevron_sign()
    yaw = math.degrees(math.atan2(-t[0], -t[2])) + 180  # Facing robots coming along the rail.
    add(near("rocks", q[0], q[2], "rocks_" + quadrant(q[0], q[2])), board, (q[0], 0, q[2]), yaw)
    add(near("glow", q[0], q[2], "glow_" + quadrant(q[0], q[2])), lit, (q[0], 0, q[2]), yaw)
c = curves[rail_ids[3]]  # N4 -> N5, the eastern straight.
p, t, _ = c.at(c.length * 0.5)
arch, lit = flag_arch()
yaw = math.degrees(math.atan2(-t[0], -t[2]))
add("rocks_arch", arch, (p[0], p[1] - DECK_DROP, p[2]), yaw)  # Their own models: they fade.
add("glow_arch", lit, (p[0], p[1] - DECK_DROP, p[2]), yaw)
# Waterfalls: glowing cyan sheets down two tall plateaus out west and east.
for x, z, h in ((-64, -6, 11.0), (62, 6, 10.0)):
    add(f"far_{sector(x, z)}", rock(7.0, h), (x, 0, z))
    fall = Mesh()
    fall.quad((-1.6, 0, 0), (1.6, 0, 0), (1.6, h, 0), (-1.6, h, 0), C["water"], out=(0, 0, 1))
    toward = math.degrees(math.atan2(x, z)) + 180  # +Z face towards the middle.
    off = np.array([-math.sin(math.radians(toward)), 0, -math.cos(math.radians(toward))]) * -5.2
    add("glow_falls", fall, (x + off[0], 0, z + off[2]), toward)
# Mountains round the valley and the sunset sun in the north (where the sun light comes from).
for k in range(26):
    a = 2 * math.pi * k / 26 + rnd.uniform(-0.05, 0.05)
    r = rnd.uniform(120, 160)
    x, z = math.cos(a) * r, math.sin(a) * r
    add("mountains_" + quadrant(x, z), mountain(rnd.uniform(14, 26), rnd.uniform(16, 34)), (x, 0, z))
add("sky_sun", sunset_sun(), (0, 34.0, -235.0))

# --- write the models -------------------------------------------------------------------------
os.makedirs(MODELS, exist_ok=True)
os.makedirs(MATERIALS, exist_ok=True)
for f in os.listdir(MODELS):
    os.remove(os.path.join(MODELS, f))
MATERIAL_OF = {"neon": "neon", "glow": "glow", "sky": "sun"}
STATIC = {"track": {}, "neon": {"cast_shadows": False}, "glow": {"cast_shadows": False},
          "rocks": {"lightmap_scale": 0.5}, "palms": {"lightmap_scale": 0.5},
          "far": {"lightmap_scale": 0.15}, "mountains": {"lightmap_scale": 0.05}}
GROUP = {"track": "Track", "neon": "Track", "glow": "Props", "rocks": "Props", "palms": "Props",
         "far": "Background", "mountains": "Background", "sky": "Sky"}
entities, groups = [], {}
for g in ("Track", "Props", "Background", "Sky"):
    groups[g] = eid("group/" + g)
    entities.append({"id": groups[g], "name": g, "components": {}})
total = 0
for chunk in sorted(chunks):
    kind = chunk.split("_")[0]
    path = os.path.join(MODELS, chunk + ".glb")
    tris = chunks[chunk].write_glb(path)
    lo, hi = chunks[chunk].bounds()
    size = max(hi[i] - lo[i] for i in range(3))
    assert tris <= 5000 and size <= 200, f"{chunk}: {tris} triangles, {size:.0f} m (engine art checks)"
    if "_c" in chunk or chunk.endswith("_arch"):
        across = math.dist(lo, hi)
        assert across <= 16.0, f"{chunk} is {across:.1f} m across: the engine won't fade it"
    total += tris
    material = "materials/retro/%s.material.json" % MATERIAL_OF.get(kind, "props")
    with open(path + ".import.json", "w") as f:
        f.write('{\n  "type": "model_import",\n  "version": 1,\n  "lods": 0,\n  "materials": {\n'
                '    "props": "%s"\n  }\n}\n' % material)
    title = " ".join(w.capitalize() if len(w) > 2 else w.upper() for w in chunk.split("_"))
    comps = {"Mesh": {"mesh": f"models/retro/{chunk}.glb"}}
    if kind != "sky":
        comps["Static"] = STATIC[kind]
    entities.append({"id": eid(title), "name": title, "parent": groups[GROUP[kind]], "components": comps})
    print(f"{chunk}: {tris} triangles")
entities.append({"id": eid("Ground Far"), "name": "Ground Far", "parent": groups["Background"],
                 "components": {"Transform": {"position": [0.0, -0.03, 0.0], "scale": [200.0, 1.0, 200.0]},
                                "Mesh": {"mesh": "plane", "material": "materials/retro/ground.material.json"},
                                "Static": {"lightmap_scale": 0.05}}})

# Materials: toon with vertex colours (deck, rocks, palms), glowing ones (bloom on Medium / High).
toon = {"type": "material", "version": 2, "base_color": [1.0, 1.0, 1.0], "roughness": 0.85,
        "band_softness": 0.12, "shadow_tint": [0.55, 0.45, 0.95], "rim": False, "rim_light": 0.25}
MATS = {
    "props": toon,
    "ground": {**toon, "base_color": [0.075, 0.03, 0.2], "rim_light": 0.0},
    "neon": {"type": "material", "version": 2, "family": "emissive", "base_color": [1.0, 1.0, 1.0], "intensity": 2.2},
    "glow": {"type": "material", "version": 2, "family": "emissive", "base_color": [1.0, 1.0, 1.0], "intensity": 1.8},
    "sun": {"type": "material", "version": 2, "family": "emissive", "base_color": [1.0, 1.0, 1.0], "intensity": 1.6},
}
for name, fields in MATS.items():
    dump(fields, os.path.join(MATERIALS, name + ".material.json"))
# The rails: lavender lips on a dark purple groove.
RAIL_MATERIALS = {
    "rail": {"base_color": [0.32, 0.28, 0.5], "roughness": 0.35, "specular": True, "rim": False,
             "shadow_tint": [0.55, 0.45, 0.95]},
    "rail_groove": {"base_color": [0.025, 0.015, 0.05], "roughness": 0.7, "rim": False},
}
for name, fields in RAIL_MATERIALS.items():
    dump({"type": "material", "version": 2, **fields}, os.path.join(CONTENT, "materials", name + ".material.json"))

# --- scene files ------------------------------------------------------------------------------
scene_path = os.path.join(SCENES, "main.scene.json")
main = json.load(open(scene_path))
dump({"type": "layer", "version": 1, "scene": main["id"], "entities": entities},
     os.path.join(SCENES, "main.scenery.layer.json"))
main["entities"] = [e for e in main["entities"] if e["name"] not in ("Daylight", "Retro Sunset")]
main["entities"].append({"id": eid("Retro Sunset"), "name": "Retro Sunset", "components": {
    # Light from the low sun in the north (the sun disc), purple fill in the shade.
    "Transform": {"position": [0.0, 20.0, -20.0], "rotation": [-38.0, 160.0, 0.0]},
    "DirectionalLight": {"color": [1.0, 0.72, 0.62], "intensity": 1.05},
    "AmbientLight": {"color": [0.62, 0.42, 1.0], "intensity": 0.55},
    "Sky": {"zenith_color": [0.035, 0.012, 0.13], "horizon_color": [0.95, 0.3, 0.45],
            "ground_color": [0.08, 0.03, 0.2], "horizon_blend": 0.35, "sun_size": 0.0, "sun_glow": 0.0},
    "Look": {"contrast": 1.08, "saturation": 1.15, "warmth": 0.02, "vignette": 0.18, "bloom": 0.9,
             "fog": 0.4, "fog_start": 70.0, "fog_end": 300.0},
    "BakedLighting": {"texels_per_meter": TEXELS, "ao_strength": 0.6, "sun_angle": 3.0}}})
dump(main, scene_path)
maze_path = os.path.join(SCENES, "main.maze.layer.json")
maze = json.load(open(maze_path))
for e in maze["entities"]:
    if e["name"] == "Floor":
        e["components"]["Mesh"] = {"mesh": "plane", "material": "materials/retro/ground.material.json"}
        e["components"]["Static"] = {"lightmap_scale": 0.2}
dump(maze, maze_path)
print(f"{len(chunks)} merged models ({total} triangles), {pillars} pillars")
