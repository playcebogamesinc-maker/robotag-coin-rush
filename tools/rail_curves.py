"""The rails of a .rails.json as the engine bakes them (modules/rails/core/rail_bake.cpp
`bake_edge`, rail_graph.cpp `port_direction`): Béziers through the node ports and the knots
(auto-smooth or rotated), sampled finely, with a rotation-minimizing up pinned at the nodes.
The Python tools use it to put coins, the track deck and pillars exactly where the engine draws
the rails. Roll keys are ignored (Coin Rush has none).

    from rail_curves import load_rails
    for curve in load_rails(path).values():
        p, tangent, up = curve.at(curve.length / 2)
"""
import json, math

import numpy as np


def euler_basis(r):
    """Columns = local x, y, z axes after rotating Y, then X, then Z (degrees), like glm."""
    y, x, z = (math.radians(v) for v in (r[1], r[0], r[2]))
    ry = np.array([[math.cos(y), 0, math.sin(y)], [0, 1, 0], [-math.sin(y), 0, math.cos(y)]])
    rx = np.array([[1, 0, 0], [0, math.cos(x), -math.sin(x)], [0, math.sin(x), math.cos(x)]])
    rz = np.array([[math.cos(z), -math.sin(z), 0], [math.sin(z), math.cos(z), 0], [0, 0, 1]])
    return ry @ rx @ rz


def normalize(v, fallback):
    n = np.linalg.norm(v)
    return v / n if n > 1e-6 else fallback


def perpendicular(v, t):
    p = v - np.dot(v, t) * t
    if np.linalg.norm(p) < 1e-4:
        axis = np.array([0.0, 1, 0]) if abs(t[1]) < 0.9 else np.array([1.0, 0, 0])
        p = axis - np.dot(axis, t) * t
    return p / np.linalg.norm(p)


def rotate_around(v, axis, a):
    return v * math.cos(a) + np.cross(axis, v) * math.sin(a) + axis * np.dot(axis, v) * (1 - math.cos(a))


def port_direction(node, port):
    a = math.radians(node["ports"][port])
    local = np.array([-math.sin(a), 0.0, -math.cos(a)])
    return normalize(euler_basis(node.get("rotation", [0, 0, 0])) @ local, local)


class Curve:
    """One baked rail: fine samples of position, unit tangent, up and distance."""

    def __init__(self, edge, a, b):
        self.id = edge["id"]
        self.edge = edge
        p, ups, t = [np.array(a["position"], float)], [euler_basis(a.get("rotation", [0, 0, 0]))[:, 1]], []
        knots = edge.get("knots", [])
        for k in knots:
            pos = k["position"] if isinstance(k, dict) else k
            p.append(np.array(pos, float))
            rot = k.get("rotation") if isinstance(k, dict) else None
            ups.append(euler_basis(rot)[:, 1] if rot is not None else None)
        p.append(np.array(b["position"], float))
        ups.append(euler_basis(b.get("rotation", [0, 0, 0]))[:, 1])
        n = len(p)
        t = [None] * n
        t[0] = port_direction(a, edge["from"][1])
        t[-1] = -port_direction(b, edge["to"][1])
        for i in range(1, n - 1):
            k = knots[i - 1]
            rot = k.get("rotation") if isinstance(k, dict) else None
            if rot is not None:
                t[i] = euler_basis(rot) @ np.array([0.0, 0, -1])
            else:
                t[i] = normalize(p[i + 1] - p[i - 1], normalize(p[i + 1] - p[i], t[0]))
        pos, tan, s = [p[0]], [t[0]], [0.0]
        point_sample = [0] * n
        for i in range(n - 1):
            chord = np.linalg.norm(p[i + 1] - p[i])
            point_sample[i + 1] = point_sample[i]
            if chord < 1e-5:
                continue
            b0, b1 = p[i], p[i] + t[i] * chord / 3
            b2, b3 = p[i + 1] - t[i + 1] * chord / 3, p[i + 1]
            steps = min(max(int(chord * 16), 16), 512)
            for k in range(1, steps + 1):
                u = k / steps
                v = 1 - u
                q = v * v * v * b0 + 3 * v * v * u * b1 + 3 * v * u * u * b2 + u * u * u * b3
                d = 3 * v * v * (b1 - b0) + 6 * v * u * (b2 - b1) + 3 * u * u * (b3 - b2)
                tan.append(normalize(d, normalize(q - pos[-1], t[i])))
                s.append(s[-1] + float(np.linalg.norm(q - pos[-1])))
                pos.append(q)
            point_sample[i + 1] = len(pos) - 1
        up = [None] * len(pos)
        up[0] = perpendicular(ups[0], tan[0])
        start = 0
        for pi in range(1, n):
            if ups[pi] is None:
                continue
            end = point_sample[pi]
            for i in range(start, end):  # Double reflection (Wang et al. 2008).
                v1 = pos[i + 1] - pos[i]
                c1 = np.dot(v1, v1)
                r, tl = up[i].copy(), tan[i].copy()
                if c1 > 1e-12:
                    r -= (2 / c1) * np.dot(v1, r) * v1
                    tl -= (2 / c1) * np.dot(v1, tl) * v1
                v2 = tan[i + 1] - tl
                c2 = np.dot(v2, v2)
                if c2 > 1e-12:
                    r -= (2 / c2) * np.dot(v2, r) * v2
                up[i + 1] = perpendicular(r, tan[i + 1])
            if end > start:
                tt = tan[end]
                want = perpendicular(ups[pi], tt)
                mismatch = math.atan2(np.dot(np.cross(up[end], want), tt), np.dot(up[end], want))
                s0, span = s[start], s[end] - s[start]
                for i in range(start + 1, end + 1):
                    f = (s[i] - s0) / span if span > 1e-6 else 1.0
                    up[i] = perpendicular(rotate_around(up[i], tan[i], mismatch * f), tan[i])
            start = end
        self.pos, self.tan, self.up = np.array(pos), np.array(tan), np.array(up)
        self.s = np.array(s)
        self.length = float(s[-1])

    def at(self, s):
        """Position, tangent, up at s metres along (linear between fine samples)."""
        s = min(max(s, 0.0), self.length)
        i = int(np.clip(np.searchsorted(self.s, s) - 1, 0, len(self.s) - 2))
        span = self.s[i + 1] - self.s[i]
        f = (s - self.s[i]) / span if span > 1e-9 else 0.0
        p = self.pos[i] + (self.pos[i + 1] - self.pos[i]) * f
        t = normalize(self.tan[i] + (self.tan[i + 1] - self.tan[i]) * f, self.tan[i])
        u = perpendicular(self.up[i] + (self.up[i + 1] - self.up[i]) * f, t)
        return p, t, u

    def sample(self, step):
        """Evenly spaced (s, position, tangent, up), both ends included."""
        count = max(1, int(math.ceil(self.length / step)))
        return [(self.length * k / count, *self.at(self.length * k / count)) for k in range(count + 1)]


def load_rails(path):
    """{edge id: Curve} plus the document as `.doc` on the dict."""
    doc = json.load(open(path))
    nodes = {n["id"]: n for n in doc["nodes"]}
    curves = {e["id"]: Curve(e, nodes[e["from"][0]], nodes[e["to"][0]]) for e in doc["edges"]}
    return curves
