// Coin Rush's game UI, from the game code's "run" model (code/core/coin_rush.cpp) and back to
// it with requests ("play", "pause", "resume", "menu"). The run flow (docs/run-flow.md): the menu
// (the follow camera roams the maze behind a hidden robot; wins in a row, "Tap to play") ->
// the race at once (HUD: you vs the bot, next turn, pause) <-> pause -> results (You win / You
// lose, the coins, wins in a row, Play again, Menu). The bot's badge shows where it is: on the
// screen edge when off screen, over the robot when on screen (markers.tsx, docs/markers.md).
// The look is style.tsx (smoked glass, white, your blue and the bot's orange). Built by
// `rt ui build games/coin-rush` (the editor rebuilds it on save). Skill: add-ui-screen.
import { mount, setCameraFrame, FpsCounter, WorldViews, useModel, Show } from "@robotag/ui";
import { GameAudio } from "./audio";
import { Hints } from "./hints";
import { Hud } from "./hud";
import { HunterTag } from "./markers";
import { PauseMenu, Results, StartScreen } from "./screens";

declare module "@robotag/ui" {
    interface Models {
        run: {
            phase: "menu" | "playing" | "paused" | "over";
            you: number; // Coins you have taken this race.
            bot: number; // Coins the bot has taken.
            coins: number; // Coins in the race (odd: no draw).
            coins_left: number; // Coins still out.
            won: boolean; // The race is over and you have more (results).
            has_bot: boolean; // The scene has a bot.
            streak: number; // Races won in a row (saved on the device).
            best_streak: number; // The most ever.
            new_best: boolean; // This win set a new most (results).
            plan: "" | "up" | "left" | "right" | "down"; // The queued premove.
            spawn: string; // The node you started this race on.
            bot_spawn: string; // ...and the bot.
            final: boolean; // The final stretch: 20 coins or fewer left.
            lead: "" | "you" | "bot"; // Who leads ("" = nobody yet; a tie keeps the last).
            lead_cues: number; // Lead changes cued this session (a stinger per new one).
            callout: string; // A short HUD line under the arrow for a moment ("" = none).
            hint: "" | "swipe" | "early"; // A first-race hint (hints.tsx), "" = none.
        };
    }
}

// The badge over the bot on screen (WorldUI view "hunter_tag" on content/prefabs/bot), in play.
function HunterTags() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "playing"}>
            <WorldViews views={{ hunter_tag: HunterTag }} />
        </Show>
    );
}
// The HUD covers a thin strip at the top (the race, next turn, pause): the follow camera
// keeps the robot in the rest of the screen (engine M34 framing box).
setCameraFrame({ top: 0.1 });

mount("hud", () => <HunterTags />);
mount("hud", () => <Hud />);
mount("hud", () => <Hints />);
mount("menu", () => <StartScreen />);
mount("menu", () => <PauseMenu />);
mount("menu", () => <Results />);
mount("debug", () => <FpsCounter />);
mount("hud", () => <GameAudio />);
