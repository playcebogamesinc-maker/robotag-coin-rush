// The run flow's screens (docs/run-flow.md), minimal and modern (Vlad, Dec 3 2026; style.tsx):
//   - Menu: the follow camera roams the maze (a hidden robot drives by itself); only your wins
//     in a row top left (when you have some) and "Tap to play" in white text at the bottom.
//     A tap anywhere starts the race at once.
//   - Paused: a compact dark card: "PAUSED" over the race (you : bot), the coins of each side
//     and the race bar, Resume, then key chips Restart / Menu / Settings.
//   - Over: the same card: a tick in your blue ("YOU WIN") or the bot's head in its orange
//     ("YOU LOSE"), the final coins, wins in a row, Play again and Menu.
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
import { ActionButton, CheckGlyph, Display, IconTile, Kicker, Panel, PauseGlyph, RaceBar, SegmentBar, kBotColor, kFont, kUi, kYouColor, pressFeedback } from "./style";
import { Title, type TitleLook } from "./title";

// The menu title's look (M2 preview: "clean" or "neon").
export const kTitleLook: TitleLook = "clean";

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

// A card's top: the icon tile, a kicker and the race (you : bot) as the title; `badge` sits on
// the right.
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
                <view style={{ flexDirection: "row", alignItems: "flex-end", gap: 8 }}>
                    <Display text={String(run()?.you ?? 0)} size={40} color={kYouColor} style={{ lineHeight: 42 }} />
                    <Display text=":" size={30} color={kUi.muted} style={{ lineHeight: 38 }} />
                    <Display text={String(run()?.bot ?? 0)} size={40} color={kBotColor} style={{ lineHeight: 42 }} />
                </view>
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

// The race on a card: the race bar, then the coins left (pause) or your wins in a row (results,
// `streak`), and your best run.
function RaceStats(props: { streak?: boolean }) {
    const run = useModel("run");
    return (
        <view style={{ gap: 10 }}>
            <RaceBar you={run()?.you ?? 0} bot={run()?.bot ?? 0} total={run()?.coins ?? 0} height={5} />
            <view style={{ flexDirection: "row", gap: 10 }}>
                <Show
                    when={props.streak}
                    fallback={
                        <StatCell label="Coins left">
                            <Display text={String(run()?.coins_left ?? 0)} size={24} style={{ lineHeight: 26 }} />
                        </StatCell>
                    }
                >
                    <StatCell label="Wins in a row">
                        <Display text={String(run()?.streak ?? 0)} size={24} style={{ lineHeight: 26 }} />
                    </StatCell>
                </Show>
                <StatCell label="Best run">
                    <Display text={String(run()?.best_streak ?? 0)} size={24} style={{ lineHeight: 26 }} />
                </StatCell>
            </view>
        </view>
    );
}

// "Tap to play" breathes slowly so the eye finds it.
const kBreathe = keyframes({ 0: { opacity: 1 }, 0.5: { opacity: 0.55 }, 1: { opacity: 1 } }, { duration: 2.4, repeat: "infinite" });

// The menu (Vlad, Dec 3 2026): only your wins in a row top left (where the race sits in play)
// and "TAP TO PLAY" in plain white at the bottom; a soft dark fade under the words.
export function StartScreen() {
    const run = useModel("run");
    const streak = () => run()?.streak ?? 0;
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
                        <Show when={streak() > 0}>
                            <Panel style={{ marginTop: 10, alignSelf: "flex-start", minWidth: 112, gap: 0 }}>
                                <Kicker text="Wins in a row" size={12} />
                                <Display text={String(streak())} size={30} color={kYouColor} style={{ lineHeight: 32 }} />
                            </Panel>
                        </Show>
                        <view style={{ flex: 1, alignItems: "center", paddingTop: 56 }}>
                            <Title look={kTitleLook} />
                        </view>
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
    return (
        <Show when={run()?.phase === "paused"}>
            <Scrim color={kUi.scrim}>
                <Card>
                    <CardHeader color={kUi.white} kicker="Paused" icon={<PauseGlyph color={kUi.ink} height={18} />} />
                    <RaceStats />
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

// The next goal on the results card: what to win next and how far you are, as a line and a
// segmented bar (wins in a row toward your best run; rival bots join in M3).
export function nextGoal(won: boolean, streak: number, best: number, newBest: boolean): { title: string; line: string; value: number; target: number } {
    if (won && newBest) return { title: "New best run", line: `Keep it going: win ${streak + 1} in a row`, value: streak, target: streak + 1 };
    if (won) {
        const left = best + 1 - streak;
        return { title: `${streak} in a row`, line: `Win ${left} more to beat your best run of ${best}`, value: streak, target: best + 1 };
    }
    if (best > 0) return { title: "Start a new run", line: `Beat the bot next race. Your best run: ${best}`, value: 0, target: best + 1 };
    return { title: "Your first win", line: "Take more than half the coins to win", value: 0, target: 1 };
}

function GoalBox() {
    const run = useModel("run");
    const goal = () => nextGoal(run()?.won ?? false, run()?.streak ?? 0, run()?.best_streak ?? 0, run()?.new_best ?? false);
    return (
        <view style={{ gap: 8, padding: 12, borderRadius: 14, backgroundColor: kUi.tile, borderColor: kUi.line, borderWidth: 1 }}>
            <view style={{ flexDirection: "row", alignItems: "center", gap: 10 }}>
                <TargetGlyph />
                <view style={{ flex: 1, gap: 0 }}>
                    <Kicker text={`Next goal · ${goal().title}`} size={12} />
                    <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 17, fontWeight: 700 }}>{goal().line}</text>
                </view>
            </view>
            <Show when={goal().target > 1}>
                <SegmentBar value={goal().value / goal().target} segments={Math.min(goal().target, 10)} color={kUi.white} height={5} />
            </Show>
        </view>
    );
}

// Two rings and a dot.
function TargetGlyph() {
    return (
        <view style={{ width: 30, height: 30, borderRadius: 15, borderWidth: 2, borderColor: kUi.white, alignItems: "center", justifyContent: "center" }}>
            <view style={{ width: 16, height: 16, borderRadius: 8, borderWidth: 2, borderColor: kUi.white, alignItems: "center", justifyContent: "center" }}>
                <view style={{ width: 4, height: 4, borderRadius: 2, backgroundColor: kUi.white }} />
            </view>
        </view>
    );
}

// The results (M2): the outcome as the title in the winner's colour, the final coins with
// labels and the margin, the race bar, then the next goal and Play again / Menu.
export function Results() {
    const run = useModel("run");
    const won = () => run()?.won ?? false;
    const color = () => (won() ? kYouColor : kBotColor);
    const you = () => run()?.you ?? 0;
    const bot = () => run()?.bot ?? 0;
    const margin = () => Math.abs(you() - bot());
    return (
        <Show when={run()?.phase === "over"}>
            <Scrim color={kUi.scrimLight}>
                <Card>
                    <view style={{ flexDirection: "row", alignItems: "center", gap: 14 }}>
                        <IconTile color={color()} size={52}>
                            <Show when={!won()} fallback={<CheckGlyph size={24} />}>
                                <image src="ui/icons/hunter_head.png" style={{ width: 30, height: 30, tintColor: kUi.ink }} />
                            </Show>
                        </IconTile>
                        <view style={{ flex: 1, gap: 0 }}>
                            <Display text={won() ? "YOU WIN" : "YOU LOSE"} size={40} color={color()} glow style={{ lineHeight: 40 }} />
                            <view style={{ flexDirection: "row", alignItems: "center", gap: 8 }}>
                                <Kicker text={won() ? `by ${margin()} coin${margin() === 1 ? "" : "s"}` : `${margin()} coin${margin() === 1 ? "" : "s"} short`} size={13} />
                                <Show when={run()?.new_best}>
                                    <view style={{ paddingHorizontal: 6, height: 18, borderRadius: 5, justifyContent: "center", backgroundColor: kUi.white }}>
                                        <text style={{ color: kUi.ink, fontFamily: kFont, fontSize: 12, fontWeight: 700 }}>BEST RUN</text>
                                    </view>
                                </Show>
                            </view>
                        </view>
                    </view>
                    <view style={{ gap: 8 }}>
                        <view style={{ flexDirection: "row", alignItems: "flex-end", justifyContent: "space-between" }}>
                            <view style={{ gap: 0 }}>
                                <Kicker text="You" size={12} color={kYouColor} />
                                <Display text={String(you())} size={34} color={kYouColor} style={{ lineHeight: 34 }} />
                            </view>
                            <view style={{ alignItems: "flex-end", gap: 0 }}>
                                <Kicker text="Bot" size={12} color={kBotColor} />
                                <Display text={String(bot())} size={34} color={kBotColor} style={{ lineHeight: 34 }} />
                            </view>
                        </view>
                        <RaceBar you={you()} bot={bot()} total={run()?.coins ?? 0} height={6} />
                    </view>
                    <GoalBox />
                    <view style={{ gap: 10 }}>
                        <ActionButton title="Play again" primary onPress={() => request("play")} />
                        <ActionButton title="Menu" onPress={() => request("menu")} />
                    </view>
                </Card>
            </Scrim>
        </Show>
    );
}
