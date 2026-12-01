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
| Location | One pyramid labyrinth, about 81 x 81 m with an irregular outline and small height changes (a raised gallery, a sunken hall), handcrafted with `tools/maze_layout.py` ([maze.md](maze.md), approved by Vlad Nov 30 2026 as draft 3). Same layout and artifact spots every run, so learning the map pays off. |
| Rails | T and X junctions, main routes and branches, 12 **dead ends** (engine request #15, done: robots turn around at the end): the entrance, the two exits and nine pedestals. Every turn is a 5 m curve (no sharp turns). Every node is reachable from the entrance. |
| Start | The player starts on the entrance spot, facing into the maze. |
| Exits | Two exits, open from the start, at opposite edges. Reaching one ends the run as **Escaped**, with or without an artifact. |
| Artifacts | Only at the end of dead ends, on pedestals: five real ones and four **fakes** (revealed as fakes when you stop on them), visible in the world with a rarity glow, never marked on the HUD. |
| Taking one | Stop on the artifact's node: a **Take** button shows its name and rarity. Driving past takes nothing. One is carried at a time; parked at another real one, **Swap** leaves the carried one there and takes the other, and the swapped places stay for later runs (Vlad, Dec 1 2026). The carried artifact shows only in the HUD. |
| Resources | None in 0.1: the coins are gone from the maze (Vlad, Dec 1 2026). The artifact is the only prize. |
| Caught | **Lost**: the carried artifact and the run's resources are gone. The saved collection is never touched. |
| Enemies | AI hunters only. Expedition 1 "First Discovery": Blinky alone, slow. Expedition 2 "Lost Treasure": all four hunters. Hunters never turn back, except at a dead end, where the only way is back. |
| Collection | Recovered artifacts are kept forever (saved across launches once engine request #6 lands). |
| Unlocks | Points per rarity: Common 1, Uncommon 2, Rare 4, Legendary 8. "Location 2" unlocks at 4 points. |
| Length | 2 to 4 minutes per expedition. |
| Not in 0.1 | Multiplayer, player-controlled enemies, upgrades, headquarters, more locations. |

## Expeditions

Milestone E4. Each expedition is data in the scene: an entity with an `Expedition` component in
the layer `expeditions` (`schemas/coin_rush.schema`, read by `load_expeditions` in
`code/core/expeditions.hpp`). Change the numbers in the editor's Inspector (select "Expedition 1"
or "Expedition 2"); the start screen lists them by `order`.

| | First Discovery | Lost Treasure |
|---|---|---|
| Hunters (release order) | Blinky | Blinky, Pinky, Inky, Clyde |
| Speed (share of the player's top speed) | 0.5 | 0.6 |
| First release after the countdown | 3 s | 1 s |
| Next releases | | 2 s apart |
| Scatter to its corner first | none | none |
| Cunning (share of the time hunters play their roles) | 0.5 | 1 |

Hunters not in the expedition stay parked and held at home for the whole run: no badge, and a
touch from one doesn't catch. They are still drawn there until the engine can switch a robot
off (engine request #16, [robots-on-off.md](engine-requests/robots-on-off.md)). The brains are
the same in both ([hunters.md](hunters.md)): real routes along the rails, chaser / ambusher /
cutter / guard roles, never turning back except at the end of a dead end (so a hunter that
follows you into a dead end traps you there). `coin_rush_test` plays both: only the listed
hunters leave home, none stands still once out, Lost Treasure catches a player waiting at the
start (about 20 s), and in First Discovery Blinky follows a player waiting in the vase's dead
end and catches them there (about 40 s).

## Collection

Milestone E5 (`code/core/collection.hpp`, screens in `content/ui/screens.tsx`):

- Escaping with a real artifact adds it once; being caught never removes anything.
- Points: the collected artifacts' rarity points (Common 1, Uncommon 2, Rare 4, Legendary 8),
  so 1 + 1 + 2 + 4 + 8 = 16 at most. **Location 2** unlocks at `kLocation2Points` = 4.
- The **expedition select** (the start screen): Egyptian Pyramid with its expeditions, the
  Location 2 card (locked: "4 points to unlock · you have N" with a progress bar; unlocked:
  "Coming soon!" on a tap), and the Collection button.
- The **collection screen**: the five artifacts in rings of their rarity colour; missing ones
  as dark silhouettes named "???"; points per artifact; how far Location 2 is.
- Saved as text (`Collection::to_text`, "vase mask") once the engine has save data (request #6,
  [save-data.md](engine-requests/save-data.md)); until then it lasts while the app runs.

## Artifacts

| Slot | Artifact | Rarity | Points | Where |
|---|---|---|---|---|
| 1 | Ancient Vase | Common | 1 | Short dead end just inside the entrance (32 m from it) |
| 2 | Golden Scarab | Common | 1 | Dead end in the middle (86 m) |
| 3 | Golden Mask | Uncommon | 2 | East branch (184 m, 76 m to an exit) |
| 4 | Pharaoh's Crown | Rare | 4 | North-east, off the raised gallery (194 m) |
| 5 | Anubis Relic | Legendary | 8 | Deepest dead end, north, next to Pinky's home (220 m) |

Fakes (one per rarity, they glow like the real thing): Common, Uncommon, Rare, Legendary.
Rarity glow: Common white, Uncommon green, Rare blue, Legendary gold. Distances are along the
rails from the entrance.

## Milestones

| # | Milestone | State |
|---|---|---|
| E0 | Lock the rules (this page) | done |
| E1 | Pyramid labyrinth with dead ends, entrance and exits | done: [maze.md](maze.md), with the Egyptian tunnel look rebuilt for curves and ramps ([environment.md](environment.md)); hunters already turn at dead ends |
| E2 | Artifacts: meshes, Take rule, carried artifact, HUD slot | done: [artifacts.md](artifacts.md), pedestals in alcoves at the dead ends, rarity glow, fakes revealed on a stop |
| E3 | Escape and the expedition run, results screen | done: [run-flow.md](run-flow.md): exits (with an artifact = escape at once, empty-handed = Leave panel), Lost when caught, results (artifact, New!, time, collection), coins removed |
| E4 | Enemies per expedition (1 or 4 hunters, dead-end brains) | done: "Expeditions" below, `code/core/expeditions.hpp`, start screen cards; idle hunters stay held at home until engine request #16 |
| E5 | Collection, saving, expedition select, Location 2 unlock | done in game code: "Collection" below, `code/core/collection.hpp`, expedition select + collection screen; saving across launches and pausing in the background wait for engine request #6 |
| E6 | Playtest and tune on a phone | in progress: Android works (engine #14 done); run log on the results (distance, dead ends entered, fakes found); first playtest fixes (Dec 1 2026): corners curved, Swap with places kept, carried artifact not shown on the robot; hunters rebuilt (real routes, chaser / ambusher / cutter / guard, cunning per expedition, no scatter) |

## Success questions (from the design doc)

1. Is exploring the labyrinth enjoyable?
2. Does choosing one artifact create meaningful decisions?
3. Do players willingly replay the same location?
4. Does learning the map improve later runs?
5. Do dead ends create interesting opportunities?
6. Does escaping with an artifact feel rewarding?
7. Do the enemies create tension rather than frustration?
