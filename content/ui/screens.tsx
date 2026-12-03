// The run flow's screens (docs/run-flow.md), minimal (Vlad, Dec 3 2026; style.tsx):
//   - Menu: the camera roams the empty deck by itself; only the title at the top and a
//     "Tap to play" pill at the bottom. A tap anywhere starts the run.
//   - Intro (the robots roll in, the camera settles behind yours): nothing on screen.
//   - Paused: a glass card with the score, the round, Resume / Restart / Menu and the settings.
//   - Over: Caught! (in the hunter's colour) or Cleared!, the score, the best, Play again / Menu.
import {
    keyframes,
    useModel,
    request,
    setCameraSettings,
    setControls,
    setVolumes,
    createSignal,
    SafeArea,
    Show,
    Slider,
    Toggle,
    type ControlsModel,
    type ElementProps,
} from "@robotag/ui";
import { kHunterColors } from "./markers";
import { roundPercent } from "./hud";
import { Display, Divider, Label, PillButton, RoundDots, grouped, kFont, kUi, pressFeedback, roundColor } from "./style";

declare module "@robotag/ui" {
    interface Models {
        controls: ControlsModel; // The player's control settings (engine M32).
        camera_settings: { shake: number }; // The player's camera settings (engine M34).
    }
}

// A full-screen layer that takes touches (so swipes don't reach the game behind it).
function Scrim(props: { color?: string; onPress?: () => void; children?: ElementProps["children"] }) {
    return (
        <view
            style={{
                position: "absolute",
                left: 0,
                top: 0,
                right: 0,
                bottom: 0,
                backgroundColor: props.color ?? "#00000000",
                transition: "opacity:0.3",
                enter: { opacity: 0 },
                exit: { opacity: 0 },
            }}
            onPress={props.onPress ?? (() => {})}
        >
            {props.children}
        </view>
    );
}

// The centred glass card of the pause and results screens.
function Card(props: { children?: ElementProps["children"] }) {
    return (
        <SafeArea style={{ flex: 1 }}>
            {/* SafeArea sets its own padding: the side margin goes on a view inside it. */}
            <view style={{ flex: 1, alignItems: "center", justifyContent: "center", paddingHorizontal: 24 }}>
            <view
                style={{
                    alignSelf: "stretch",
                    maxWidth: 380,
                    paddingHorizontal: 24,
                    paddingVertical: 26,
                    gap: 18,
                    alignItems: "center",
                    borderRadius: 28,
                    backgroundColor: kUi.glass,
                    borderColor: kUi.line,
                    borderWidth: 1,
                    shadowColor: "#00000099",
                    shadowY: 10,
                    shadowBlur: 30,
                    transition: "opacity:0.25 transform:0.4",
                    transitionEasing: "spring",
                    enter: { opacity: 0, translateY: 24, scale: 0.97 },
                }}
            >
                {props.children}
            </view>
            </view>
        </SafeArea>
    );
}

// The pill breathes slowly so the eye finds it.
const kBreathe = keyframes({ 0: { opacity: 1, scale: 1 }, 0.5: { opacity: 0.7, scale: 0.97 }, 1: { opacity: 1, scale: 1 } }, { duration: 2.4, repeat: "infinite" });

export function StartScreen() {
    const run = useModel("run");
    const best = () => run()?.best ?? 0;
    const start = () => {
        pressFeedback("medium");
        request("play");
    };
    return (
        <Show when={(run()?.phase ?? "menu") === "menu"}>
            <Scrim onPress={start}>
                {/* Darker at the top and bottom so the words read over the moving deck. */}
                <view style={{ position: "absolute", left: 0, right: 0, top: 0, height: 220, backgroundColor: "#05070aa6", backgroundGradientColor: "#05070a00" }} />
                <view style={{ position: "absolute", left: 0, right: 0, bottom: 0, height: 260, backgroundColor: "#05070a00", backgroundGradientColor: "#05070ab3" }} />
                <SafeArea style={{ flex: 1, alignItems: "center" }}>
                    <view style={{ marginTop: 56, alignItems: "center", gap: 6 }}>
                        <Display text="COIN RUSH" size={52} />
                        <RoundDots level={5} size={5} />
                        <Show when={best() > 0}>
                            <view style={{ flexDirection: "row", gap: 8, alignItems: "center", marginTop: 6 }}>
                                <Label text="Best" />
                                <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 18, fontWeight: 700, fontVariant: "tabular-nums" }}>{grouped(best())}</text>
                            </view>
                        </Show>
                    </view>
                    <view style={{ flex: 1 }} />
                    <view
                        style={{
                            marginBottom: 56,
                            paddingHorizontal: 34,
                            height: 54,
                            borderRadius: 27,
                            alignItems: "center",
                            justifyContent: "center",
                            backgroundColor: kUi.white,
                            shadowColor: "#00000080",
                            shadowY: 6,
                            shadowBlur: 18,
                            animation: kBreathe,
                        }}
                        onPress={start}
                    >
                        <text style={{ color: kUi.ink, fontFamily: kFont, fontSize: 20, fontWeight: 700 }}>TAP TO PLAY</text>
                    </view>
                </SafeArea>
            </Scrim>
        </Show>
    );
}

// Score big, with the round reached and how far into it.
function ScoreBlock(props: { label: string }) {
    const run = useModel("run");
    const level = () => run()?.level ?? 1;
    const percent = () => (run()?.won ? 100 : roundPercent(run()?.platforms ?? 0, run()?.coins_left ?? 0));
    return (
        <view style={{ alignItems: "center", gap: 4 }}>
            <Label text={props.label} />
            <Display text={grouped(run()?.score ?? 0)} size={58} style={{ lineHeight: 60 }} />
            <view style={{ flexDirection: "row", gap: 10, alignItems: "center", marginTop: 4 }}>
                <RoundDots level={level()} />
                <text style={{ color: roundColor(level()), fontFamily: kFont, fontSize: 16, fontWeight: 700, fontVariant: "tabular-nums" }}>{`${percent()}%`}</text>
            </view>
        </view>
    );
}

// The player's settings, saved on the phone by the engine: music and effects volume, camera
// shake (some players get motion sick), vibration.
function SettingRow(props: { label: string; children?: ElementProps["children"] }) {
    return (
        <view style={{ flexDirection: "row", alignItems: "center", gap: 12, height: 36 }}>
            <Label text={props.label} style={{ width: 92, color: kUi.text }} />
            <view style={{ flex: 1, alignItems: "flex-end" }}>{props.children}</view>
        </view>
    );
}

function Settings() {
    const audio = useModel("audio");
    const controls = useModel("controls");
    const camera = useModel("camera_settings");
    return (
        <view style={{ alignSelf: "stretch", gap: 2, transition: "opacity:0.2", enter: { opacity: 0 } }}>
            <SettingRow label="Music">
                <Slider value={audio()?.music ?? 1} color={kUi.white} style={{ alignSelf: "stretch" }} onChange={(v) => setVolumes({ music: v })} />
            </SettingRow>
            <SettingRow label="Effects">
                <Slider value={audio()?.sfx ?? 1} color={kUi.white} style={{ alignSelf: "stretch" }} onChange={(v) => setVolumes({ sfx: v })} />
            </SettingRow>
            <SettingRow label="Shake">
                <Slider value={camera()?.shake ?? 1} color={kUi.white} style={{ alignSelf: "stretch" }} onChange={(v) => setCameraSettings({ shake: v })} />
            </SettingRow>
            <SettingRow label="Vibration">
                <Toggle value={controls()?.vibration ?? true} onChange={(on) => setControls({ vibration: on })} />
            </SettingRow>
        </view>
    );
}

export function PauseMenu() {
    const run = useModel("run");
    const [settings, setSettings] = createSignal(false);
    return (
        <Show when={run()?.phase === "paused"}>
            <Scrim color={kUi.scrim}>
                <Card>
                    <Label text="Paused" style={{ fontSize: 12, color: kUi.text }} />
                    <ScoreBlock label="Score" />
                    <view style={{ alignSelf: "stretch", gap: 10 }}>
                        <PillButton title="Resume" primary onPress={() => request("resume")} />
                        <PillButton title="Restart" onPress={() => request("play")} />
                        <PillButton title="Menu" onPress={() => request("menu")} />
                    </view>
                    <Divider />
                    <Show
                        when={settings()}
                        fallback={
                            <view
                                style={{ paddingHorizontal: 16, height: 28, justifyContent: "center" }}
                                onPress={() => {
                                    pressFeedback();
                                    setSettings(true);
                                }}
                            >
                                <Label text="Settings" style={{ color: kUi.text }} />
                            </view>
                        }
                    >
                        <Settings />
                    </Show>
                </Card>
            </Scrim>
        </Show>
    );
}

export function Results() {
    const run = useModel("run");
    const won = () => run()?.won ?? false;
    const by = () => run()?.caught_by ?? "";
    const color = () => (won() ? roundColor(5) : kHunterColors[by()] ?? kUi.text);
    return (
        <Show when={run()?.phase === "over"}>
            <Scrim color={kUi.scrimLight}>
                <Card>
                    <view style={{ alignItems: "center", gap: 2 }}>
                        <Display text={won() ? "CLEARED" : "CAUGHT"} size={40} color={color()} glow />
                        <Label text={won() ? "All five rounds" : by() !== "" ? `by ${by()}` : "Run over"} />
                    </view>
                    <ScoreBlock label="Score" />
                    <Show
                        when={run()?.new_best}
                        fallback={
                            <view style={{ flexDirection: "row", gap: 8, alignItems: "center" }}>
                                <Label text="Best" />
                                <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 18, fontWeight: 700, fontVariant: "tabular-nums" }}>{grouped(run()?.best ?? 0)}</text>
                            </view>
                        }
                    >
                        <view style={{ paddingHorizontal: 12, height: 26, borderRadius: 13, justifyContent: "center", backgroundColor: kUi.white }}>
                            <text style={{ color: kUi.ink, fontFamily: kFont, fontSize: 14, fontWeight: 700 }}>NEW BEST</text>
                        </view>
                    </Show>
                    <view style={{ alignSelf: "stretch", gap: 10 }}>
                        <PillButton title="Play again" primary onPress={() => request("play")} />
                        <PillButton title="Menu" onPress={() => request("menu")} />
                    </view>
                </Card>
            </Scrim>
        </Show>
    );
}
