# Expedition prototype 0.1: the rules

Coin Rush is becoming an archaeological expedition game (Vlad's design doc v0.1, Nov 30 2026):
explore a labyrinth, take **one** artifact, escape with it, and grow a collection that is saved
between runs. This page holds the rules for Prototype 0.1. The old coin chase rules are in
[gameplay.md](gameplay.md) and still describe the game until milestone E3 replaces the run.

Plan with all steps: [Coin Rush: Expedition prototype plan](https://claude.ai/artifact/JuVRunN5Z9Z3FnxhfdcFM5).
The open questions from the design doc have the defaults below; change them here (and in the
plan) when Vlad decides otherwise.

## The loop

Expedition select -> countdown -> explore -> take one artifact (or none) -> reach an exit ->
results -> collection.

## Rules

| Topic | Rule (0.1) |
|---|---|
| Location | One small pyramid labyrinth, about 42 x 42 m, handcrafted with `tools/maze_layout.py`. Same layout and artifact spots every run, so learning the map pays off. |
| Rails | T and X junctions, main routes and optional branches, 5 to 7 **dead ends** (engine request #15, done: robots turn around at the end). Every node is reachable from the entrance. Every dead end holds something on purpose (an artifact, resources, or nothing). |
| Start | The player starts on the entrance spot, facing into the maze. |
| Exits | Two exits, open from the start, at opposite edges. Reaching one ends the run as **Escaped**, with or without an artifact. |
| Artifacts | Five in the level, visible in the world on a pedestal with a rarity glow, never marked on the HUD. |
| Taking one | Stop on the artifact's node: a **Take** button shows its name and rarity. Driving past takes nothing. Once taken it is locked in for the run (no swapping). |
| Resources | The coins stay as the expedition's resource, on the main routes and some branches, banked only when you escape. No levels, no doubling. |
| Caught | **Lost**: the carried artifact and the run's resources are gone. The saved collection is never touched. |
| Enemies | AI hunters only. Expedition 1 "First Discovery": Blinky alone, slow. Expedition 2 "Lost Treasure": all four hunters. Hunters never turn back, except at a dead end, where the only way is back. |
| Collection | Recovered artifacts are kept forever (saved across launches once engine request #6 lands). |
| Unlocks | Points per rarity: Common 1, Uncommon 2, Rare 4, Legendary 8. "Location 2" unlocks at 4 points. |
| Length | 2 to 4 minutes per expedition. |
| Not in 0.1 | Multiplayer, player-controlled enemies, upgrades, headquarters, more locations. |

## Artifacts

| Slot | Artifact | Rarity | Points | Where |
|---|---|---|---|---|
| 1 | Golden Scarab | Common | 1 | On a main route |
| 2 | Ancient Vase | Common | 1 | A short dead end near a main route |
| 3 | Golden Mask | Uncommon | 2 | A longer branch |
| 4 | Pharaoh's Crown | Rare | 4 | A deep dead end, far from the exits |
| 5 | Anubis Relic | Legendary | 8 | The deepest dead end, next to a hunter home |

Rarity glow: Common white, Uncommon green, Rare blue, Legendary gold.

## Milestones

| # | Milestone | State |
|---|---|---|
| E0 | Lock the rules (this page) | done |
| E1 | Pyramid labyrinth with dead ends, entrance and exits | next |
| E2 | Artifacts: meshes, Take rule, carried artifact, HUD slot | |
| E3 | Escape and the expedition run, results screen | |
| E4 | Enemies per expedition (1 or 4 hunters, dead-end brains) | |
| E5 | Collection, saving, expedition select, Location 2 unlock | |
| E6 | Playtest and tune on a phone | |

## Success questions (from the design doc)

1. Is exploring the labyrinth enjoyable?
2. Does choosing one artifact create meaningful decisions?
3. Do players willingly replay the same location?
4. Does learning the map improve later runs?
5. Do dead ends create interesting opportunities?
6. Does escaping with an artifact feel rewarding?
7. Do the enemies create tension rather than frustration?
