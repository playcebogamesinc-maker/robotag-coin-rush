# Engine request #21: animation-only model files are reported as errors

Found Dec 8 2026 (Vlad's editor, Window > Problems).

## What happens

The Problems window lists `robots/anims/olly_actions.glb` as an error in the **Files** area:
"the file has no triangle meshes". The file holds only animations (Olly's `nod` and `shrug`
actions, used by `robots/olly.animgraph.json` as `"robots/anims/olly_actions.glb#nod"`), which the
engine supports: `rt validate` already accepts a model file with no meshes when it has
animations (`tools/rt/src/main.cpp`, `has_anims && error.ends_with("has no triangle meshes")`).
The sandbox's own `robots/anims/olly_actions.glb` shows the same error.

## What we'd like

The Problems window (`tools/editor/src/problems_window.cpp`, the `model::is_model_path` branch)
treats a model file the way `rt validate` does: no meshes but animations = fine (no error, no art
checks on the missing mesh). Probably the same in the Model inspector's checks.

## Until then

Nothing to change in the game: the clips load and play. The error line can be ignored.
