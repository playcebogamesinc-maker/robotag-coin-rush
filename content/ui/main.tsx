// Coin Rush's game UI, from the game code's "run" model (code/core/coin_rush.cpp) and back to
// it with requests ("play" {expedition: N}, "pause", "resume", "menu", "take", "escape"). The expedition run
// (docs/run-flow.md, docs/expedition.md): start screen (pick an expedition) -> 3-2-1 countdown -> exploring (HUD: the
// carried artifact, pause button, next turn; Take / A fake! / Leave panels) <-> pause menu ->
// results (Escaped! / Lost!, the artifact, time, Play Again, Menu). Hunter badges show where the
// hunters are: on the screen edges when off screen, over the robots when on screen (markers.tsx,
// docs/markers.md). No coins since E3. Built by `rt ui build games/coin-rush` (the editor
// rebuilds it on save). Skill: add-ui-screen.
import { mount, FpsCounter, WorldViews, useModel, Show } from "@robotag/ui";
import { Hud } from "./hud";
import { HunterTag } from "./markers";
import { Countdown, PauseMenu, Results, StartScreen } from "./screens";

declare module "@robotag/ui" {
    interface Models {
        run: {
            outcome: "" | "escaped" | "lost"; // How the run ended ("" while it's on).
            time: number; // Seconds explored this run.
            collection: number; // Artifacts recovered so far (while the app runs, until E5).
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
            blocked: boolean; // Parked at another artifact while carrying one.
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
mount("menu", () => <PauseMenu />);
mount("menu", () => <Results />);
mount("modal", () => <Countdown />);
mount("debug", () => <FpsCounter />);
