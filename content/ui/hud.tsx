// The HUD in play, in the tunnels' style (dark bronze plates with gold rims): the score at the
// top centre with a coin, a round pause button in the top right corner, the next turn (the
// premove queued for the next intersection) in a round plate under the score, and the
// off-screen hunters' badges on the screen edges under them (markers.tsx, docs/markers.md).
// The expedition's artifact (docs/artifacts.md): a round slot right of the score holds the
// carried artifact (its picture in a ring of its rarity colour); parked at an artifact, a panel
// at the bottom shows its name and rarity with the Take button; a fake shows "A fake!".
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
    coin: "#ffcd28",
    coinLine: "#784c0a",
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

// The carried artifact: an empty dim slot, or its picture in a ring of its rarity colour.
function ArtifactSlot() {
    const run = useModel("run");
    const carried = () => run()?.carried ?? "";
    return (
        <view style={{ width: 46, height: 46, alignItems: "center", justifyContent: "center" }}>
            <Plate width={46} height={46} style={{ opacity: carried() ? 1 : 0.55 }}>
                <Show when={carried() !== ""}>
                    <view
                        style={{
                            position: "absolute",
                            left: 4,
                            top: 4,
                            right: 4,
                            bottom: 4,
                            borderRadius: 19,
                            borderColor: kRarity[run()?.carried_rarity ?? "common"],
                            borderWidth: 2.5,
                        }}
                    />
                    <image src={`ui/icons/artifact_${run()?.carried_icon}.png`} style={{ width: 32, height: 32 }} />
                </Show>
            </Plate>
        </view>
    );
}

// Parked at a pedestal: the artifact's name and rarity and the Take button, or why not.
function TakePanel() {
    const run = useModel("run");
    const offer = () => run()?.offer ?? "";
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
                    <Plate
                        width={150}
                        height={48}
                        pressed={pressed()}
                        style={{ marginTop: 4 }}
                        onPressIn={() => setPressed(true)}
                        onPressOut={() => setPressed(false)}
                        onPress={() => request("take")}
                    >
                        <text style={{ color: kStyle.rim, fontSize: 20, fontWeight: 700 }}>TAKE</text>
                    </Plate>
                </view>
            </Show>
            <Show when={offer() === "" && (run()?.blocked ?? false)}>
                <Plate width={270} height={44}>
                    <text style={{ color: kStyle.label, fontSize: 14, fontWeight: 600 }}>One artifact per expedition</text>
                </Plate>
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
                    {/* Score: a gold coin and the number; the carried artifact's slot right of it. */}
                    <view style={{ flexDirection: "row", alignItems: "center", gap: 10, marginTop: theme.space.lg + 4 }}>
                    <view style={{ width: 46 }} />
                    <Plate width={124} height={46} style={{ flexDirection: "row", gap: 12 }}>
                        <view
                            style={{
                                width: 22,
                                height: 22,
                                borderRadius: 11,
                                backgroundColor: kStyle.coin,
                                borderColor: kStyle.coinLine,
                                borderWidth: 1.5,
                                alignItems: "center",
                                justifyContent: "center",
                            }}
                        >
                            <view style={{ width: 12, height: 12, borderRadius: 6, borderColor: "#c88c14", borderWidth: 1 }} />
                        </view>
                        <text style={{ color: kStyle.text, fontSize: 26, fontWeight: 600 }}>{String(run()?.score ?? 0)}</text>
                    </Plate>
                    <ArtifactSlot />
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
