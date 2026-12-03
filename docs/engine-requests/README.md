# Engine requests

What Coin Rush needs from the engine that it doesn't have yet. Vlad builds these in the engine
project; this repo never changes the engine.

| # | Request | State |
|---|---|---|
| 1 | Game projects with their own code ([doc](https://claude.ai/artifact/BgjCQhwcuv5mG6Ft4dgL1D)) | done: engine M18 |
| 2 | Skills for game projects ([doc](https://claude.ai/artifact/A6WEKxUtrB28FsrL6pkvMd)) | done: `engine-api-for-games`, `write-game-code` |
| 3 | Robot steering for AI (exit choice, speed, never stop / never reverse), and placing a robot on a node from game code (random player spawn at run start, respawn on Play Again) | done (engine #62, Nov 26 2026): `set_driver`, `set_top_speed`, `set_held`, `place_robot` ([doc](hunters.md)) |
| 4 | Contact rules (hunters pass through each other, a catch is an event, not a bounce) | done (engine #62, Nov 26 2026): `Robot.contact_group`, `Robot.bounce` |
| 5 | Game flow: pause, restart, scene switching | pause and restart done in game code (milestone 5); still wanted: "app went to the background" so the game can pause ([doc](save-data.md), part B); scene switching not needed yet |
| 6 | Save data (best score across app launches) | requested Nov 27 2026 ([doc](save-data.md)); until then the best score lasts while the app runs |
| 7 | Map drawing in the UI (lines / paths, or a top-down view) | not needed: the map was dropped for hunter markers ([markers.md](../markers.md)), pre-rotated images stand in for rotating UI elements |
| 8 | Hub: a GitHub token per repo (engine, each game), falling back to one shared token | wanted by Vlad (Nov 26 2026), not blocking |
| 9 | Hub's game CI template (`tools/hub/templates/game-build.yml`): build from a short path; a game runner's work folder overflows Windows' 260-character paths (Coin Rush works around it with `subst R:`) | found Nov 26 2026, Coin Rush has the workaround |
| 10 | Distance fog on `Look` (far corridors fade into darkness), plus out-of-step torch flicker (nice to have) | fog done (engine M20, `Look.fog*`; used by `tools/environment.py` since Nov 28 2026); flicker still open ([doc](fog.md)) |
| 11 | Grooved rail profile: raised lips with a wheel groove, cut open at T / X / corner junctions so the groove stays continuous (general rails-module feature) | done (engine #81, Nov 28 2026): `RailNetwork.profile` "grooved"; Coin Rush uses it ([doc](rail-profile.md), [environment.md](../environment.md)) |
| 12 | Performance: the Hub builds Release instead of Debug (the editor's fps is CPU-bound in Debug), frustum culling of draws, fewer triangles in grooved rails (170k of the level's 204k), CPU / GPU frame timing on screen | culling (B) and frame timing (D) done (engine, Nov 29 2026) and used; Release Hub build (A), rail triangles (C) and `rt perf` from the follow camera (E) still open ([doc](performance.md)) |
| 13 | Crash reports: add `coin_rush` to the crash relay's `REPOS` map (`tools/crash_relay/wrangler.toml`, one line + redeploy) so Coin Rush crashes open issues in this repo, not the engine's | requested Nov 29 2026; until then they land in the engine repo, titled `[crash] coin_rush: ...` |
| 14 | Android player: prefab instances fail to load (`scenes/prefabs/...: cannot open file`) because the scene loader guesses the content root from the scene path, which has no `content/` in the APK | done (engine, Nov 30 2026: prefab paths resolve against the player's content root) ([doc](android-prefab-paths.md)) |
| 15 | Dead ends in the rail system: a "turn around at the end" premove (Up / Left / Right at a dead end, also for game drivers and autopilot), robots stop clear of the buffer stop, a visible turnaround, dead-end helpers for game code, `rail-layout` allows dead ends | done (engine #125, Nov 30 2026): "turn at end" premove, `RailNetwork.dead_end_run`, 0.3 s body turn, `rails::is_dead_end` / `dead_end_nodes`, `RailMap::dead_end` / `no_exit`, `rt validate` lists `dead_ends` ([doc](dead-ends.md)) |
| 17 | Performance, general: the UI model hand-off inside a perf zone (A), skip drawing what fog hides completely (B), `rt` perf runs with a request body and the play camera (C, = #12 E), instancing parts whose materials differ only in colour (D) | requested Dec 1 2026 ([doc](perf-measure-and-draws.md)); from the optimization plan (`docs/perf-plan.md` P5) |
| 18 | Baked light groups whose colour game code can change while running (tint per group, optional fade): the ceiling lamps follow the round colour | requested Dec 1 2026 ([doc](tinted-baked-lights.md)); until then the lamps are baked white and only the ceiling strips change colour |
| 19 | Hiding a robot: a fully dissolved (or "hidden") robot leaves no contact / blob shadow and plays no robot sounds or effects | requested Dec 3 2026 ([doc](hidden-robots.md)); the menu hides the robots with `MaterialEffect.dissolve` 1, only a faint floor patch stays |
