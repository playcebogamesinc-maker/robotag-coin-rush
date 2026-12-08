"""The menu bot's robot model: one tiny triangle 3 m under the robot.

The engine draws a contact shadow (and on Low a blob shadow) under every robot, at the bottom of
its first draw, even when the robot is fully dissolved (engine request #19). With this model as
the menu bot's `Robot.model` that bottom is 3 m under the floor, where the shadow darkens
nothing, and the robot itself is nothing to see. Writes content/robots/menu_bot.gltf.

    python tools/menu_bot_model.py
"""

import base64
import json
import os
import struct

DEPTH = -3.0  # Metres under the robot (its wheel bottom on the rail is 0).
SIZE = 0.1  # Over the engine's 2 cm "scaled down by mistake?" art check.

positions = [(0.0, DEPTH, 0.0), (SIZE, DEPTH, 0.0), (0.0, DEPTH, -SIZE)]
normals = [(0.0, 1.0, 0.0)] * 3
indices = [0, 1, 2]

data = b"".join(struct.pack("<3f", *p) for p in positions)
data += b"".join(struct.pack("<3f", *n) for n in normals)
index_offset = len(data)
data += struct.pack("<3H", *indices) + b"\0\0"

gltf = {
    "asset": {"version": "2.0", "generator": "coin_rush tools/menu_bot_model.py"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": [{"name": "root", "mesh": 0}],
    "materials": [{"name": "body"}],
    "meshes": [{"name": "nothing", "primitives": [{
        "attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2, "material": 0}]}],
    "buffers": [{"byteLength": len(data),
                 "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode()}],
    "bufferViews": [
        {"buffer": 0, "byteOffset": 0, "byteLength": 36, "target": 34962},
        {"buffer": 0, "byteOffset": 36, "byteLength": 36, "target": 34962},
        {"buffer": 0, "byteOffset": index_offset, "byteLength": 6, "target": 34963},
    ],
    "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
         "min": [0.0, DEPTH, -SIZE], "max": [SIZE, DEPTH, 0.0]},
        {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3"},
        {"bufferView": 2, "componentType": 5123, "count": 3, "type": "SCALAR"},
    ],
}

out = os.path.join(os.path.dirname(__file__), "..", "content", "robots", "menu_bot.gltf")
with open(out, "w", newline="\n") as f:
    json.dump(gltf, f, indent=2)
    f.write("\n")
print("wrote", os.path.normpath(out))
