// The HUD in play, in the UI style (style.tsx: navy glass, amber rims, orange kickers): the round
// chip in the top left (round N / 5, the five round colours, how many of this round's platforms
// are lit), the score and the pause button in the top right, the next turn (the premove queued
// for the next intersection) under them in the middle, and the off-screen hunters' badges on the
// screen edges (markers.tsx, docs/markers.md). Touches outside the buttons pass through to the
// game (swipes).
import { createEffect, createSignal, useModel, request, SafeArea, Show, SwipeIndicator } from "@robotag/ui";
import { EdgeMarkers } from "./markers";
import { Frame, Kicker, RoundBars, grouped, kFont, kRoundNames, kUi, roundColor } from "./style";

// The UI runtime's timers (@robotag/ui sets them on the global object).
declare function setTimeout(fn: () => void, ms?: number): number;
declare function clearTimeout(id: number): void;

// "ROUND 2 · GREEN" over the corridor for a moment when a round starts (M28 enter / exit motion).
function RoundBanner() {
    const run = useModel("run");
    const [shown, setShown] = createSignal(0);
    let level = 0;
    let timer = 0;
    createEffect(() => {
        const r = run();
        if (!r || r.phase !== "playing") {
            level = 0;
            return;
        }
        if (level > 0 && r.level > level) {
            setShown(r.level);
            if (timer) clearTimeout(timer);
            timer = setTimeout(() => setShown(0), 1800);
        }
        level = r.level;
    });
    return (
        <Show when={shown() > 0}>
            <view
                style={{
                    position: "absolute",
                    left: 0,
                    right: 0,
                    top: "34%",
                    alignItems: "center",
                    gap: 4,
                    transition: "opacity:0.25 transform:0.35",
                    transitionEasing: "spring",
                    enter: { opacity: 0, scale: 0.8 },
                    exit: { opacity: 0, translateY: -16 },
                }}
            >
                <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 22, fontWeight: 700, textShadowColor: "#000000cc", textShadowBlur: 6 }}>
                    {`ROUND ${shown()}`}
                </text>
                <text
                    style={{
                        color: roundColor(shown()),
                        fontFamily: kFont,
                        fontSize: 44,
                        fontWeight: 700,
                        textShadowColor: roundColor(shown()),
                        textShadowBlur: 14,
                    }}
                >
                    {(kRoundNames[shown() - 1] ?? "").toUpperCase()}
                </text>
            </view>
        </Show>
    );
}

function RoundChip() {
    const run = useModel("run");
    const level = () => run()?.level ?? 1;
    const total = () => Math.max(run()?.platforms ?? 0, 1);
    const lit = () => total() - (run()?.coins_left ?? 0);
    return (
        <Frame style={{ paddingHorizontal: 10, paddingVertical: 8, gap: 6 }}>
            <Kicker text={`Round ${level()} / 5`} color={roundColor(level())} style={{ textShadowColor: roundColor(level()), textShadowBlur: 6 }} />
            <RoundBars level={level()} />
            {/* This round's platforms: the bar fills in the round's colour as they light up. */}
            <view style={{ width: 92, height: 5, borderRadius: 2, backgroundColor: "#ffffff1f", overflow: "hidden" }}>
                <view
                    style={{
                        width: `${(lit() / total()) * 100}%` as `${number}%`,
                        height: "100%",
                        backgroundColor: roundColor(level()),
                        transition: "background:0.3",
                    }}
                />
            </view>
            <view style={{ flexDirection: "row", gap: 4, alignItems: "center" }}>
                <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 14, fontWeight: 700, fontVariant: "tabular-nums" }}>{`${lit()} / ${total()}`}</text>
                <text style={{ color: kUi.muted, fontSize: 10, fontWeight: 600 }}>LIT</text>
            </view>
        </Frame>
    );
}

export function Hud() {
    const run = useModel("run");
    const playing = () => run()?.phase === "playing";
    const plan = () => run()?.plan ?? "";
    return (
        <Show when={playing()}>
            <view style={{ position: "absolute", left: 0, top: 0, right: 0, bottom: 0 }}>
                {/* Hunters off screen: badges on the edges, under the panels. */}
                <EdgeMarkers />
                <SafeArea style={{ flex: 1, alignItems: "center" }}>
                    <view
                        style={{
                            alignSelf: "stretch",
                            flexDirection: "row",
                            justifyContent: "space-between",
                            alignItems: "flex-start",
                            paddingHorizontal: 12,
                            marginTop: 12,
                        }}
                    >
                        <RoundChip />
                        <view style={{ flexDirection: "row", gap: 8, alignItems: "flex-start" }}>
                            {/* Score, like the balance chip: a muted label over the number. */}
                            <Frame style={{ minWidth: 96, paddingHorizontal: 12, paddingVertical: 7, alignItems: "flex-end" }}>
                                <text style={{ color: kUi.muted, fontSize: 10, fontWeight: 600 }}>SCORE</text>
                                <text
                                    style={{
                                        color: kUi.text,
                                        fontFamily: kFont,
                                        fontSize: 30,
                                        fontWeight: 700,
                                        fontVariant: "tabular-nums",
                                        textShadowColor: kUi.accent,
                                        textShadowBlur: 8,
                                    }}
                                >
                                    {grouped(run()?.score ?? 0)}
                                </text>
                            </Frame>
                            {/* Pause. */}
                            <Frame
                                style={{ width: 48, height: 48, flexDirection: "row", gap: 6, alignItems: "center", justifyContent: "center" }}
                                onPress={() => request("pause")}
                            >
                                <view style={{ width: 5, height: 18, borderRadius: 1.5, backgroundColor: kUi.accent }} />
                                <view style={{ width: 5, height: 18, borderRadius: 1.5, backgroundColor: kUi.accent }} />
                            </Frame>
                        </view>
                    </view>
                    {/* Next turn: the queued premove, the arrow slot empty when none. */}
                    <Frame style={{ width: 64, height: 66, marginTop: 10, alignItems: "center", justifyContent: "center", gap: 2 }}>
                        <view style={{ width: 30, height: 30 }}>
                            <Show when={plan() !== ""}>
                                <image src={`ui/icons/turn_${plan()}.png`} style={{ width: 30, height: 30, tintColor: kUi.accent }} />
                            </Show>
                        </view>
                        <text style={{ color: kUi.muted, fontFamily: kFont, fontSize: 11, fontWeight: 700 }}>NEXT TURN</text>
                    </Frame>
                    {/* Your swipe taken (or refused) at once, at the bottom (engine M32). */}
                    <view style={{ flex: 1 }} />
                    <SwipeIndicator style={{ marginBottom: 18 }} />
                </SafeArea>
                <RoundBanner />
            </view>
        </Show>
    );
}
