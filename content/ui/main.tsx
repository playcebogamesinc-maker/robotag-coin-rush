// Coin Rush's game UI, from the game code's "run" model (code/core/coin_rush.cpp) and back to
// it with requests ("play", "pause", "resume", "menu", "take"). The run flow (docs/run-flow.md): start
// screen -> 3-2-1 countdown -> play (HUD: score, pause button, premove arrow) <-> pause menu ->
// results (Caught! / Cleared!, score, best, Play Again, Menu). Hunter badges show where the four
// hunters are: on the screen edges when off screen, over the robots when on screen (markers.tsx,
// docs/markers.md). The score is the only running total in play (docs/gameplay.md); the level
// shows only as the coins' colour. Built by
// `rt ui build games/coin-rush` (the editor rebuilds it on save). Skill: add-ui-screen.
import { mount, FpsCounter, WorldViews, useModel, Show } from "@robotag/ui";
import { Hud } from "./hud";
import { HunterTag } from "./markers";
import { Countdown, PauseMenu, Results, StartScreen } from "./screens";

declare module "@robotag/ui" {
    interface Models {
        run: {
            score: number;
            level: number;
            coins_left: number;
            won: boolean; // The last coin of level 5 is gone: Cleared!
            caught: boolean; // A hunter touched the player: Caught!
            caught_by: string;
            hunters: number;
            phase: "menu" | "countdown" | "playing" | "paused" | "over";
            countdown: number; // 3, 2, 1 in the countdown, else 0.
            best: number; // Best score so far.
            new_best: boolean; // This run beat it (results).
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
