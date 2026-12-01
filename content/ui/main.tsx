// Coin Rush's game UI, from the game code's "run" model (code/core/coin_rush.cpp) and back to
// it with requests ("play" {expedition: N}, "pause", "resume", "menu", "take", "escape"). The expedition run
// (docs/run-flow.md, docs/expedition.md): expedition select (two expeditions, the locked
// Location 2, the collection screen) -> 3-2-1 countdown -> exploring (HUD: the
// carried artifact, pause button, next turn; Take / A fake! / Leave panels) <-> pause menu ->
// results (Escaped! / Lost!, the artifact, time, Play Again, Menu). Hunter badges show where the
// hunters are: on the screen edges when off screen, over the robots when on screen (markers.tsx,
// docs/markers.md). No coins since E3. Built by `rt ui build games/coin-rush` (the editor
// rebuilds it on save). Skill: add-ui-screen.
import { mount, FpsCounter, WorldViews, useModel, Show } from "@robotag/ui";
import { Hud } from "./hud";
import { HunterTag } from "./markers";
import { CollectionScreen, Countdown, PauseMenu, Results, StartScreen } from "./screens";

declare module "@robotag/ui" {
    interface Models {
        run: {
            outcome: "" | "escaped" | "lost"; // How the run ended ("" while it's on).
            time: number; // Seconds explored this run.
            // The run log (E6): metres driven, dead ends entered (of the total; not the entrance
            // or exits), fakes found.
            distance: number;
            dead_ends: number;
            dead_ends_total: number;
            fakes_found: number;
            collection: number; // Artifacts recovered so far (kept while the app runs until engine request #6).
            points: number; // Their rarity points (Common 1, Uncommon 2, Rare 4, Legendary 8).
            unlock_points: number; // Points that unlock Location 2.
            location2: boolean; // Location 2 unlocked.
            // The artifact table, Common to Legendary, with what is in the collection.
            artifacts: { id: string; name: string; rarity: "common" | "uncommon" | "rare" | "legendary"; points: number; owned: boolean }[];
            new_artifact: boolean; // Escaped with an artifact not in the collection before.
            exit_offer: boolean; // Parked at an exit empty-handed: the Leave panel.
            caught: boolean; // A hunter touched the player: Lost!
            caught_by: string;
            hunters: number; // Hunters running in this expedition.
            expedition: number; // The one playing / last played: 1 = first of `expeditions`.
            // The location's expeditions (code/core/expeditions.hpp), for the start screen.
            expeditions: { title: string; subtitle: string; hunters: number }[];
            phase: "menu" | "countdown" | "playing" | "paused" | "over";
            countdown: number; // 3, 2, 1 in the countdown, else 0.
            plan: "" | "up" | "left" | "right" | "down"; // The queued premove.
            spawn: string; // The node this run started on.
            // The artifacts (docs/artifacts.md): parked at one, the Take button offers it.
            offer: string; // Its name, "" = nothing to take here.
            offer_rarity: "" | "common" | "uncommon" | "rare" | "legendary";
            swap: boolean; // The offer is a swap: one is carried (request "swap").
            carried: string; // The carried artifact's name, "" = none.
            carried_rarity: "" | "common" | "uncommon" | "rare" | "legendary";
            carried_icon: string; // content/ui/icons/artifact_<carried_icon>.png
            fake: string; // "A fake!": the artifact it imitated, "" = no notice.
        };
    }
}

// Badges over the hunters on screen (WorldUI view "hunter_tag" on content/prefabs/hunter), in play.
function HunterTags() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "playing"}>
            <WorldViews views={{ hunter_tag: HunterTag }} />
        </Show>
    );
}
mount("hud", () => <HunterTags />);
mount("hud", () => <Hud />);
mount("menu", () => <StartScreen />);
mount("menu", () => <CollectionScreen />);
mount("menu", () => <PauseMenu />);
mount("menu", () => <Results />);
mount("modal", () => <Countdown />);
mount("debug", () => <FpsCounter />);
