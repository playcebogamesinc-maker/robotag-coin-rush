// The hold-to-view map (docs/map.md, docs/gameplay.md "HUD and map"): a see-through overlay
// map in the tunnels' style while the map button is held, drawn over a dark backdrop that dims
// the game and the HUD (the HUD stays, only darker). North up; the map pans so the player's
// arrow stays in the centre. Corridors are a faint sand wash, walls gold outlines with a dark
// inner edge and a soft glow, rails one turquoise line; the coins still out are dots in the
// level's colour, robots arrowheads pointing the way they drive (player white with a ring,
// hunters in their own colours). Drawn from three models the game code sends
// (code/core/coin_rush.cpp): "map" (the layout, once), "map_coins" (on pickups) and "map_live"
// (positions, only while the map is open). It never takes touches.
import { useModel, Index, Show } from "@robotag/ui";

// dp per metre on the map (the screen is 390 dp wide; the maze with its walls ~62 m).
const kScale = 7;

const kColors = {
    backdrop: "#0a0704d1", // ~80 % dark: the game and HUD only just show through.
    floor: "#ffe1a04a", // Sand wash over the corridors.
    wallFill: "#0d0905f2", // Walls: darker than the corridors.
    wallLine: "#f0c46e", // Carved gold edge.
    wallGlow: "#f0c46e33",
    wallShade: "#0a060280", // Dark inner edge: the outline reads over bright tunnels.
    rail: "#46e1cd",
    coinLine: "#5a3705",
    player: "#fffcf0",
};
// Coin colour per level (content/materials/coin_*.material.json).
const kLevelColors = ["#ffd232", "#33f24d", "#3380ff", "#ff2619", "#b840ff"];
// Hunter colours (content/materials/hunter_*.material.json), by entity name.
const kHunterColors: Record<string, string> = {
    Blinky: "#eb281e",
    Pinky: "#ff8cbf",
    Inky: "#1ad9e6",
    Clyde: "#ff8c1a",
};
// Arrowhead image for a heading (map axes): content/ui/icons/marker_<k>.png, k * 45 degrees
// clockwise from east (made by tools/map_icons.py; the UI can't rotate images).
function marker(hx: number, hz: number): string {
    const k = (Math.round(Math.atan2(hz, hx) / (Math.PI / 4)) + 8) % 8;
    return `ui/icons/marker_${k}.png`;
}

declare module "@robotag/ui" {
    interface Models {
        // Map coordinates: metres from the map's north-west corner, x east, z south.
        map: {
            width: number;
            depth: number;
            walls: [number, number, number, number][];
            rails: [number, number, number, number, number][]; // Last: 1 = a round dot.
            coins: [number, number][];
        };
        map_coins: { level: number; out: string }; // out[i] = "1": coin i is still there.
        map_live: {
            x: number;
            z: number;
            hx: number; // The way the player faces (unit vector, map axes).
            hz: number;
            hunters: { name: string; x: number; z: number; hx: number; hz: number }[];
        };
    }
}

function Rect(props: { r: number[]; grow?: number; fill?: string; line?: string; width?: number; radius?: number }) {
    const g = props.grow ?? 0; // dp outward (negative = inward).
    return (
        <view
            style={{
                position: "absolute",
                left: props.r[0] * kScale - g,
                top: props.r[1] * kScale - g,
                width: Math.max(1, (props.r[2] - props.r[0]) * kScale + 2 * g),
                height: Math.max(1, (props.r[3] - props.r[1]) * kScale + 2 * g),
                backgroundColor: props.fill ?? "transparent",
                borderColor: props.line ?? "transparent",
                borderWidth: props.line ? (props.width ?? 1.5) : 0,
                borderRadius: props.radius ?? 0,
            }}
        />
    );
}

// A round dot of `size` dp centred on map point (x, z).
function Dot(props: { x: number; z: number; size: number; color: string; line?: string; width?: number }) {
    return (
        <view
            style={{
                position: "absolute",
                left: props.x * kScale - props.size / 2,
                top: props.z * kScale - props.size / 2,
                width: props.size,
                height: props.size,
                borderRadius: props.size / 2,
                backgroundColor: props.color,
                borderColor: props.line ?? "transparent",
                borderWidth: props.line ? (props.width ?? 1) : 0,
            }}
        />
    );
}

// A robot: an arrowhead of `size` dp pointing (hx, hz), tinted, over a soft glow.
function Robot(props: { x: number; z: number; hx: number; hz: number; size: number; color: string; ring?: boolean }) {
    return (
        <>
            <Dot x={props.x} z={props.z} size={props.size * 1.6} color={props.color + "40"} />
            <Show when={props.ring}>
                <Dot x={props.x} z={props.z} size={props.size * 1.45} color="transparent" line={props.color + "c8"} width={1.5} />
            </Show>
            <image
                src={marker(props.hx, props.hz)}
                style={{
                    position: "absolute",
                    left: props.x * kScale - props.size / 2,
                    top: props.z * kScale - props.size / 2,
                    width: props.size,
                    height: props.size,
                    tintColor: props.color,
                }}
            />
        </>
    );
}

export function MapView(props: { open: boolean }) {
    const map = useModel("map");
    const coins = useModel("map_coins");
    const live = useModel("map_live");
    const coinColor = () => kLevelColors[(coins()?.level ?? 1) - 1] ?? kLevelColors[0];
    // The outer wall's inner edge: the floor wash stops there.
    const inner = () => {
        const m = map();
        if (!m) return [0, 0, 0, 0];
        let x0 = 0, z0 = 0, x1 = m.width, z1 = m.depth;
        for (const w of m.walls) {
            if (w[2] - w[0] > m.width * 0.9) {
                if (w[1] < m.depth / 2) z0 = Math.max(z0, w[3]);
                else z1 = Math.min(z1, w[1]);
            } else if (w[3] - w[1] > m.depth * 0.9) {
                if (w[0] < m.width / 2) x0 = Math.max(x0, w[2]);
                else x1 = Math.min(x1, w[0]);
            }
        }
        return [x0, z0, x1, z1];
    };
    return (
        <Show when={props.open && map()}>
            <view
                style={{
                    position: "absolute",
                    left: 0,
                    top: 0,
                    right: 0,
                    bottom: 0,
                    backgroundColor: kColors.backdrop,
                    overflow: "hidden",
                    pointerEvents: "none",
                }}
            >
                {/* The map, its top-left corner on the screen's centre, moved back by the
                    player's position: the player is always in the centre. */}
                <view
                    style={{
                        position: "absolute",
                        left: "50%",
                        top: "50%",
                        width: (map()?.width ?? 0) * kScale,
                        height: (map()?.depth ?? 0) * kScale,
                        translateX: -(live()?.x ?? (map()?.width ?? 0) / 2) * kScale,
                        translateY: -(live()?.z ?? (map()?.depth ?? 0) / 2) * kScale,
                        transition: "transform:0.06",
                    }}
                >
                    <Rect r={inner()} fill={kColors.floor} />
                    <Index each={map()?.walls ?? []}>
                        {(r) => (
                            <>
                                <Rect r={r()} grow={2} line={kColors.wallGlow} width={2} radius={3} />
                                <Rect r={r()} fill={kColors.wallFill} line={kColors.wallLine} width={2} radius={1} />
                                <Rect r={r()} grow={-2} line={kColors.wallShade} width={3} />
                            </>
                        )}
                    </Index>
                    <Index each={map()?.rails ?? []}>
                        {(r) => <Rect r={r()} fill={kColors.rail} radius={r()[4] === 1 ? kScale : 0} />}
                    </Index>
                    <Index each={map()?.coins ?? []}>
                        {(c, i) => (
                            <Show when={coins()?.out[i] !== "0"}>
                                <Dot x={c()[0]} z={c()[1]} size={6} color={coinColor()} line={kColors.coinLine} />
                            </Show>
                        )}
                    </Index>
                    <Index each={live()?.hunters ?? []}>
                        {(h) => (
                            <Robot x={h().x} z={h().z} hx={h().hx ?? 0} hz={h().hz ?? -1} size={18} color={kHunterColors[h().name] ?? "#ffffff"} />
                        )}
                    </Index>
                </view>
                {/* The player: always in the centre, a white arrow with a ring. */}
                <view style={{ position: "absolute", left: "50%", top: "50%", width: 0, height: 0 }}>
                    <Robot x={0} z={0} hx={live()?.hx ?? 0} hz={live()?.hz ?? -1} size={18} color={kColors.player} ring />
                </view>
            </view>
        </Show>
    );
}
