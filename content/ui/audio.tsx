// Coin Rush's music and stingers (docs/polish-plan.md S6, tools/music.py), played from the UI on
// this device: the run track (intro, then the loop) from the start, a stinger over it when a round
// is cleared, on a catch and on a win, and the pause mix (music and effects muffled,
// settings/audio.mixer.json "pause"). Driven by the "run" model, so game code needs nothing.
import { createEffect, playMusic, playStinger, setAudioSnapshot, useModel } from "@robotag/ui";

playMusic("music/run.sound.json");

export function GameAudio() {
    const run = useModel("run");
    let phase = "";
    let level = 0;
    createEffect(() => {
        const r = run();
        if (!r) return;
        if (r.phase === "playing" && level > 0 && r.level > level) {
            playStinger("music/round_clear.sound.json");
        }
        if (r.phase === "over" && phase !== "over") {
            if (r.won) playStinger("music/win.sound.json");
            else if (r.caught) playStinger("music/caught.sound.json");
        }
        if (r.phase !== phase) setAudioSnapshot(r.phase === "paused" ? "pause" : "");
        phase = r.phase;
        level = r.phase === "playing" ? r.level : 0;
    });
    return <view style={{ position: "absolute", width: 0, height: 0 }} />;
}
