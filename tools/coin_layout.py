#!/usr/bin/env python3
"""Places the coins of the race in the editor scene (docs/coins.md, docs/gameplay.md): writes the
layer content/scenes/main.coins.layer.json with one prefabs/coin.prefab.json instance per spot,
under an empty "Coins" group, and lists the layer in main.scene.json (in place of the old
"platforms" layer, Vlad Dec 8 2026: coins are back). The game finds them there and hides the
taken ones. Move, add or delete them in the editor as you like; keep the count odd so a race
can't end in a draw. Rerun this only to start the layout over (it replaces the layer).

Spots: every SPACING metres along each rail, only on the plain segment between the junction
curves (each end keeps the node's junction_radius + JUNCTION_GAP clear), HEIGHT over the track
(along the rail's up), turned along the rail. The rails are curves (tools/track_layout.py): the
spots follow them as the engine bakes them (tools/rail_curves.py).

  python3 games/coin-rush/tools/coin_layout.py games/coin-rush"""
import json, math, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rail_curves import load_rails  # noqa: E402

SPACING = 2.5        # Metres between coins.
JUNCTION_GAP = 0.5   # A coin's half width + a small gap past the junction curves.
HEIGHT = 0.5         # Coins hover this far over the track (code/core/coins.hpp kCoinHeight).
PREFAB = "prefabs/coin.prefab.json"
GROUP_ID = "e_c0170000"
SCENE_ID = "s_c014a001"
LAYER = "coins"
OLD_LAYER = "platforms"


def spots(rails_path, rails):
    nodes = {n["id"]: n for n in rails["nodes"]}
    out = []
    for e in rails["edges"]:
        curve = CURVES(rails_path)[e["id"]]
        a, b = nodes[e["from"][0]], nodes[e["to"][0]]
        length = curve.length
        start = a.get("junction_radius", 4.0) + JUNCTION_GAP
        usable = length - start - (b.get("junction_radius", 4.0) + JUNCTION_GAP)
        if usable <= 0:
            continue
        count = max(1, round(usable / SPACING))
        gap = usable / count
        for i in range(count):
            p, t, up = curve.at(start + (i + 0.5) * gap)
            yaw = math.degrees(math.atan2(-t[0], -t[2])) % 180.0   # The model is symmetric.
            out.append(([round(float(v), 3) for v in p + up * HEIGHT], round(yaw, 1), e["id"]))
    if len(out) % 2 == 0:  # Odd, so a race can't end in a draw: one fewer on the longest rail.
        longest = max(rails["edges"], key=lambda e: CURVES(rails_path)[e["id"]].length)["id"]
        mine = [i for i, o in enumerate(out) if o[2] == longest]
        del out[mine[len(mine) // 2]]
    return [(p, yaw) for p, yaw, _ in out]


_curves = {}


def CURVES(path):
    if path not in _curves:
        _curves[path] = load_rails(path)
    return _curves[path]


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    scenes = os.path.join(root, "content", "scenes")
    rails_path = os.path.join(scenes, "main.rails.json")
    rails = json.load(open(rails_path))
    entities = [{"id": GROUP_ID, "name": "Coins", "components": {}}]
    for i, (pos, yaw) in enumerate(spots(rails_path, rails)):
        t = {"position": pos}
        if yaw:  # The coin's face across the rail (it spins anyway).
            t["rotation"] = [0.0, yaw, 0.0]
        entities.append({"id": f"e_c017{i + 0x100:04x}", "name": f"Coin {i + 1:03d}",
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
    old = os.path.join(scenes, f"main.{OLD_LAYER}.layer.json")
    if os.path.exists(old):
        os.remove(old)
    text = text.replace(f'      "name": "{OLD_LAYER}"', f'      "name": "{LAYER}"')
    if f'"name": "{LAYER}"' not in text:
        anchor = '      "name": "robots"\n    }'
        assert anchor in text, "main.scene.json: the robots layer entry moved"
        text = text.replace(anchor, anchor + ',\n    {\n      "name": "' + LAYER + '"\n    }', 1)
    with open(scene_path, "w") as f:
        f.write(text)
    print(f"{len(entities) - 1} coins in main.{LAYER}.layer.json")


if __name__ == "__main__":
    main()
