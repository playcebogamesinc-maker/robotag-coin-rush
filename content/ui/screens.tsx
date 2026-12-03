// The run flow's screens in the UI style (style.tsx): start screen, countdown, pause menu and
// results. Each is a full-screen dim backdrop that takes touches (so swipes don't reach the game
// behind it) with a navy panel on top: icon box, orange kicker, bold title, text, numbered stat
// rows, buttons.
import {
    keyframes,
    useModel,
    request,
    setCameraSettings,
    setControls,
    setVolumes,
    Show,
    Slider,
    Toggle,
    type ControlsModel,
    type ElementProps,
} from "@robotag/ui";

declare module "@robotag/ui" {
    interface Models {
        controls: ControlsModel; // The player's control settings (engine M32).
        camera_settings: { shake: number }; // The player's camera settings (engine M34).
    }
}
import { kHunterColors } from "./markers";
import {
    ActionButton,
    Body,
    Byline,
    Frame,
    IconBox,
    Kicker,
    RoundBars,
    StatRow,
    Title,
    grouped,
    kRoundNames,
    kFont,
    kUi,
    roundColor,
} from "./style";

// `light`: the results, so the win orbit / catch punch-in stays visible behind the card.
function Backdrop(props: { dark?: boolean; light?: boolean; children?: ElementProps["children"] }) {
    return (
        <view
            style={{
                position: "absolute",
                left: 0,
                top: 0,
                right: 0,
                bottom: 0,
                alignItems: "center",
                justifyContent: "center",
                padding: 20,
                backgroundColor: props.dark ? kUi.backdropDark : props.light ? "#03060c59" : kUi.backdrop,
            }}
            onPress={() => {}}
        >
            {props.children}
        </view>
    );
}

function Card(props: { children?: ElementProps["children"] }) {
    return (
        <Frame
            style={{
                alignSelf: "stretch",
                maxWidth: 420,
                padding: 20,
                gap: 14,
                shadowColor: "#000000aa",
                shadowY: 8,
                shadowBlur: 24,
                transition: "opacity:0.25 transform:0.4",
                transitionEasing: "spring",
                enter: { opacity: 0, translateY: 28, scale: 0.97 },
            }}
        >
            {props.children}
        </Frame>
    );
}

// Icon box + kicker over a title: every card's header.
function Header(props: { kicker: string; title: string; titleColor?: string; icon: ElementProps["children"] }) {
    return (
        <view style={{ flexDirection: "row", gap: 12, alignItems: "center" }}>
            <IconBox size={44}>{props.icon}</IconBox>
            <view style={{ flex: 1, gap: 2 }}>
                <Kicker text={props.kicker} />
                <Title text={props.title} color={props.titleColor} />
            </view>
        </view>
    );
}

// A platform seen from above: a glowing plate in a dark frame (the game's buttons).
function PlatformIcon(props: { color?: string }) {
    return (
        <view style={{ width: 14, height: 24, borderRadius: 3, borderColor: kUi.rim, borderWidth: 1.5, padding: 2 }}>
            <view style={{ flex: 1, borderRadius: 1.5, backgroundColor: props.color ?? kUi.accent }} />
        </view>
    );
}

function HunterIcon(props: { color: string }) {
    return <image src="ui/icons/hunter_head.png" style={{ width: 26, height: 26, tintColor: props.color }} />;
}

function PauseIcon() {
    return (
        <view style={{ flexDirection: "row", gap: 5 }}>
            <view style={{ width: 5, height: 18, borderRadius: 1.5, backgroundColor: kUi.accent }} />
            <view style={{ width: 5, height: 18, borderRadius: 1.5, backgroundColor: kUi.accent }} />
        </view>
    );
}

export function StartScreen() {
    const run = useModel("run");
    return (
        <Show when={(run()?.phase ?? "menu") === "menu"}>
            <Backdrop>
                <Card>
                    <Header kicker="Robotag arcade" title="Coin Rush" icon={<PlatformIcon />} />
                    <Body text="Roll over the platforms to light them up. Light every one to clear the round: five rounds, five colours. Four hunters are on your trail, and one touch ends the run." />
                    <RoundBars level={5} width={24} />
                    <Byline text="Swipe to steer" />
                    <Show when={(run()?.best ?? 0) > 0}>
                        <StatRow index={1} label="Best score" value={grouped(run()?.best ?? 0)} />
                    </Show>
                    <ActionButton title="Play" primary onPress={() => request("play")} />
                </Card>
            </Backdrop>
        </Show>
    );
}

// Each second of the 3-2-1 pops in and settles.
const kTick = keyframes({ 0: { scale: 1.25, opacity: 0.6 }, 0.25: { scale: 1, opacity: 1 }, 1: { scale: 0.96, opacity: 1 } }, { duration: 1, repeat: "infinite" });

export function Countdown() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "countdown"}>
            <Backdrop dark>
                <view style={{ alignItems: "center", gap: 14 }}>
                    <Kicker text="Get ready" style={{ fontSize: 13 }} />
                    <Frame radius={14} style={{ width: 150, height: 150, alignItems: "center", justifyContent: "center" }}>
                        <text
                            style={{
                                color: kUi.text,
                                fontFamily: kFont,
                                fontSize: 110,
                                fontWeight: 700,
                                textShadowColor: kUi.accent,
                                textShadowBlur: 16,
                                animation: kTick,
                            }}
                        >
                            {String(run()?.countdown ?? 3)}
                        </text>
                    </Frame>
                    <Kicker text="Swipe to steer" color={kUi.muted} />
                </view>
            </Backdrop>
        </Show>
    );
}

// Score, round and platforms lit: the pause menu's and the results' rows.
function RunStats(props: { results?: boolean }) {
    const run = useModel("run");
    const level = () => run()?.level ?? 1;
    const total = () => run()?.platforms ?? 0;
    const lit = () => total() - (run()?.coins_left ?? 0);
    return (
        <view style={{ alignSelf: "stretch", gap: 6 }}>
            <StatRow index={1} label="Score" value={grouped(run()?.score ?? 0)} highlight={props.results} />
            <StatRow
                index={2}
                label={props.results ? "Round reached" : "Round"}
                value={`${level()} / 5  ${kRoundNames[level() - 1] ?? ""}`}
                color={roundColor(level())}
            />
            <Show
                when={props.results}
                fallback={<StatRow index={3} label="Platforms lit" value={`${lit()} / ${total()}`} />}
            >
                <Show
                    when={run()?.new_best}
                    fallback={<StatRow index={3} label="Best" value={grouped(run()?.best ?? 0)} />}
                >
                    <StatRow index={3} label="New best!" value={grouped(run()?.best ?? 0)} color={kUi.accent} highlight />
                </Show>
            </Show>
        </view>
    );
}

// The player's settings, saved on the phone by the engine: music and effects volume, camera
// shake (some players get motion sick), vibration.
function SettingRow(props: { label: string; children?: ElementProps["children"] }) {
    return (
        <view style={{ flexDirection: "row", alignItems: "center", gap: 12, height: 34 }}>
            <text style={{ width: 96, color: kUi.body, fontFamily: kFont, fontSize: 14, fontWeight: 600 }}>{props.label.toUpperCase()}</text>
            <view style={{ flex: 1, alignItems: "flex-end" }}>{props.children}</view>
        </view>
    );
}

function Settings() {
    const audio = useModel("audio");
    const controls = useModel("controls");
    const camera = useModel("camera_settings");
    return (
        <view style={{ alignSelf: "stretch", gap: 2, paddingHorizontal: 8, paddingVertical: 4, borderRadius: 6, backgroundColor: kUi.row }}>
            <SettingRow label="Music">
                <Slider value={audio()?.music ?? 1} color={kUi.accent} style={{ alignSelf: "stretch" }} onChange={(v) => setVolumes({ music: v })} />
            </SettingRow>
            <SettingRow label="Effects">
                <Slider value={audio()?.sfx ?? 1} color={kUi.accent} style={{ alignSelf: "stretch" }} onChange={(v) => setVolumes({ sfx: v })} />
            </SettingRow>
            <SettingRow label="Camera shake">
                <Slider value={camera()?.shake ?? 1} color={kUi.accent} style={{ alignSelf: "stretch" }} onChange={(v) => setCameraSettings({ shake: v })} />
            </SettingRow>
            <SettingRow label="Vibration">
                <Toggle value={controls()?.vibration ?? true} onChange={(on) => setControls({ vibration: on })} />
            </SettingRow>
        </view>
    );
}

export function PauseMenu() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "paused"}>
            <Backdrop>
                <Card>
                    <Header kicker="Run on hold" title="Paused" icon={<PauseIcon />} />
                    <RunStats />
                    <Settings />
                    <ActionButton title="Resume" primary hint="Esc" onPress={() => request("resume")} />
                    <ActionButton title="Restart" onPress={() => request("play")} />
                    <ActionButton title="Menu" onPress={() => request("menu")} />
                </Card>
            </Backdrop>
        </Show>
    );
}

export function Results() {
    const run = useModel("run");
    const won = () => run()?.won ?? false;
    const by = () => run()?.caught_by ?? "";
    const hunterColor = () => kHunterColors[by()] ?? kUi.accent;
    return (
        <Show when={run()?.phase === "over"}>
            <Backdrop light>
                <Card>
                    <Show
                        when={won()}
                        fallback={
                            <Header
                                kicker={by() !== "" ? `Caught by ${by()}` : "Run over"}
                                title="Caught!"
                                icon={<HunterIcon color={hunterColor()} />}
                            />
                        }
                    >
                        <Header kicker="All five rounds" title="Cleared!" icon={<PlatformIcon color={roundColor(5)} />} />
                    </Show>
                    <RunStats results />
                    <ActionButton title="Play again" primary onPress={() => request("play")} />
                    <ActionButton title="Menu" onPress={() => request("menu")} />
                </Card>
            </Backdrop>
        </Show>
    );
}
