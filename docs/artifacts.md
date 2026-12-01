# Artifacts

Milestone E2 of [expedition.md](expedition.md): the five artifacts and four fakes on their
pedestals, the Take rule, the carried artifact and its HUD slot.

## The table

| Item (`MazeSpot.item`) | Name | Rarity | Points | Glow |
|---|---|---|---|---|
| `vase` | Ancient Vase | Common | 1 | white |
| `scarab` | Golden Scarab | Common | 1 | white |
| `mask` | Golden Mask | Uncommon | 2 | green |
| `crown` | Pharaoh's Crown | Rare | 4 | blue |
| `anubis` | Anubis Relic | Legendary | 8 | gold |
| `fake_<rarity>` | looks like the scarab / mask / crown / Anubis | its rarity | 0 | its rarity's |

Code: `code/core/artifacts.hpp` (`artifacts()`, `item_info`, `rarity_points`,
`rarity_color`). Where each one is: [maze.md](maze.md) and `BRANCHES` in
`tools/maze_layout.py`.

## Rules (`Pedestals`, `code/core/artifacts.hpp`)

- **Stop** on a pedestal's node (parked: the robot stops at a dead end when nothing is queued).
  Driving past or turning at the end does nothing.
- A **real** artifact still on its pedestal shows the **Take** panel (name, rarity, TAKE
  button; key T on desktop). Take: the artifact leaves the pedestal (it is not shown over the
  robot: Vlad, Dec 1 2026), the pedestal's glow goes out, the HUD slot at the top shows it in a
  ring of its rarity colour.
- **Swap** (Vlad's playtest, Dec 1 2026): carrying one, parked at another real artifact, the
  panel says "Leave your ... here" with a **SWAP** button (request `swap`, key T): the carried
  artifact goes onto that pedestal (glowing) and you carry the other one. One is carried at a
  time.
- **The places stick**: the next run (and the next expedition) starts with every artifact
  where the last run left it; the pedestal the run's first artifact came from gets the one
  carried at the end, escaped or caught. Without a swap nothing moves. Kept in `g_layout`
  (`coin_rush.cpp`) while the app runs, saved with the collection once engine request #6 lands.
- A **fake** is revealed the first time you stop on it: it turns dull grey, stops turning, its
  glow goes out and "A FAKE! Just a copy of the ..." shows for 2.5 s. It can't be taken.
- Play Again puts every artifact on its pedestal (fakes unrevealed, nothing carried). Escaping with it adds it to the collection, being caught loses it
  ([run-flow.md](run-flow.md) "Escape and loss").
- Take plays the "blip" sound (`content/fx/coin_pickup.fx.json`, `content/sounds/coin.wav`,
  made by `tools/coin_sound.py`; once the coins' pickup sound, kept for Take).

The `run` UI model (`content/ui/main.tsx`) carries `offer`, `offer_rarity`, `swap`,
`carried`, `carried_rarity`, `carried_icon` and `fake`; the requests are `take` and `swap`. The HUD parts
are `ArtifactSlot` and `TakePanel` in `content/ui/hud.tsx`.

## The look (`tools/artifacts.py`)

- **Models** (`content/models/artifacts/<id>.glb`): low-poly from boxes and turned shapes,
  0.3-0.65 m, drawn 1.35x on the pedestal; a swapped one moves to its new pedestal's spot. They are `unlit`
  (`materials/artifact.material.json`) with the light painted into the vertex colours (from
  above and in front), because they move and the dark tunnels give moving things little light;
  a revealed fake swaps in `materials/artifact_fake.material.json` (dull grey).
- **Pedestals** (`models/artifacts/pedestals.glb`, entity "Artifact Pedestals", Static, baked):
  stepped sandstone plinths with a gold band, 1.1 m high. Each pedestal dead end runs on into
  an alcove (`PEDESTAL_RUN` 3.2 m past the node in `tools/maze_layout.py`); the pedestal stands
  `PEDESTAL_AT` 2.3 m past the node, behind the buffer stop, so the robot parks right in front
  of it.
- **Glow**: "Artifact Glow <item>", a `LightShaft` turned upside down so it rises from the
  pedestal top (3.6 m, fading up) in the rarity colour. It shows down the corridor, through
  the fog, before you see the artifact.
- **HUD icons**: `content/ui/icons/artifact_<id>.png` (128 px), drawn by the same tool from the
  models.

Entities ("Artifact <item>", "Artifact Glow <item>", "Artifact Pedestals") are in the scene
layer `artifacts`, ids `e_a2710...`; the game finds them by name.

## Change it

From the engine root, after `tools/maze_layout.py` and `tools/environment.py`:

```
python3 games/coin-rush/tools/artifacts.py games/coin-rush /tmp/art
build/linux/bin/Debug/rt apply games/coin-rush/content/scenes/main.scene.json /tmp/art/scene.json
build/linux/bin/Debug/rt validate games/coin-rush
```

Then bake again (the pedestals are Static).
