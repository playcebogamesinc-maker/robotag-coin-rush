"""Reads a scene with its layer files (engine M24: <scene>.<layer>.layer.json next to it) as
one entity list, the way the engine loads it: every entity gets "layer" ("" = the scene file
itself). Prefab instances stay one entity (their root), as saved."""
import json, os


def load_scene(scene_path):
    scene = json.load(open(scene_path))
    for e in scene["entities"]:
        e["layer"] = ""
    folder = os.path.dirname(scene_path)
    stem = os.path.basename(scene_path)[: -len(".scene.json")]
    for layer in scene.get("layers", []):
        path = os.path.join(folder, f"{stem}.{layer['name']}.layer.json")
        if not os.path.exists(path):
            continue
        for e in json.load(open(path))["entities"]:
            e["layer"] = layer["name"]
            scene["entities"].append(e)
    return scene
