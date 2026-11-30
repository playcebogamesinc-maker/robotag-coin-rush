// Hunter markers (docs/markers.md): one badge per hunter, in its colour, so the player always
// knows where all four are without a map.
//   - Off screen: the badge sticks to the screen edge on the hunter's side, by its direction
//     seen from above (to the left = the left edge, lower the further behind; straight behind =
//     the bottom edge). Its pointer shows the way to the hunter; the number is how far it is
//     along the rails.
//   - On screen: the badge rides over the robot (WorldUI view "hunter_tag" on the hunter
//     prefab, placed by the engine every frame); hollow with a dashed rim when a wall hides it.
//   - Close and coming: its screen edge glows in its colour, pulsing.
// Data: the "hunter_marks" model from the game code (code/core/coin_rush.cpp publish_marks).
// Pointer images are pre-rotated (tools/hud_icons.py): the UI can't rotate.
import { useModel, Index, Show, type Models } from "@robotag/ui";

declare module "@robotag/ui" {
    interface Models {
        hunter_marks: {
            pulse: boolean; // Flips a few times a second: the danger glow pulses with it.
            list: {
                name: string;
                b: number; // Direction from the camera, degrees: 0 ahead, + right, +-180 behind.
                d: number; // Metres along the rails from the player.
                seen: boolean; // No wall between the camera and it.
                danger: boolean; // Close and coming.
            }[];
        };
    }
}

// Hunter colours (content/materials/hunter_*.material.json), by entity name.
export const kHunterColors: Record<string, string> = {
    Blinky: "#eb281e",
    Pinky: "#ff8cbf",
    Inky: "#1ad9e6",
    Clyde: "#ff8c1a",
};
const kPlate = "#22160ceb"; // Dark bronze, like the HUD's plates.
const kGhostPlate = "#22160c80";
const kText = "#ffecbe";
const kTextShadow = "#0f0904e6";

// The follow camera's vertical field of view (engine robots::FollowRig).
const kFovY = 60;
const kBadge = 40; // Plate size, dp.
const kBox = 72; // Badge with its pointer, dp (the pointer images' size).
const kEdgeInset = 26; // Badge centre from the screen edge, dp.
const kTopClear = 165; // Side badges start below the score and next-turn plates, dp.
const kBottomClear = 60;
const kGap = 54; // Badges on one edge keep at least this far apart, dp.
const kBehind = 160; // Directions past this (degrees) go to the bottom edge.

// Pointer image for a direction: k * 22.5 degrees clockwise from up.
function pointer(bearing: number): string {
    const k = ((Math.round(bearing / 22.5) % 16) + 16) % 16;
    return `ui/icons/edge_${k}.png`;
}

// The badge: a dark plate with a rim in the hunter's colour and a robot head, an optional
// pointer around it. Ghost = hidden behind a wall: see-through plate, dashed rim.
function Badge(props: { color: string; point?: string; ghost?: boolean; size?: number }) {
    const s = () => props.size ?? 1;
    const box = () => kBox * s();
    const plate = () => kBadge * s();
    return (
        <view style={{ width: box(), height: box(), alignItems: "center", justifyContent: "center", pointerEvents: "none" }}>
            <Show when={props.point}>
                <image
                    src={props.point!}
                    style={{ position: "absolute", left: 0, top: 0, width: box(), height: box(), tintColor: props.color, opacity: props.ghost ? 0.7 : 1 }}
                />
            </Show>
            <view
                style={{
                    width: plate(),
                    height: plate(),
                    borderRadius: plate() / 2,
                    backgroundColor: props.ghost ? kGhostPlate : kPlate,
                    borderColor: props.color,
                    borderWidth: props.ghost ? 0 : 3 * s(),
                    alignItems: "center",
                    justifyContent: "center",
                }}
            >
                <Show when={props.ghost}>
                    <image src="ui/icons/ring_dashed.png" style={{ position: "absolute", left: 0, top: 0, width: plate(), height: plate(), tintColor: props.color }} />
                </Show>
                <image src="ui/icons/hunter_head.png" style={{ width: 24 * s(), height: 24 * s(), tintColor: props.color, opacity: props.ghost ? 0.8 : 1 }} />
            </view>
        </view>
    );
}

function Distance(props: { metres: number; size?: number }) {
    return (
        <view style={{ backgroundColor: kTextShadow, borderRadius: 6, paddingHorizontal: 4, paddingVertical: 1 }}>
            <text style={{ color: kText, fontSize: 12 * (props.size ?? 1), fontWeight: 700 }}>{`${Math.round(props.metres)} m`}</text>
        </view>
    );
}

// Over a hunter on screen (WorldUI view "hunter_tag", props {"name": ...}): the distance, then
// the badge pointing down at the robot. The engine puts the bottom centre on the anchor.
export function HunterTag(props: Record<string, unknown>) {
    const marks = useModel("hunter_marks");
    const mark = () => marks()?.list.find((m) => m.name === props.name);
    const color = () => kHunterColors[String(props.name)] ?? "#ffffff";
    return (
        <Show when={mark()}>
            <view style={{ alignItems: "center", pointerEvents: "none" }}>
                <Distance metres={mark()!.d} size={0.9} />
                <view style={{ marginTop: -6 }}>
                    <Badge color={color()} point="ui/icons/edge_8.png" ghost={!mark()!.seen} size={0.8} />
                </view>
            </view>
        </Show>
    );
}

interface EdgeSpot {
    name: string;
    color: string;
    d: number;
    danger: boolean;
    side: "left" | "right" | "bottom";
    x: number;
    y: number;
    point: string;
}

// Where each off-screen hunter's badge goes, kept apart along its edge.
function edgeSpots(
    list: Models["hunter_marks"]["list"],
    w: number,
    h: number,
    safe: { left: number; top: number; right: number; bottom: number },
): EdgeSpot[] {
    const halfFov = (Math.atan(Math.tan((kFovY * Math.PI) / 360) * (w / h)) * 180) / Math.PI;
    const top = safe.top + kTopClear, bottom = h - safe.bottom - kBottomClear;
    const left = safe.left + kEdgeInset, right = w - safe.right - kEdgeInset;
    const spots: EdgeSpot[] = [];
    for (const m of list) {
        const a = Math.abs(m.b);
        if (a <= halfFov) continue; // On screen: the tag over the robot shows it.
        const base = { name: m.name, color: kHunterColors[m.name] ?? "#ffffff", d: m.d, danger: m.danger, point: pointer(m.b) };
        if (a < kBehind) {
            const t = (a - halfFov) / (kBehind - halfFov);
            spots.push({ ...base, side: m.b > 0 ? "right" : "left", x: m.b > 0 ? right : left, y: top + t * (bottom - top) });
        } else {
            const t = (180 - a) / (180 - kBehind);
            const span = w / 2 - kEdgeInset - 50;
            spots.push({ ...base, side: "bottom", x: w / 2 + Math.sign(m.b) * t * span, y: h - safe.bottom - kBottomClear });
        }
    }
    // Keep badges on one edge apart: walk them in order and push the next one along.
    for (const side of ["left", "right", "bottom"] as const) {
        const row = spots.filter((s) => s.side === side);
        const key = side === "bottom" ? "x" : "y";
        row.sort((p, q) => p[key] - q[key]);
        for (let i = 1; i < row.length; ++i) {
            if (row[i][key] - row[i - 1][key] < kGap) row[i][key] = row[i - 1][key] + kGap;
        }
    }
    return spots;
}

// The off-screen badges and the danger glow, under the HUD's plates. Never takes touches.
export function EdgeMarkers() {
    const marks = useModel("hunter_marks");
    const screen = useModel("screen");
    const spots = () => {
        const s = screen(), m = marks();
        if (!s || !m) return [];
        return edgeSpots(m.list, s.width, s.height, s.safe);
    };
    const pulse = () => marks()?.pulse === true;
    return (
        <view style={{ position: "absolute", left: 0, top: 0, right: 0, bottom: 0, pointerEvents: "none" }}>
            <Index each={spots()}>
                {(spot) => {
                    const sp = () => spot();
                    const along = () => sp().side === "bottom";
                    const gw = () => (along() ? 320 : 150), gh = () => (along() ? 150 : 320);
                    const edgeX = () => (sp().side === "left" ? 0 : sp().side === "right" ? (screen()?.width ?? 0) : sp().x);
                    const edgeY = () => (along() ? (screen()?.height ?? 0) : sp().y);
                    const label = () =>
                        sp().side === "right" ? { right: kBox - 8 } : sp().side === "left" ? { left: kBox - 8 } : { left: kBox / 2 - 18, top: -10 };
                    return (
                        <view style={{ position: "absolute", left: 0, top: 0, pointerEvents: "none" }}>
                            <Show when={sp().danger}>
                                <image
                                    src="ui/icons/glow.png"
                                    style={{
                                        position: "absolute",
                                        left: edgeX() - gw() / 2,
                                        top: edgeY() - gh() / 2,
                                        width: gw(),
                                        height: gh(),
                                        tintColor: sp().color,
                                        opacity: pulse() ? 0.85 : 0.4,
                                        transition: "opacity:0.3",
                                    }}
                                />
                            </Show>
                            <view style={{ position: "absolute", left: sp().x - kBox / 2, top: sp().y - kBox / 2, width: kBox, height: kBox }}>
                                <Badge color={sp().color} point={sp().point} />
                                <view style={{ position: "absolute", top: kBox / 2 - 10, ...label() }}>
                                    <Distance metres={sp().d} />
                                </view>
                            </view>
                        </view>
                    );
                }}
            </Index>
        </view>
    );
}
