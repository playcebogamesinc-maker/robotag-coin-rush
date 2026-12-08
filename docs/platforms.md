> **Dec 8 2026: replaced by coins again** (the coin race, [coins.md](coins.md)). The platform
> model, materials and effects stay in `content/` for now; the game no longer places them.

# Platform buttons

Replacing the coins (Vlad, Dec 1 2026): pads on the rails the player rolls over to light them
up. When every platform is lit, they all go dark and the next round lights them in a new colour
(yellow first, then green, blue, red, violet, like the coin levels). In the game since Dec 1 2026.

## Gameplay

The platforms took the coins' place and reuse their code (`code/core/coins.hpp`, still named
after coins: one "coin" = one platform spot; `docs/coins.md` for the levels and scoring):

- **Placed in the editor** (Vlad, Dec 1 2026): layer `platforms` (`main.platforms.layer.json`),
  instances of `prefabs/platform.prefab.json` under the "Platforms" group. Move, add or delete
  them freely; the game takes every instance in the scene (in name order) as one spot and only
  changes its Glow's material. `tools/platform_layout.py` lays them out from scratch (it
  replaces the layer): 119 platforms, one every ~2.5 m along each rail, on the track
  (ride height) and turned along it (`CoinSpot::forward`), only on the plain segment: never on a
  junction or its entrance (each end keeps the node's `junction_radius` + 0.5 m clear,
  `kJunctionGap`). Every junction and corner has radius 2 (Dec 1 2026).
- Driving within 1 m of a platform's middle lights it (`kPickupRadius`): its Glow takes the
  level's material (`Level::material`, `platform_<colour>`), `fx/platform_<colour>.fx.json` plays
  (sparks, ring, light flash) with the old pickup sound, and the score goes up by the level's
  points. A lit platform stays lit (it isn't taken away like a coin).
- All lit = the level is cleared: every platform goes dark (`platform_off`), the next level lights
  them in the next colour (yellow, green, blue, red, violet), worth double. Level 5 cleared = win.
- Platforms farther than 30 m from the player aren't drawn (`kCoinDrawDistance`).
- **Their light** (Vlad, Dec 3 2026: lit platforms should light the floor): the prefab's child
  "Light", a real-time PointLight 0.5 m up (range 2.5 m, priority 1), is off (intensity 0, not
  drawn) while the platform is dark or far, and shines at 0.3 in the round's colour
  (`Level::light`) while it is lit. The quality profile draws only the nearest few real-time
  lights (`max_lights`: Low 4, Medium 8, High 16); priority 1 puts the platforms' before the
  ceiling lamps' round lights. `rt validate` warns that the scene has more than 16 real-time
  lights: expected, only the nearest are drawn.

## Look (option A, chosen Dec 1 2026; trimmed to the groove plate the same day)

After the first playtest only the part inside the rails stayed: a dark gold plate in the groove
that the wheel rolls over, with its glowing middle (0.26 x 0.6 m). The stone and gold frame
described below was dropped.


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
  Z, floor 0.12 m below. 1.0 m across, 0.76 m long, 0.29 m to the spike tips (made smaller and
  the faces turned the right way out on Dec 1 2026). Only the 5 mm
  plate in the groove and thin gold sills touch the track.
- Unlit with painted light, like the coins: the platforms are spawned by code (not baked), and
  the light painted from above reads the same for every rail direction.
- Draws: all platforms share the two meshes, so the engine instances them (M25): one draw for
  every body, one per glow material in view (off + the round colour).
- Lighting a platform = set the Glow child's material to `platform_<round>` and play
  `fx/platform_<round>.fx.json` at it.
