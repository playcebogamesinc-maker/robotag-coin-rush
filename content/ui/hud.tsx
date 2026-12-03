// The HUD in play, minimal (Vlad, Dec 3 2026): only three things on top of the game.
//   - Top left: a small glass panel: the round, how much of it is done in per cent in the
//     round's colour (the colour the platforms and the ceiling strips light up in) and a
//     segmented bar.
//   - Top centre: the next turn (the premove queued for the next intersection) as a bare
//     arrow, a little see-through; nothing when no turn is queued.
//   - Top right: pause, a square glass button.
// The hunters' badges (markers.tsx, docs/markers.md) ride on the screen edges and over the
// robots. Touches outside the pause button pass through to the game (swipes).
import { useModel, request, SafeArea, Show } from "@robotag/ui";
import { EdgeMarkers } from "./markers";
import { Display, Kicker, Panel, PauseGlyph, SegmentBar, SquareButton, roundColor } from "./style";

// Per cent of this round's platforms lit (0-100, rounded down: 100 only when all are).
export function roundPercent(platforms: number, left: number): number {
    if (platforms <= 0) return 0;
    return Math.floor(((platforms - left) / platforms) * 100);
}

// The round's block: a glass panel with "ROUND 2", the per cent in the round's colour and a
// slim ten-segment bar under it.
function Progress() {
    const run = useModel("run");
    const level = () => run()?.level ?? 1;
    const percent = () => roundPercent(run()?.platforms ?? 0, run()?.coins_left ?? 0);
    return (
        <Panel style={{ width: 112, gap: 2 }}>
            <Kicker text={`Round ${level()}/5`} size={12} />
            <view style={{ flexDirection: "row", alignItems: "flex-start" }}>
                <Display
                    text={String(percent())}
                    size={38}
                    color={roundColor(level())}
                    glow
                    style={{ lineHeight: 38, transition: "color:0.4" }}
                />
                <Display
                    text="%"
                    size={18}
                    color={roundColor(level())}
                    glow
                    style={{ marginTop: 4, marginLeft: 2, transition: "color:0.4" }}
                />
            </view>
            <SegmentBar value={percent() / 100} color={roundColor(level())} style={{ marginTop: 4 }} />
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
                {/* Hunters off screen: badges on the edges. */}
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
                        <Progress />
                        <NextTurn />
                        <view style={{ minWidth: 112, alignItems: "flex-end" }}>
                            <SquareButton onPress={() => request("pause")}>
                                <PauseGlyph />
                            </SquareButton>
                        </view>
                    </view>
                </SafeArea>
            </view>
        </Show>
    );
}
