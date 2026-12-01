// The run flow's screens: start screen, countdown, pause menu and results. Each is a full-screen
// dark backdrop that takes touches (so swipes don't reach the game behind it) with a card on top.
import { useModel, request, theme, Button, Label, Panel, Show, type ElementProps } from "@robotag/ui";
import { kHunterColors } from "./markers";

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
                padding: theme.space.xl,
                backgroundColor: props.dark ? "#000000d0" : theme.colors.overlay,
            }}
            onPress={() => {}}
        >
            {props.children}
        </view>
    );
}

function Card(props: { children?: ElementProps["children"] }) {
    return (
        <Panel style={{ alignSelf: "stretch", alignItems: "center", gap: theme.space.md, padding: theme.space.xl }}>
            {props.children}
        </Panel>
    );
}

const kRarity: Record<string, string> = {
    common: "#ece6d6",
    uncommon: "#5cf070",
    rare: "#5a9bff",
    legendary: "#ffc23a",
};
const kArtifacts = 5; // code/core/artifacts.cpp artifacts().

const clock = (seconds: number) => `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;

// The hunters' colours in release order (Blinky, Pinky, Inky, Clyde).
const kHunterDots = Object.values(kHunterColors);

// One expedition on the start screen: its name, one line about it, its hunters as dots, Start.
function ExpeditionCard(props: { index: number; title: string; subtitle: string; hunters: number }) {
    return (
        <view
            style={{
                alignSelf: "stretch",
                gap: theme.space.sm,
                padding: theme.space.md,
                borderRadius: 14,
                borderWidth: 1.5,
                borderColor: "#f0c46e80",
                backgroundColor: "#00000040",
            }}
        >
            <view style={{ flexDirection: "row", alignItems: "center", justifyContent: "space-between" }}>
                <Label variant="title">{props.title}</Label>
                <view style={{ flexDirection: "row", gap: 5 }}>
                    {kHunterDots.slice(0, props.hunters).map((color) => (
                        <view style={{ width: 12, height: 12, borderRadius: 6, backgroundColor: color }} />
                    ))}
                </view>
            </view>
            <Label muted>{props.subtitle}</Label>
            <Button
                title="Start"
                style={{ alignSelf: "stretch" }}
                onPress={() => request("play", { expedition: props.index + 1 })}
            />
        </view>
    );
}

export function StartScreen() {
    const run = useModel("run");
    return (
        <Show when={(run()?.phase ?? "menu") === "menu"}>
            <Backdrop>
                <Card>
                    <Label muted>Location</Label>
                    <Label variant="display" style={{ textAlign: "center" }}>
                        Egyptian Pyramid
                    </Label>
                    <Label muted style={{ textAlign: "center" }}>
                        Find an artifact in the labyrinth, take one, and escape through an exit. Beware of fakes and
                        of the hunters.
                    </Label>
                    <Label variant="title">
                        Collection: {String(run()?.collection ?? 0)} / {String(kArtifacts)}
                    </Label>
                    {(run()?.expeditions ?? []).map((x, i) => (
                        <ExpeditionCard index={i} title={x.title} subtitle={x.subtitle} hunters={x.hunters} />
                    ))}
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
                <Label variant="display" style={{ fontSize: 120 }}>
                    {String(run()?.countdown ?? 3)}
                </Label>
            </Backdrop>
        </Show>
    );
}

export function PauseMenu() {
    const run = useModel("run");
    return (
        <Show when={run()?.phase === "paused"}>
            <Backdrop>
                <Card>
                    <Label variant="title">Paused</Label>
                    <Button title="Resume" style={{ alignSelf: "stretch" }} onPress={() => request("resume")} />
                    <Button
                        variant="secondary"
                        title="Restart"
                        style={{ alignSelf: "stretch" }}
                        onPress={() => request("play")}
                    />
                    <Button variant="ghost" title="Menu" style={{ alignSelf: "stretch" }} onPress={() => request("menu")} />
                </Card>
            </Backdrop>
        </Show>
    );
}

export function Results() {
    const run = useModel("run");
    const escaped = () => run()?.outcome === "escaped";
    const carried = () => run()?.carried ?? "";
    return (
        <Show when={run()?.phase === "over"}>
            <Backdrop>
                <Card>
                    <Label muted>{run()?.expeditions?.[(run()?.expedition ?? 1) - 1]?.title ?? ""}</Label>
                    <Label variant="display" color={escaped() ? theme.colors.success : theme.colors.danger}>
                        {escaped() ? "Escaped!" : "Lost!"}
                    </Label>
                    <Show when={!escaped() && (run()?.caught_by ?? "") !== ""}>
                        <Label muted>caught by {run()?.caught_by ?? ""}</Label>
                    </Show>
                    <Show
                        when={carried() !== ""}
                        fallback={<Label muted>No artifact</Label>}
                    >
                        <view style={{ alignItems: "center", gap: 6, opacity: escaped() ? 1 : 0.45 }}>
                            <view
                                style={{
                                    width: 84,
                                    height: 84,
                                    borderRadius: 42,
                                    borderColor: kRarity[run()?.carried_rarity || "common"],
                                    borderWidth: 3,
                                    alignItems: "center",
                                    justifyContent: "center",
                                }}
                            >
                                <image src={`ui/icons/artifact_${run()?.carried_icon}.png`} style={{ width: 66, height: 66 }} />
                            </view>
                            <Label variant="title" color={kRarity[run()?.carried_rarity || "common"]}>
                                {carried()}
                            </Label>
                            <Label muted>{(run()?.carried_rarity ?? "").toUpperCase()}</Label>
                        </view>
                        <Show when={escaped() && (run()?.new_artifact ?? false)}>
                            <Label variant="title" color={theme.colors.warning}>
                                New in your collection!
                            </Label>
                        </Show>
                        <Show when={!escaped()}>
                            <Label muted>The artifact is lost.</Label>
                        </Show>
                    </Show>
                    <Label muted>
                        Time {clock(run()?.time ?? 0)} · Collection {String(run()?.collection ?? 0)} / {String(kArtifacts)}
                    </Label>
                    <Button title="Play Again" style={{ alignSelf: "stretch" }} onPress={() => request("play")} />
                    <Button variant="ghost" title="Menu" style={{ alignSelf: "stretch" }} onPress={() => request("menu")} />
                </Card>
            </Backdrop>
        </Show>
    );
}
