// First-race hints (roadmap M2, Dec 13 2026). The game code decides when each shows (the run
// model's `hint`) and remembers on the device which ones you have done, so each goes away for
// good once you have done what it says:
//   - "swipe": at the start of your first race, low on the screen: the goal in one line and
//     "SWIPE TO TURN" between two chevrons, a finger dot sliding left and right. Gone at your
//     first swipe.
//   - "early": coming up to a crossing with no turn queued, under the next-turn arrow's place:
//     a dashed ghost arrow and "SWIPE BEFORE THE CROSSING". Gone once a swipe queues a turn
//     before a crossing.
// Touches pass through (the hints never take a swipe).
import { keyframes, useModel, SafeArea, Show } from "@robotag/ui";
import { kFont, kUi } from "./style";

// The finger dot: left, centre, right, centre.
const kSlide = keyframes(
    { 0: { translateX: -34 }, 0.4: { translateX: 34 }, 0.5: { translateX: 34 }, 0.9: { translateX: -34 }, 1: { translateX: -34 } },
    { duration: 1.6, repeat: "infinite" },
);
const kBob = keyframes({ 0: { translateY: 0 }, 0.5: { translateY: -5 }, 1: { translateY: 0 } }, { duration: 1.0, repeat: "infinite" });

function Chevron(props: { left?: boolean }) {
    // Two short bars at right angles: "<" or ">".
    const flip = () => (props.left ? -1 : 1);
    return (
        <view style={{ width: 14, height: 20 }}>
            <view style={{ position: "absolute", left: 1, top: 4, width: 12, height: 3, borderRadius: 2, backgroundColor: kUi.white, rotate: 45 * flip() }} />
            <view style={{ position: "absolute", left: 1, top: 13, width: 12, height: 3, borderRadius: 2, backgroundColor: kUi.white, rotate: -45 * flip() }} />
        </view>
    );
}

function SwipeHint() {
    return (
        <view style={{ position: "absolute", left: 0, right: 0, bottom: 120, alignItems: "center", pointerEvents: "none" }}>
            <view
                style={{
                    alignItems: "center",
                    gap: 10,
                    paddingHorizontal: 22,
                    paddingVertical: 14,
                    borderRadius: 18,
                    backgroundColor: kUi.glass,
                    borderColor: kUi.line,
                    borderWidth: 1,
                    transition: "opacity:0.3 transform:0.4",
                    transitionEasing: "spring",
                    enter: { opacity: 0, translateY: 16 },
                    exit: { opacity: 0, scale: 0.9 },
                }}
            >
                <text style={{ color: kUi.muted, fontFamily: kFont, fontSize: 13, fontWeight: 600 }}>GRAB MORE COINS THAN THE BOT</text>
                <view style={{ flexDirection: "row", alignItems: "center", gap: 12 }}>
                    <Chevron left />
                    <text style={{ color: kUi.white, fontFamily: kFont, fontSize: 24, fontWeight: 700 }}>SWIPE TO TURN</text>
                    <Chevron />
                </view>
                {/* The track the finger slides along, the finger on it. */}
                <view style={{ width: 96, height: 22, alignItems: "center", justifyContent: "center" }}>
                    <view style={{ position: "absolute", left: 0, right: 0, top: 10, height: 2, borderRadius: 1, backgroundColor: kUi.line }} />
                    <view
                        style={{
                            width: 22,
                            height: 22,
                            borderRadius: 11,
                            backgroundColor: kUi.white,
                            shadowColor: "#ffffffaa",
                            shadowBlur: 12,
                            animation: kSlide,
                        }}
                    />
                </view>
            </view>
        </view>
    );
}

// A dashed outline of the up arrow, where the next-turn arrow appears.
function GhostArrow() {
    const dash = (left: number, top: number, w: number, h: number, rotate = 0) => (
        <view style={{ position: "absolute", left, top, width: w, height: h, borderRadius: 1, backgroundColor: "#ffffffb3", rotate }} />
    );
    return (
        <view style={{ width: 56, height: 56, animation: kBob }}>
            {dash(25, 22, 6, 7)}
            {dash(25, 33, 6, 7)}
            {dash(25, 44, 6, 7)}
            {dash(13, 13, 16, 5, -45)}
            {dash(27, 13, 16, 5, 45)}
        </view>
    );
}

function EarlyHint() {
    return (
        <view style={{ position: "absolute", left: 0, right: 0, top: 8, alignItems: "center", pointerEvents: "none" }}>
            <GhostArrow />
            {/* A thin line from the card up to the arrow's place, under the race panel. */}
            <view style={{ width: 2, height: 30, borderRadius: 1, backgroundColor: "#ffffff80" }} />
            <view
                style={{
                    alignItems: "center",
                    gap: 2,
                    paddingHorizontal: 16,
                    paddingVertical: 10,
                    borderRadius: 14,
                    backgroundColor: kUi.glass,
                    borderColor: kUi.line,
                    borderWidth: 1,
                    transition: "opacity:0.3 transform:0.4",
                    transitionEasing: "spring",
                    enter: { opacity: 0, translateY: -10 },
                    exit: { opacity: 0, scale: 0.9 },
                }}
            >
                <text style={{ color: kUi.white, fontFamily: kFont, fontSize: 18, fontWeight: 700 }}>SWIPE BEFORE THE CROSSING</text>
                <text style={{ color: kUi.muted, fontFamily: kFont, fontSize: 13, fontWeight: 600 }}>YOUR TURN WAITS UP HERE</text>
            </view>
        </view>
    );
}

export function Hints() {
    const run = useModel("run");
    const hint = () => (run()?.phase === "playing" ? (run()?.hint ?? "") : "");
    return (
        <SafeArea style={{ position: "absolute", left: 0, top: 0, right: 0, bottom: 0, pointerEvents: "none" }}>
            <view style={{ flex: 1, pointerEvents: "none" }}>
                <Show when={hint() === "swipe"}>
                    <SwipeHint />
                </Show>
                <Show when={hint() === "early"}>
                    <EarlyHint />
                </Show>
            </view>
        </SafeArea>
    );
}
