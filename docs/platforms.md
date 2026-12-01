# Platform buttons

Replacing the coins (Vlad, Dec 1 2026): pads on the rails the player rolls over to light them
up. When every platform is lit, they all go dark and the next round lights them in a new colour
(yellow first, then green, blue, red, violet, like the coin levels). This file covers the
**look**; the gameplay comes next (it reuses the coin spots, rounds and pickup flow from
`code/core/coins.hpp`).

## Look (option A, chosen Dec 1 2026)

A Clash of Clans TH9 wall laid flat: dark purple stone blocks on both sides of the track, a gold
frame with gold corner spikes, light strips along the track and a glowing plate in the groove the
wheel rolls over. Mockups of the options A / B / C and renders of this model: project files
`coin-rush/platforms/` (`1_options.png`, `4_model_A.png`, `5_model_A_in_game.png`).

`tools/platform.py` writes it all (rerun to change it):

| File | What |
|---|---|
| `models/platform/platform.glb` | stone + gold, ~310 triangles, vertex colours with painted light |
| `models/platform/platform_glow.glb` | the strips and the groove plate, 30 triangles |
| `materials/platform.material.json` | unlit (light is in the vertex colours) |
| `materials/platform_off.material.json` | glow parts while off: dull warm glass |
| `materials/platform_<round>.material.json` | emissive glow: yellow, green, blue, red, violet |
| `fx/platform_<round>.fx.json` | light-up: rising sparks, a ring flash, a short light |
| `prefabs/platform.prefab.json` | the body with the glow as a child (off) |

- Space: origin on the rail's centre line (the groove floor, where the wheel rides), track along
  Z, floor 0.12 m below. 1.56 m across, 1.32 m long, 0.47 m to the spike tips. Only the 5 mm
  plate in the groove and thin gold sills touch the track.
- Unlit with painted light, like the coins: the platforms are spawned by code (not baked), and
  the light painted from above reads the same for every rail direction.
- Draws: all platforms share the two meshes, so the engine instances them (M25): one draw for
  every body, one per glow material in view (off + the round colour).
- Lighting a platform = set the Glow child's material to `platform_<round>` and play
  `fx/platform_<round>.fx.json` at it.
