// The HUD in play, in the tunnels' style (dark bronze plates with gold rims): the score at the
// top centre with a coin, a round pause button in the top right corner, the next turn (the
// premove queued for the next intersection) in a round plate under the score, and a big round
// map button raised above the bottom edge so a thumb finds it. Holding the map button shows the
// map (map.tsx) over the HUD until it is let go: the HUD stays, dimmed by the map's backdrop;
// the robot keeps driving but takes no input meanwhile (docs/map.md). Touches outside the
// buttons pass through to the game (swipes).
import { useModel, request, theme, SafeArea, Show, type ElementProps } from "@robotag/ui";
import { MapView } from "./map";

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
};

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
    const mapOpen = () => playing() && run()?.map_open === true;
    const plan = () => run()?.plan ?? "";
    return (
        <Show when={playing()}>
            <view style={{ position: "absolute", left: 0, top: 0, right: 0, bottom: 0 }}>
                <SafeArea style={{ flex: 1, alignItems: "center" }}>
                    {/* Score: a gold coin and the number. */}
                    <Plate width={124} height={46} style={{ flexDirection: "row", gap: 12, marginTop: theme.space.lg + 4 }}>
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
                </SafeArea>
                {/* Map: a big round button, raised from the bottom edge. */}
                <SafeArea
                    edges={["left", "right", "bottom"]}
                    style={{ position: "absolute", left: 0, right: 0, bottom: 0, alignItems: "center" }}
                >
                    <Plate
                        width={84}
                        height={84}
                        pressed={mapOpen()}
                        style={{ marginBottom: 56 }}
                        onPressIn={() => request("map_open")}
                        onPressOut={() => request("map_close")}
                    >
                        <text style={{ color: kStyle.text, fontSize: 20, fontWeight: 600 }}>MAP</text>
                    </Plate>
                </SafeArea>
                {/* The map goes over everything above: its backdrop dims the HUD. */}
                <MapView open={mapOpen()} />
            </view>
        </Show>
    );
}
