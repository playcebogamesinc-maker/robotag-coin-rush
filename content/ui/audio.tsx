// Coin Rush's music and stingers (docs/polish-plan.md S6, tools/music.py), played from the UI on
// this device: the run track (intro, then the loop) from the start, a stinger when the race is
// over (won or lost), and the pause mix (music and effects muffled, settings/audio.mixer.json
// "pause"). Driven by the "run" model, so game code needs nothing.
import { createEffect, playMusic, playStinger, setAudioSnapshot, useModel } from "@robotag/ui";

playMusic("music/run.sound.json");

export function GameAudio() {
    const run = useModel("run");
    let phase = "";
    createEffect(() => {
        const r = run();
        if (!r) return;
        if (r.phase === "over" && phase !== "over") {
            playStinger(r.won ? "music/win.sound.json" : "music/caught.sound.json");
        }
        if (r.phase !== phase) setAudioSnapshot(r.phase === "paused" ? "pause" : "");
        phase = r.phase;
    });
    return <view style={{ position: "absolute", width: 0, height: 0 }} />;
}
