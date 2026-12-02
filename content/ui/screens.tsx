// The run flow's screens in the UI style (style.tsx): start screen, countdown, pause menu and
// results. Each is a full-screen dim backdrop that takes touches (so swipes don't reach the game
// behind it) with a navy panel on top: icon box, orange kicker, bold title, text, numbered stat
// rows, buttons.
import { useModel, request, Show, type ElementProps } from "@robotag/ui";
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
    kUi,
    roundColor,
} from "./style";

function Backdrop(props: { dark?: boolean; children?: ElementProps["children"] }) {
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
                backgroundColor: props.dark ? kUi.backdropDark : kUi.backdrop,
            }}
            onPress={() => {}}
        >
            {props.children}
        </view>
    );
}

function Card(props: { children?: ElementProps["children"] }) {
    return (
        <Frame style={{ alignSelf: "stretch", maxWidth: 420, padding: 20, gap: 14 }}>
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

export function Countdown() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "countdown"}>
            <Backdrop dark>
                <view style={{ alignItems: "center", gap: 14 }}>
                    <Kicker text="Get ready" style={{ fontSize: 13 }} />
                    <Frame radius={14} style={{ width: 150, height: 150, alignItems: "center", justifyContent: "center" }}>
                        <text style={{ color: kUi.text, fontSize: 96, fontWeight: "bold" }}>{String(run()?.countdown ?? 3)}</text>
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

export function PauseMenu() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "paused"}>
            <Backdrop>
                <Card>
                    <Header kicker="Run on hold" title="Paused" icon={<PauseIcon />} />
                    <RunStats />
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
            <Backdrop>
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
