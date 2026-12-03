// The run flow's screens (docs/run-flow.md), minimal and modern (Vlad, Dec 3 2026; style.tsx):
//   - Menu: the follow camera roams the deck (your robot drives by itself, invisible); only
//     the best score top left and "Tap to play" in white text at the bottom (Vlad, Dec 3 2026).
//     A tap anywhere starts the run at once.
//   - Paused: a compact dark card: an icon tile in the round's colour, "PAUSED" over the score,
//     the round (per cent + segmented bar) and the best, Resume, then key chips Restart / Menu /
//     Settings.
//   - Over: the same card: a tile in the hunter's colour ("CAUGHT BY BLINKY") or a tick
//     ("CLEARED"), the score, round and best, Play again and Menu.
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
import { ActionButton, CheckGlyph, Display, IconTile, Kicker, Panel, PauseGlyph, SegmentBar, grouped, kFont, kUi, pressFeedback, roundColor } from "./style";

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

// The centred dark card of the pause and results screens.
function Card(props: { children?: ElementProps["children"] }) {
    return (
        <SafeArea style={{ flex: 1 }}>
            {/* SafeArea sets its own padding: the side margin goes on a view inside it. */}
            <view style={{ flex: 1, alignItems: "center", justifyContent: "center", paddingHorizontal: 20 }}>
                <view
                    style={{
                        alignSelf: "stretch",
                        maxWidth: 360,
                        padding: 18,
                        gap: 16,
                        borderRadius: 22,
                        backgroundColor: kUi.card,
                        borderColor: kUi.line,
                        borderWidth: 1,
                        shadowColor: "#000000aa",
                        shadowY: 12,
                        shadowBlur: 32,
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

// A card's top: the icon tile, a kicker and the score as the title; `badge` sits on the right.
function CardHeader(props: {
    color: string;
    kicker: string;
    kickerColor?: string;
    icon: ElementProps["children"];
    badge?: ElementProps["children"];
}) {
    const run = useModel("run");
    return (
        <view style={{ flexDirection: "row", alignItems: "center", gap: 14 }}>
            <IconTile color={props.color} size={52}>
                {props.icon}
            </IconTile>
            <view style={{ flex: 1, gap: 0 }}>
                <Kicker text={props.kicker} color={props.kickerColor} />
                <Display text={grouped(run()?.score ?? 0)} size={40} style={{ lineHeight: 42 }} />
            </view>
            {props.badge}
        </view>
    );
}

// A small cell on a card: a kicker over a value.
function StatCell(props: { label: string; children?: ElementProps["children"] }) {
    return (
        <view style={{ flex: 1, gap: 4, padding: 10, borderRadius: 12, backgroundColor: kUi.tile }}>
            <Kicker text={props.label} size={12} />
            {props.children}
        </view>
    );
}

// The round reached (how far into it, as a per cent and the segmented bar) and the best score.
function RunStats() {
    const run = useModel("run");
    const level = () => run()?.level ?? 1;
    const percent = () => (run()?.won ? 100 : roundPercent(run()?.platforms ?? 0, run()?.coins_left ?? 0));
    return (
        <view style={{ flexDirection: "row", gap: 10 }}>
            <StatCell label={`Round ${level()}/5`}>
                <Display text={`${percent()}%`} size={24} color={roundColor(level())} style={{ lineHeight: 26 }} />
                <SegmentBar value={percent() / 100} color={roundColor(level())} height={3} />
            </StatCell>
            <StatCell label="Best">
                <Display text={grouped(Math.max(run()?.best ?? 0, run()?.score ?? 0))} size={24} style={{ lineHeight: 26 }} />
            </StatCell>
        </view>
    );
}

// "Tap to play" breathes slowly so the eye finds it.
const kBreathe = keyframes({ 0: { opacity: 1 }, 0.5: { opacity: 0.55 }, 1: { opacity: 1 } }, { duration: 2.4, repeat: "infinite" });

// The menu (Vlad, Dec 3 2026): only the best score top left (where the round's per cent sits in
// play) and "TAP TO PLAY" in plain white at the bottom; a soft dark fade under the words.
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
                <view style={{ position: "absolute", left: 0, right: 0, bottom: 0, height: 220, backgroundColor: "#05070a00", backgroundGradientColor: "#05070a99" }} />
                <SafeArea style={{ flex: 1 }}>
                    <view style={{ flex: 1, paddingHorizontal: 14 }}>
                        <Show when={best() > 0}>
                            <Panel style={{ marginTop: 10, alignSelf: "flex-start", minWidth: 112, gap: 0 }}>
                                <Kicker text="Best" size={12} />
                                <Display text={grouped(best())} size={30} style={{ lineHeight: 32 }} />
                            </Panel>
                        </Show>
                        <view style={{ flex: 1 }} />
                        <view style={{ alignSelf: "center", marginBottom: 64, paddingHorizontal: 24, paddingVertical: 12, animation: kBreathe }} onPress={start}>
                            <text
                                style={{
                                    color: kUi.white,
                                    fontFamily: kFont,
                                    fontSize: 24,
                                    fontWeight: 700,
                                    textShadowColor: kUi.shadow,
                                    textShadowBlur: 8,
                                }}
                            >
                                TAP TO PLAY
                            </text>
                        </view>
                    </view>
                </SafeArea>
            </Scrim>
        </Show>
    );
}

// The player's settings, saved on the phone by the engine: music and effects volume, camera
// shake (some players get motion sick), vibration.
function SettingRow(props: { label: string; children?: ElementProps["children"] }) {
    return (
        <view style={{ flexDirection: "row", alignItems: "center", gap: 12, height: 36 }}>
            <Kicker text={props.label} color={kUi.text} style={{ width: 92 }} />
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
    const color = () => roundColor(run()?.level ?? 1);
    return (
        <Show when={run()?.phase === "paused"}>
            <Scrim color={kUi.scrim}>
                <Card>
                    <CardHeader color={color()} kicker="Paused" icon={<PauseGlyph color={kUi.ink} height={18} />} />
                    <RunStats />
                    <view style={{ gap: 10 }}>
                        <ActionButton title="Resume" primary onPress={() => request("resume")} />
                        <view style={{ flexDirection: "row", gap: 10 }}>
                            <ActionButton title="Restart" style={{ flex: 1 }} onPress={() => request("play")} />
                            <ActionButton title="Menu" style={{ flex: 1 }} onPress={() => request("menu")} />
                            <ActionButton
                                title="Settings"
                                style={{ flex: 1, borderColor: settings() ? kUi.lineStrong : kUi.line }}
                                onPress={() => setSettings(!settings())}
                            />
                        </view>
                    </view>
                    <Show when={settings()}>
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
                    <CardHeader
                        color={color()}
                        kicker={won() ? "Cleared · all rounds" : by() !== "" ? `Caught by ${by()}` : "Run over"}
                        kickerColor={color()}
                        icon={
                            <Show when={!won()} fallback={<CheckGlyph size={24} />}>
                                <image src="ui/icons/hunter_head.png" style={{ width: 30, height: 30, tintColor: kUi.ink }} />
                            </Show>
                        }
                        badge={
                            <Show when={run()?.new_best}>
                                <view style={{ alignSelf: "flex-start", paddingHorizontal: 8, height: 22, borderRadius: 6, justifyContent: "center", backgroundColor: kUi.white }}>
                                    <text style={{ color: kUi.ink, fontFamily: kFont, fontSize: 13, fontWeight: 700 }}>NEW BEST</text>
                                </view>
                            </Show>
                        }
                    />
                    <RunStats />
                    <view style={{ gap: 10 }}>
                        <ActionButton title="Play again" primary onPress={() => request("play")} />
                        <ActionButton title="Menu" onPress={() => request("menu")} />
                    </view>
                </Card>
            </Scrim>
        </Show>
    );
}
