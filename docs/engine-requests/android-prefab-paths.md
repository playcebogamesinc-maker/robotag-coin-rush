# Engine request #14: prefab instances fail to load in the Android player

**Found:** Nov 30 2026, first Android build of Coin Rush. Desktop editor, Play and `rt` all work.

**What happens:** the APK starts and stops at once with

```
scenes/main.scene.json: entities[31].prefab: scenes/prefabs/torch_light.prefab.json: cannot open file
```

The game data is correct: `content/scenes/main.lights.layer.json` says
`"prefab": "prefabs/torch_light.prefab.json"` (content-relative, as the engine docs ask), and
`content/prefabs/torch_light.prefab.json` is in the APK at `prefabs/torch_light.prefab.json`.
Any project with a prefab instance in its start scene hits this, including
`samples/sandbox` (`sandbox.scene.json` has one), so it is a general engine bug, not a Coin Rush one.

## Cause (engine commit a7061bf)

1. `player/src/main.cpp` `open_project()` on Android sets `content_root = ""` (the APK's assets
   root) and calls `scene::load_scene("scenes/main.scene.json")`.
2. `engine/scene/scene.cpp` `detail::read_entities()` sees `s.content_root.empty()` and falls back
   to `content_root_for(path)`.
3. `engine/scene/document_io.cpp` `content_root_for()` looks for `/content/` or a leading
   `content/` in the path. The Android path has neither, so it returns the scene's own folder,
   `scenes`.
4. `engine/scene/prefab.cpp` `use_prefab()` then opens `scenes` + `/` + `prefabs/torch_light.prefab.json`.

On desktop the scene path contains `/content/`, so step 3 finds the right root.

## Ask

Let the player tell the scene loader where content lives, so the Android build resolves
content-relative paths (prefabs, and anything else that uses `content_root_for`) against the
assets root. For example:

- `load_scene(path, error, content_root)` (or a field on the scene before reading), with the
  Android player passing its assets root, and `use_prefab()` / nested prefabs using it as-is.
- Note that `""` already means "not set" in `read_entities`, so the assets root needs its own
  value (and `"./prefabs/..."` may not open through Android's asset manager, so join without a
  leading `./`).
- Check the other `content_root_for()` users that can run in the player (sound clips in
  `sound_document.cpp`, prefab documents) for the same problem.

**Done when:** an APK of `samples/sandbox` and of Coin Rush start without the error, and a test
covers loading a scene whose path has no `content/` in it with an explicit content root.

**Game-side workaround:** none that is clean. Moving prefabs to `content/scenes/prefabs/` would
break desktop, and unpacking the 128 lamp instances and the robots back into plain entities would
throw away the prefabs. Coin Rush waits for the engine fix; nothing to change in the game after it.
