// Coin Rush's game UI, from the game code's "run" model (code/core/coin_rush.cpp) and back to
// it with requests ("play", "pause", "resume", "menu"). The run flow (docs/run-flow.md): the menu
// (the camera roams the empty deck, "Tap to play") -> the intro (your robot and the hunters roll
// in, the camera settles behind you; nothing on screen) -> play (HUD: round per cent, next turn,
// pause) <-> pause -> results (Caught! / Cleared!, score, best, Play again, Menu). Hunter badges
// show where the four hunters are: on the screen edges when off screen, over the robots when on
// screen (markers.tsx, docs/markers.md). The look is style.tsx (Dec 3 2026: smoked glass, white,
// the round's colour). Built by `rt ui build games/coin-rush` (the editor rebuilds it on save).
// Skill: add-ui-screen.
import { mount, setCameraFrame, FpsCounter, WorldViews, useModel, Show } from "@robotag/ui";
import { GameAudio } from "./audio";
import { Hud } from "./hud";
import { HunterTag } from "./markers";
import { PauseMenu, Results, StartScreen } from "./screens";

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
            phase: "menu" | "intro" | "playing" | "paused" | "over";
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
// The HUD covers a thin strip at the top (round per cent, next turn, pause): the follow camera
// keeps the robot in the rest of the screen (engine M34 framing box).
setCameraFrame({ top: 0.1 });

mount("hud", () => <HunterTags />);
mount("hud", () => <Hud />);
mount("menu", () => <StartScreen />);
mount("menu", () => <PauseMenu />);
mount("menu", () => <Results />);
mount("debug", () => <FpsCounter />);
mount("hud", () => <GameAudio />);
