// The HUD in play, in the tunnels' style (dark bronze plates with gold rims): the carried
// artifact at the top centre (its picture in a ring of its rarity colour and its name, or "No
// artifact"; the robot doesn't show it), a round pause button in the top right corner, the next turn (the premove queued
// for the next intersection) in a round plate under it, and the off-screen hunters' badges on
// the screen edges (markers.tsx, docs/markers.md). Panels at the bottom: parked at an artifact,
// its name and rarity with the Take button, or Swap while carrying one (docs/artifacts.md); a fake shows "A fake!"; parked
// at an exit empty-handed, "Leave without an artifact?" (docs/run-flow.md).
// Touches outside the buttons pass through to the game (swipes).
import { useModel, request, theme, SafeArea, Show, createSignal, type ElementProps } from "@robotag/ui";
import { EdgeMarkers } from "./markers";

const kStyle = {
    plate: "#22160ce6", // Dark bronze.
    platePressed: "#4a3214f0",
    rim: "#f0c46e", // Gold.
    rimInner: "#6e4a1c", // Dark gold line inside the rim.
    text: "#ffecbe",
    label: "#ebd2a0",
    turn: "#46e1cd", // Turquoise, like the map's rails.
    fake: "#ff8a6a",
};

// The rarity colours (code/core/artifacts.cpp rarity_color, as sRGB).
const kRarity: Record<string, string> = {
    common: "#ece6d6",
    uncommon: "#5cf070",
    rare: "#5a9bff",
    legendary: "#ffc23a",
};
const rarityName = (r: string) => r.toUpperCase();

// The carried artifact: its picture in a ring of its rarity colour and its name; dim when none.
function ArtifactPlate() {
    const run = useModel("run");
    const carried = () => run()?.carried ?? "";
    const color = () => kRarity[run()?.carried_rarity || "common"];
    return (
        <Plate width={210} height={46} style={{ flexDirection: "row", gap: 10, paddingLeft: 6, justifyContent: "flex-start" }}>
            <view
                style={{
                    width: 36,
                    height: 36,
                    borderRadius: 18,
                    borderColor: carried() ? color() : kStyle.rimInner,
                    borderWidth: 2.5,
                    alignItems: "center",
                    justifyContent: "center",
                }}
            >
                <Show when={carried() !== ""}>
                    <image src={`ui/icons/artifact_${run()?.carried_icon}.png`} style={{ width: 28, height: 28 }} />
                </Show>
            </view>
            <Show
                when={carried() !== ""}
                fallback={<text style={{ color: kStyle.label, fontSize: 14, fontWeight: 600, opacity: 0.6 }}>No artifact</text>}
            >
                <text style={{ color: color(), fontSize: 15, fontWeight: 700 }}>{carried()}</text>
            </Show>
        </Plate>
    );
}

// Parked at a pedestal: the artifact's name and rarity and the Take button; carrying one, the
// Swap button (the carried one stays on this pedestal, docs/artifacts.md).
function TakePanel() {
    const run = useModel("run");
    const offer = () => run()?.offer ?? "";
    const swap = () => run()?.swap ?? false;
    const color = () => kRarity[run()?.offer_rarity ?? "common"];
    const [pressed, setPressed] = createSignal(false);
    return (
        <view style={{ position: "absolute", left: 0, right: 0, bottom: 96, alignItems: "center" }}>
            <Show when={offer() !== ""}>
                <view
                    style={{
                        alignItems: "center",
                        gap: 8,
                        paddingTop: 12,
                        paddingBottom: 14,
                        paddingLeft: 22,
                        paddingRight: 22,
                        borderRadius: 18,
                        backgroundColor: kStyle.plate,
                        borderColor: color(),
                        borderWidth: 2,
                    }}
                >
                    <text style={{ color: color(), fontSize: 11, fontWeight: 700 }}>{rarityName(run()?.offer_rarity ?? "")}</text>
                    <text style={{ color: kStyle.text, fontSize: 20, fontWeight: 600 }}>{offer()}</text>
                    <Show when={swap()}>
                        <text style={{ color: kStyle.label, fontSize: 13 }}>{`Leave your ${run()?.carried ?? ""} here`}</text>
                    </Show>
                    <Plate
                        width={150}
                        height={48}
                        pressed={pressed()}
                        style={{ marginTop: 4 }}
                        onPressIn={() => setPressed(true)}
                        onPressOut={() => setPressed(false)}
                        onPress={() => request(swap() ? "swap" : "take")}
                    >
                        <text style={{ color: kStyle.rim, fontSize: 20, fontWeight: 700 }}>{swap() ? "SWAP" : "TAKE"}</text>
                    </Plate>
                </view>
            </Show>
            <Show when={run()?.exit_offer ?? false}>
                <view
                    style={{
                        alignItems: "center",
                        gap: 6,
                        paddingTop: 12,
                        paddingBottom: 14,
                        paddingLeft: 22,
                        paddingRight: 22,
                        borderRadius: 18,
                        backgroundColor: kStyle.plate,
                        borderColor: kStyle.rim,
                        borderWidth: 2,
                    }}
                >
                    <text style={{ color: kStyle.rim, fontSize: 11, fontWeight: 700 }}>EXIT</text>
                    <text style={{ color: kStyle.text, fontSize: 17, fontWeight: 600 }}>Leave without an artifact?</text>
                    <Plate width={150} height={48} style={{ marginTop: 4 }} onPress={() => request("escape")}>
                        <text style={{ color: kStyle.rim, fontSize: 20, fontWeight: 700 }}>LEAVE</text>
                    </Plate>
                </view>
            </Show>
            <Show when={offer() === "" && (run()?.fake ?? "") !== ""}>
                <view
                    style={{
                        alignItems: "center",
                        gap: 4,
                        paddingTop: 10,
                        paddingBottom: 12,
                        paddingLeft: 22,
                        paddingRight: 22,
                        borderRadius: 18,
                        backgroundColor: kStyle.plate,
                        borderColor: kStyle.fake,
                        borderWidth: 2,
                    }}
                >
                    <text style={{ color: kStyle.fake, fontSize: 22, fontWeight: 700 }}>A FAKE!</text>
                    <text style={{ color: kStyle.label, fontSize: 13 }}>{`Just a copy of the ${run()?.fake ?? ""}`}</text>
                </view>
            </Show>
        </view>
    );
}

// A plate: dark bronze with a gold rim and a thin dark-gold line inside it.
function Plate(props: ElementProps & { width: number; height: number; pressed?: boolean }) {
    const r = props.height / 2;
    return (
        <view
            style={{
                width: props.width,
                height: props.height,
                borderRadius: r,
                backgroundColor: props.pressed ? kStyle.platePressed : kStyle.plate,
                borderColor: kStyle.rim,
                borderWidth: 2,
                alignItems: "center",
                justifyContent: "center",
                ...props.style,
            }}
            onPress={props.onPress}
            onPressIn={props.onPressIn}
            onPressOut={props.onPressOut}
        >
            <view
                style={{
                    position: "absolute",
                    left: 3,
                    top: 3,
                    right: 3,
                    bottom: 3,
                    borderRadius: r - 3,
                    borderColor: kStyle.rimInner,
                    borderWidth: 1,
                    pointerEvents: "none",
                }}
            />
            {props.children}
        </view>
    );
}

export function Hud() {
    const run = useModel("run");
    const playing = () => run()?.phase === "playing";
    const plan = () => run()?.plan ?? "";
    return (
        <Show when={playing()}>
            <view style={{ position: "absolute", left: 0, top: 0, right: 0, bottom: 0 }}>
                {/* Hunters off screen: badges on the edges, under the plates. */}
                <EdgeMarkers />
                <SafeArea style={{ flex: 1, alignItems: "center" }}>
                    {/* The carried artifact. */}
                    <view style={{ marginTop: theme.space.lg + 4 }}>
                        <ArtifactPlate />
                    </view>
                    {/* Next turn: the queued premove, empty plate when none. */}
                    <view style={{ alignItems: "center", gap: 3, marginTop: 12 }}>
                        <Plate width={50} height={50}>
                            <Show when={plan() !== ""}>
                                <image src={`ui/icons/turn_${plan()}.png`} style={{ width: 30, height: 30, tintColor: kStyle.turn }} />
                            </Show>
                        </Plate>
                        <text style={{ color: kStyle.label, fontSize: 9, fontWeight: 600 }}>NEXT TURN</text>
                    </view>
                    {/* Pause: top right. */}
                    <Plate
                        width={50}
                        height={50}
                        style={{ position: "absolute", top: theme.space.lg, right: theme.space.lg, flexDirection: "row", gap: 6 }}
                        onPress={() => request("pause")}
                    >
                        <view style={{ width: 5, height: 18, borderRadius: 1.5, backgroundColor: kStyle.rim }} />
                        <view style={{ width: 5, height: 18, borderRadius: 1.5, backgroundColor: kStyle.rim }} />
                    </Plate>
                    <TakePanel />
                </SafeArea>
            </view>
        </Show>
    );
}
