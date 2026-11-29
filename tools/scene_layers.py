#!/usr/bin/env python3
"""Coin Rush's scene organisation (engine M24): layers and prefab instances (docs/scene.md).

Reads the main scene and writes OUT/scene.json: rt commands that
  - add the layers (LAYERS) and move every entity to its layer (layer_of);
  - turn the robots into prefab instances: the player of prefabs/robot.prefab.json, the four
    hunters of prefabs/hunter.prefab.json (ids, names and start nodes kept; each hunter keeps
    its own colours).
A rerun on an organised scene changes nothing. tools/maze_layout.py and tools/environment.py
create their entities straight into these layers.

Usage (from the engine root):
  python3 games/coin-rush/tools/scene_layers.py games/coin-rush/content/scenes/main.scene.json OUT
  build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json OUT/scene.json"""
import json, os, sys

from scene_file import load_scene

# Layer -> what it holds. Entities of no layer (camera, ambient light, Atmosphere) stay in
# the scene file itself.
LAYERS = {
    "maze": "floor, rails, the Wall NN boxes, hunter homes and spawns (tools/maze_layout.py)",
    "scenery": "the Egyptian tunnel meshes (tools/environment.py)",
    "lights": "the 128 baked torch / fire-bowl lamps under Env Lights (tools/environment.py)",
    "robots": "the player and the four hunters (prefab instances)",
}
ROBOT_PREFAB = "prefabs/robot.prefab.json"
HUNTER_PREFAB = "prefabs/hunter.prefab.json"
HUNTERS = ("Blinky", "Pinky", "Inky", "Clyde")


def layer_of(e):
    """The layer an entity belongs in ("" = none), by what it is."""
    c = e.get("components", {})
    name, eid = e["name"], e["id"]
    if "Robot" in c or e.get("prefab") in (ROBOT_PREFAB, HUNTER_PREFAB):
        return "robots"
    if eid == "e_e9a7000b" or e.get("parent") == "e_e9a7000b":
        return "lights"
    if name.startswith("Env "):
        return "scenery"
    if (name.startswith("Wall ") or "MazeSpot" in c or "RailNetwork" in c
            or name == "Floor"):
        return "maze"
    return ""


def main():
    scene_path, out_dir = sys.argv[1], sys.argv[2]
    scene = load_scene(scene_path)
    layer_names = [l["name"] for l in scene.get("layers", [])]
    entities = scene["entities"]
    cmds = [{"cmd": "layer.add", "name": n} for n in LAYERS if n not in layer_names]

    robot = json.load(open(os.path.join(os.path.dirname(scene_path), "..", ROBOT_PREFAB)))
    base = robot["entities"][0]["components"]["Robot"]
    hunter = json.load(open(os.path.join(os.path.dirname(scene_path), "..", HUNTER_PREFAB)))
    hunter_base = {**base, **hunter["entities"][0]["components"]["Robot"]}

    for e in entities:
        c = e.get("components", {})
        if "Robot" in c and not e.get("prefab"):  # A plain robot: make it an instance.
            is_hunter = e["name"] in HUNTERS
            prefab, defaults = ((HUNTER_PREFAB, hunter_base) if is_hunter else (ROBOT_PREFAB, base))
            changes = {k: v for k, v in c["Robot"].items() if defaults.get(k) != v}
            comps = {"Transform": c.get("Transform", {})}
            if changes:
                comps["Robot"] = changes
            cmds.append({"cmd": "entity.delete", "id": e["id"]})
            cmds.append({"cmd": "entity.create", "entity": {
                "id": e["id"], "name": e["name"], "prefab": prefab, "layer": "robots",
                "components": comps}})
            continue
        want = layer_of(e)
        # Children go with their parent (entity.set_layer moves the whole tree).
        if e.get("parent") or e.get("layer", "") == want:
            continue
        cmds.append({"cmd": "entity.set_layer", "id": e["id"], "layer": want})
    json.dump(cmds, open(os.path.join(out_dir, "scene.json"), "w"), indent=1)
    print(f"{len(cmds)} commands")


if __name__ == "__main__":
    main()
