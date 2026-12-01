// The run flow's screens: start screen, countdown, pause menu and results. Each is a full-screen
// dark backdrop that takes touches (so swipes don't reach the game behind it) with a card on top.
import {
    useModel,
    request,
    theme,
    Button,
    Label,
    Panel,
    ProgressBar,
    Show,
    createSignal,
    type ElementProps,
} from "@robotag/ui";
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

// Shared between the expedition select and the collection screen (client-side only).
const [collectionOpen, setCollectionOpen] = createSignal(false);

// Location 2: locked until the collection is worth `unlock_points`; unlocked it is "coming
// soon" (docs/expedition.md "Unlocks"). A tap shows why.
function Location2Card() {
    const run = useModel("run");
    const [note, setNote] = createSignal(false);
    const open = () => run()?.location2 ?? false;
    const need = () => run()?.unlock_points ?? 4;
    const have = () => run()?.points ?? 0;
    return (
        <view
            style={{
                alignSelf: "stretch",
                gap: 6,
                padding: theme.space.md,
                borderRadius: 14,
                borderWidth: 1.5,
                borderColor: open() ? "#f0c46e80" : "#ffffff30",
                backgroundColor: "#00000040",
                opacity: open() ? 1 : 0.75,
            }}
            onPress={() => setNote(!note())}
        >
            <view style={{ flexDirection: "row", alignItems: "center", justifyContent: "space-between" }}>
                <Label variant="title">Location 2</Label>
                <Label muted>{open() ? "UNLOCKED" : "LOCKED"}</Label>
            </view>
            <Show
                when={open()}
                fallback={
                    <view style={{ gap: 6 }}>
                        <Label muted>
                            {`${need()} points to unlock · you have ${have()}`}
                        </Label>
                        <ProgressBar value={have() / need()} color="#f0c46e" />
                    </view>
                }
            >
                <Label muted>A new place to explore.</Label>
            </Show>
            <Show when={note()}>
                <Label color={theme.colors.warning}>
                    {open() ? "Coming soon!" : "Escape with artifacts to earn points: Common 1, Uncommon 2, Rare 4, Legendary 8."}
                </Label>
            </Show>
        </view>
    );
}

// The expedition select (milestone E5): the Egyptian Pyramid with its expeditions, the locked
// Location 2, and the collection (opens the collection screen).
export function StartScreen() {
    const run = useModel("run");
    return (
        <Show when={(run()?.phase ?? "menu") === "menu" && !collectionOpen()}>
            <Backdrop>
                <Card>
                    <Label muted>Choose an expedition</Label>
                    <Label variant="display" style={{ textAlign: "center" }}>
                        Egyptian Pyramid
                    </Label>
                    <Label muted style={{ textAlign: "center" }}>
                        Take one artifact and escape through an exit. Beware of fakes and of the hunters.
                    </Label>
                    {(run()?.expeditions ?? []).map((x, i) => (
                        <ExpeditionCard index={i} title={x.title} subtitle={x.subtitle} hunters={x.hunters} />
                    ))}
                    <Location2Card />
                    <Button
                        variant="secondary"
                        title={`Collection ${run()?.collection ?? 0} / ${kArtifacts} · ${run()?.points ?? 0} points`}
                        style={{ alignSelf: "stretch" }}
                        onPress={() => setCollectionOpen(true)}
                    />
                </Card>
            </Backdrop>
        </Show>
    );
}

// The collection screen: the five artifacts in rarity rings; missing ones as dark silhouettes
// with "???"; the points and the way to Location 2.
export function CollectionScreen() {
    const run = useModel("run");
    return (
        <Show when={(run()?.phase ?? "menu") === "menu" && collectionOpen()}>
            <Backdrop>
                <Card>
                    <Label variant="display">Collection</Label>
                    <Label muted>
                        {`${run()?.collection ?? 0} / ${kArtifacts} artifacts · ${run()?.points ?? 0} points`}
                    </Label>
                    {(run()?.artifacts ?? []).map((a) => (
                        <view style={{ alignSelf: "stretch", flexDirection: "row", alignItems: "center", gap: theme.space.md }}>
                            <view
                                style={{
                                    width: 64,
                                    height: 64,
                                    borderRadius: 32,
                                    borderColor: kRarity[a.rarity],
                                    borderWidth: 3,
                                    backgroundColor: a.owned ? "#00000000" : "#d8c8a830",
                                    alignItems: "center",
                                    justifyContent: "center",
                                    opacity: a.owned ? 1 : 0.7,
                                }}
                            >
                                <image
                                    src={`ui/icons/artifact_${a.id}.png`}
                                    style={{ width: 50, height: 50, tintColor: a.owned ? "#ffffff" : "#000000" }}
                                />
                            </view>
                            <view style={{ flex: 1, gap: 2 }}>
                                <Label variant="title" color={a.owned ? kRarity[a.rarity] : undefined}>
                                    {a.owned ? a.name : "???"}
                                </Label>
                                <Label muted>{a.rarity.toUpperCase()}</Label>
                            </view>
                            <Label muted>{`${a.points} pt`}</Label>
                        </view>
                    ))}
                    <Label muted style={{ textAlign: "center" }}>
                        {run()?.location2
                            ? "Location 2 is unlocked."
                            : `Location 2 unlocks at ${run()?.unlock_points ?? 4} points.`}
                    </Label>
                    <Button title="Back" style={{ alignSelf: "stretch" }} onPress={() => setCollectionOpen(false)} />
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
                        Time {clock(run()?.time ?? 0)} · Collection {String(run()?.collection ?? 0)} / {String(kArtifacts)} ·{" "}
                        {String(run()?.points ?? 0)} points
                    </Label>
                    <Label muted>
                        {`${run()?.distance ?? 0} m driven · dead ends ${run()?.dead_ends ?? 0} / ${run()?.dead_ends_total ?? 0} · fakes found ${run()?.fakes_found ?? 0}`}
                    </Label>
                    <Button title="Play Again" style={{ alignSelf: "stretch" }} onPress={() => request("play")} />
                    <Button variant="ghost" title="Menu" style={{ alignSelf: "stretch" }} onPress={() => request("menu")} />
                </Card>
            </Backdrop>
        </Show>
    );
}
