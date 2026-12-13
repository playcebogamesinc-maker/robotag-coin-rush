// The HUD in play, minimal (Vlad, Dec 3 2026; the race, Dec 8 2026): three things on top of
// the game.
//   - Top left: a small glass panel with the race: your coins in your blue, the bot's in its
//     orange ("YOU 23 · 19 BOT"), the race bar under them (your share from the left, the bot's
//     from the right) and how many coins are still out.
//   - Top centre: the next turn (the premove queued for the next intersection) as a bare
//     arrow, a little see-through; nothing when no turn is queued.
//   - Top right: pause, a square glass button.
//   - Under the arrow: a short callout from the game ("Final 20 coins", "You take the lead",
//     "Bot takes the lead"; the model's `callout`), in the colour of whoever it is about.
//   - The final stretch (`final`, 20 coins left): the coins-left count turns white and pulses.
// The bot's badge (markers.tsx, docs/markers.md) rides on the screen edge and over the bot.
// Touches outside the pause button pass through to the game (swipes).
import { keyframes, useModel, request, SafeArea, Show } from "@robotag/ui";
import { EdgeMarkers } from "./markers";
import { Display, Kicker, Panel, PauseGlyph, RaceBar, SquareButton, kBotColor, kUi, kYouColor } from "./style";

const kSide = 150; // The race panel's width; the pause side keeps the same so the arrow stays centred.

// One side of the race: a small label over the coin count in the side's colour.
function Side(props: { label: string; count: number; color: string; right?: boolean }) {
    return (
        <view style={{ alignItems: props.right ? "flex-end" : "flex-start", gap: 0 }}>
            <Kicker text={props.label} size={11} color={props.color} />
            <Display text={String(props.count)} size={32} color={props.color} glow style={{ lineHeight: 32 }} />
        </view>
    );
}

// The final stretch: the coins-left count beats like a pulse.
const kPulse = keyframes({ 0: { opacity: 1, scale: 1 }, 0.5: { opacity: 0.6, scale: 1.08 }, 1: { opacity: 1, scale: 1 } }, { duration: 0.8, repeat: "infinite" });

// The race: YOU 23 · 19 BOT, the bar, coins left.
function Score() {
    const run = useModel("run");
    const you = () => run()?.you ?? 0;
    const bot = () => run()?.bot ?? 0;
    return (
        <Panel style={{ width: kSide, gap: 4 }}>
            <view style={{ flexDirection: "row", justifyContent: "space-between", alignItems: "flex-end" }}>
                <Side label="You" count={you()} color={kYouColor} />
                <Display text="·" size={22} color={kUi.muted} style={{ marginBottom: 4 }} />
                <Side label="Bot" count={bot()} color={kBotColor} right />
            </view>
            <RaceBar you={you()} bot={bot()} total={run()?.coins ?? 0} />
            <Show when={run()?.final} fallback={<Kicker text={`${run()?.coins_left ?? 0} coins left`} size={11} />}>
                <view style={{ alignSelf: "flex-start", animation: kPulse }}>
                    <Kicker text={`${run()?.coins_left ?? 0} coins left`} size={11} color={kUi.white} />
                </view>
            </Show>
        </Panel>
    );
}

function NextTurn() {
    const run = useModel("run");
    const plan = () => run()?.plan ?? "";
    return (
        <view style={{ width: 56, height: 56, marginTop: -2 }}>
            <Show when={plan() !== ""}>
                <image
                    src={`ui/icons/turn_${plan()}.png`}
                    style={{
                        width: 56,
                        height: 56,
                        tintColor: "#ffffff",
                        opacity: 0.6,
                        transition: "opacity:0.15 transform:0.2",
                        transitionEasing: "spring",
                        enter: { opacity: 0, scale: 0.7 },
                    }}
                />
            </Show>
        </view>
    );
}

// The game's callout under the arrow, for a moment: whose lead it is in their colour.
function Callout() {
    const run = useModel("run");
    const text = () => run()?.callout ?? "";
    const color = () => (text().startsWith("You") ? kYouColor : text().startsWith("Bot") ? kBotColor : kUi.white);
    return (
        <view style={{ position: "absolute", left: 0, right: 0, top: 84, alignItems: "center" }}>
            <Show when={text() !== ""}>
                <Display
                    text={text().toUpperCase()}
                    size={22}
                    color={color()}
                    glow
                    style={{ transition: "opacity:0.2 transform:0.3", transitionEasing: "spring", enter: { opacity: 0, scale: 0.8 } }}
                />
            </Show>
        </view>
    );
}

export function Hud() {
    const run = useModel("run");
    const playing = () => run()?.phase === "playing";
    return (
        <Show when={playing()}>
            <view
                style={{
                    position: "absolute",
                    left: 0,
                    top: 0,
                    right: 0,
                    bottom: 0,
                    transition: "opacity:0.4",
                    enter: { opacity: 0 },
                }}
            >
                {/* The bot off screen: its badge on the edge. */}
                <EdgeMarkers />
                <SafeArea style={{ flex: 1 }}>
                    <view
                        style={{
                            flexDirection: "row",
                            justifyContent: "space-between",
                            alignItems: "flex-start",
                            paddingHorizontal: 14,
                            marginTop: 10,
                        }}
                    >
                        <Score />
                        <NextTurn />
                        <view style={{ minWidth: kSide, alignItems: "flex-end" }}>
                            <SquareButton onPress={() => request("pause")}>
                                <PauseGlyph />
                            </SquareButton>
                        </view>
                    </view>
                    <Callout />
                </SafeArea>
            </view>
        </Show>
    );
}
