// Coin Rush's game UI, from the game code's "run" model (code/core/coin_rush.cpp) and back to
// it with requests ("play", "pause", "resume", "menu"). The run flow (docs/run-flow.md): start
// screen -> 3-2-1 countdown -> play (HUD: score, pause button, premove arrow) <-> pause menu ->
// results (Caught! / Cleared!, score, best, Play Again, Menu). Hunter badges show where the four
// hunters are: on the screen edges when off screen, over the robots when on screen (markers.tsx,
// docs/markers.md). The round chip shows the round (1-5, its colour) and how many of its
// platforms are lit; the look is style.tsx (navy glass panels, amber rims). Built by
// `rt ui build games/coin-rush` (the editor rebuilds it on save). Skill: add-ui-screen.
import { mount, setCameraFrame, FpsCounter, WorldViews, useModel, Show } from "@robotag/ui";
import { GameAudio } from "./audio";
import { Hud } from "./hud";
import { HunterTag } from "./markers";
import { Countdown, PauseMenu, Results, StartScreen } from "./screens";

declare module "@robotag/ui" {
    interface Models {
        run: {
            score: number;
            level: number;
            coins_left: number; // Platforms still dark this round (code names kept).
            won: boolean; // The last platform of round 5 is lit: Cleared!
            caught: boolean; // A hunter touched the player: Caught!
            caught_by: string;
            hunters: number;
            phase: "menu" | "countdown" | "playing" | "paused" | "over";
            countdown: number; // 3, 2, 1 in the countdown, else 0.
            best: number; // Best score so far.
            new_best: boolean; // This run beat it (results).
            plan: "" | "up" | "left" | "right" | "down"; // The queued premove.
            spawn: string; // The node this run started on.
            platforms: number; // Platforms in the maze (every round lights all of them).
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
// The HUD covers the top (round chip, next-turn panel) and a strip at the bottom: the follow
// camera keeps the robot in the rest of the screen (engine M34 framing box).
setCameraFrame({ top: 0.15, bottom: 0.05 });

mount("hud", () => <HunterTags />);
mount("hud", () => <Hud />);
mount("menu", () => <StartScreen />);
mount("menu", () => <PauseMenu />);
mount("menu", () => <Results />);
mount("modal", () => <Countdown />);
mount("debug", () => <FpsCounter />);
mount("hud", () => <GameAudio />);
