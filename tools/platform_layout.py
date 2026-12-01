#!/usr/bin/env python3
"""Places the platform buttons in the editor scene (docs/platforms.md): writes the layer
content/scenes/main.platforms.layer.json with one prefabs/platform.prefab.json instance per spot,
under an empty "Platforms" group. The game finds them there and only changes their glow
(Vlad, Dec 1 2026: placed in the editor, not spawned at runtime). Move, add or delete them in the
editor as you like; rerun this only to start the layout over (it replaces the layer).

Spots: every SPACING metres along each rail, only on the plain segment between the junction
curves (each end keeps the node's junction_radius + JUNCTION_GAP clear), turned along the rail.
The maze's rails are straight node to node (tools/maze_layout.py).

  python3 games/coin-rush/tools/platform_layout.py games/coin-rush"""
import json, math, os, re, sys

SPACING = 2.5        # Metres between platforms (was 6 when spawned: too rare).
JUNCTION_GAP = 0.5   # Half a platform (0.3 m) + a small gap past the junction curves.
PREFAB = "prefabs/platform.prefab.json"
GROUP_ID = "e_c0160000"
SCENE_ID = "s_c014a001"
LAYER = "platforms"


def spots(rails):
    nodes = {n["id"]: n for n in rails["nodes"]}
    out = []
    for e in rails["edges"]:
        a, b = nodes[e["from"][0]], nodes[e["to"][0]]
        pa, pb = a["position"], b["position"]
        d = [pb[i] - pa[i] for i in range(3)]
        length = math.sqrt(sum(v * v for v in d))
        start = a.get("junction_radius", 4.0) + JUNCTION_GAP
        usable = length - start - (b.get("junction_radius", 4.0) + JUNCTION_GAP)
        if usable <= 0:
            continue
        count = max(1, round(usable / SPACING))
        gap = usable / count
        yaw = math.degrees(math.atan2(-d[0], -d[2])) % 180.0   # The model is symmetric.
        for i in range(count):
            t = (start + (i + 0.5) * gap) / length
            out.append(([round(pa[k] + d[k] * t, 3) for k in range(3)], round(yaw, 1)))
    return out


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    scenes = os.path.join(root, "content", "scenes")
    rails = json.load(open(os.path.join(scenes, "main.rails.json")))
    entities = [{"id": GROUP_ID, "name": "Platforms", "components": {}}]
    for i, (pos, yaw) in enumerate(spots(rails)):
        t = {"position": pos}
        if yaw:
            t["rotation"] = [0.0, yaw, 0.0]
        entities.append({"id": f"e_c016{i + 0x100:04x}", "name": f"Platform {i + 1:03d}",
                         "parent": GROUP_ID, "prefab": PREFAB, "components": {"Transform": t}})
    layer = {"type": "layer", "version": 1, "scene": SCENE_ID, "entities": entities}
    text = json.dumps(layer, indent=2)
    # Number lists on one line, like the engine writes them.
    text = re.sub(r"\[\s+([-0-9.,\s]+?)\s+\]",
                  lambda m: "[" + ", ".join(v.strip() for v in m.group(1).split(",")) + "]", text)
    with open(os.path.join(scenes, f"main.{LAYER}.layer.json"), "w") as f:
        f.write(text + "\n")
    # The scene lists its layers (edited as text: the rest of the file stays as the engine wrote it).
    scene_path = os.path.join(scenes, "main.scene.json")
    text = open(scene_path).read()
    if f'"name": "{LAYER}"' not in text:
        anchor = '      "name": "robots"\n    }'
        assert anchor in text, "main.scene.json: the robots layer entry moved"
        text = text.replace(anchor, anchor + ',\n    {\n      "name": "' + LAYER + '"\n    }', 1)
        with open(scene_path, "w") as f:
            f.write(text)
    print(f"{len(entities) - 1} platforms in main.{LAYER}.layer.json")


if __name__ == "__main__":
    main()
