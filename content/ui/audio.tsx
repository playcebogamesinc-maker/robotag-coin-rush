// Coin Rush's music and stingers (docs/feel.md "Music and mix", tools/music.py), played from the
// UI on this device, driven by the "run" model (game code needs nothing):
//   - the run track (intro, then the loop) from the start; the final stretch (the model's
//     `final`, 20 coins left) crossfades to the faster final track after its riser stinger, and
//     the next race (or the menu) goes back to the run track;
//   - a stinger when the lead changes hands (`lead_cues` counts up; `lead` says who leads);
//   - the win or lose stinger when the race is over;
//   - the pause mix (music and effects muffled, settings/audio.mixer.json "pause").
import { createEffect, playMusic, playStinger, setAudioSnapshot, useModel } from "@robotag/ui";

const kRun = "music/run.sound.json";
const kFinal = "music/final.sound.json";

playMusic(kRun);

export function GameAudio() {
    const run = useModel("run");
    let phase = "";
    let final = false;
    let cues = -1;
    createEffect(() => {
        const r = run();
        if (!r) return;
        if (r.phase === "over" && phase !== "over") {
            playStinger(r.won ? "music/win.sound.json" : "music/lose.sound.json");
        }
        if (r.phase === "playing" && r.final && !final) {
            playStinger("music/final_stretch.sound.json");
            playMusic(kFinal, 0.8);
        }
        if (!r.final && final) playMusic(kRun, 1.0); // A new race, or back to the menu.
        final = !!r.final;
        const n = r.lead_cues ?? 0;
        if (cues >= 0 && n > cues && r.phase === "playing") {
            playStinger(r.lead === "you" ? "music/lead_you.sound.json" : "music/lead_bot.sound.json");
        }
        cues = n;
        if (r.phase !== phase) setAudioSnapshot(r.phase === "paused" ? "pause" : "");
        phase = r.phase;
    });
    return <view style={{ position: "absolute", width: 0, height: 0 }} />;
}
