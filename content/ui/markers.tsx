// Hunter markers (docs/markers.md): one badge per hunter, in its colour, so the player always
// knows where all four are without a map.
//   - Off screen: the badge sticks to the screen edge where the robot would come on screen
//     (Vlad, Nov 30 2026: it used to go by the direction seen from above, and jumped when the
//     robot came into view). The hunter's tag point is projected like the engine places WorldUI
//     views and pulled in from the screen centre to the edge; behind the camera, its side in
//     view space (so straight behind = the bottom edge). Its pointer shows the way.
//   - Size = how close it is along the rails (Vlad, Nov 30 2026: no distance numbers): big when
//     close, small when far, between kMinSize and kMaxSize.
//   - Only hunters within kRadius metres along the rails show a badge (Vlad, Nov 30 2026: the
//     player watches the dangerous ones); a badge fades out when its hunter leaves the radius and
//     back in when it comes back.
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
            fov?: number; // The game camera's vertical field of view now, degrees.
            list: {
                name: string;
                // The tag point (1.6 m over the robot) in the follow camera's view space, metres:
                // x right, y up, z depth in front of the camera.
                vx: number;
                vy: number;
                vz: number;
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
const kPlate = "#0a0d12d9"; // Smoked glass, like the HUD (style.tsx).
const kGhostPlate = "#0a0d1273";

// The follow camera's vertical field of view when the model doesn't say (engine default).
const kFovY = 60;
const kBadge = 40; // Plate size, dp.
const kBox = 72; // Badge with its pointer, dp (the pointer images' size).
const kEdgeInset = 26; // Badge centre from the screen edge, dp.
const kTopClear = 110; // Side badges start below the HUD row (round per cent, next turn, pause), dp.
const kBottomClear = 60;
const kGap = 0.75; // Badges on one edge keep this share of their sizes apart.
// Badge size by distance along the rails: kMaxSize at kNear metres or closer, kMinSize at
// kFar or farther, in between in a straight line.
const kMinSize = 0.65;
const kMaxSize = 1.3;
const kNear = 5;
// Hunters farther than this along the rails show no badge (edge or over the robot).
const kRadius = 42;
const kFar = kRadius;
const kFade = "opacity:0.25"; // Fade in / out when a hunter crosses the radius.
function inRange(metres: number): boolean {
    return metres <= kRadius;
}

function sizeFor(metres: number): number {
    const t = Math.min(1, Math.max(0, (metres - kNear) / (kFar - kNear)));
    return kMaxSize + (kMinSize - kMaxSize) * t;
}

// Pointer image for a screen direction: k * 22.5 degrees clockwise from up.
function pointer(bearing: number): string {
    const k = ((Math.round(bearing / 22.5) % 16) + 16) % 16;
    return `ui/icons/edge_${k}.png`;
}

// The badge: a dark plate with a rim in the hunter's colour and a robot head, an optional
// pointer around it. Ghost = hidden behind a wall: see-through plate, dashed rim.
// Laid out once at the biggest size (kBig) and drawn smaller with `scale` by its holder: no
// size changes per update, so a marks update never lays the HUD out again (docs/perf-plan.md P1).
const kBig = kMaxSize;
const kBigBox = kBox * kBig;
function Badge(props: { color: string; point?: string; ghost?: boolean }) {
    const plate = kBadge * kBig;
    return (
        <view style={{ width: kBigBox, height: kBigBox, alignItems: "center", justifyContent: "center", pointerEvents: "none" }}>
            <Show when={props.point}>
                <image
                    src={props.point!}
                    style={{ position: "absolute", left: 0, top: 0, width: kBigBox, height: kBigBox, tintColor: props.color, opacity: props.ghost ? 0.7 : 1 }}
                />
            </Show>
            <view
                style={{
                    width: plate,
                    height: plate,
                    borderRadius: plate / 2,
                    backgroundColor: props.ghost ? kGhostPlate : kPlate,
                    // Hidden rim instead of borderWidth 0: a width change would mean a new layout.
                    borderColor: props.ghost ? "#00000000" : props.color,
                    borderWidth: 3 * kBig,
                    alignItems: "center",
                    justifyContent: "center",
                }}
            >
                <image src="ui/icons/hunter_head.png" style={{ width: 24 * kBig, height: 24 * kBig, tintColor: props.color, opacity: props.ghost ? 0.8 : 1 }} />
            </view>
            <Show when={props.ghost}>
                <image
                    src="ui/icons/ring_dashed.png"
                    style={{ position: "absolute", left: (kBigBox - plate) / 2, top: (kBigBox - plate) / 2, width: plate, height: plate, tintColor: props.color }}
                />
            </Show>
        </view>
    );
}

// Over a hunter on screen (WorldUI view "hunter_tag", props {"name": ...}): the badge pointing
// down at the robot, sized by distance. The engine puts the bottom centre on the anchor; the
// badge shrinks around its centre, so it is moved down to keep its tip on the robot.
export function HunterTag(props: Record<string, unknown>) {
    const marks = useModel("hunter_marks");
    const mark = () => marks()?.list.find((m) => m.name === props.name);
    const color = () => kHunterColors[String(props.name)] ?? "#ffffff";
    const k = () => sizeFor(mark()!.d) / kBig;
    return (
        <Show when={mark()}>
            <view
                style={{
                    width: kBigBox,
                    height: kBigBox,
                    opacity: inRange(mark()!.d) ? 1 : 0,
                    scale: k(),
                    translateY: (kBigBox * (1 - k())) / 2,
                    transition: kFade,
                    pointerEvents: "none",
                }}
            >
                <Badge color={color()} point="ui/icons/edge_8.png" ghost={!mark()!.seen} />
            </view>
        </Show>
    );
}

interface EdgeSpot {
    name: string;
    color: string;
    size: number;
    danger: boolean;
    shown: boolean; // Within the radius (otherwise kept, faded out).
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
    fovY?: number,
): EdgeSpot[] {
    const focal = h / 2 / Math.tan(((fovY || kFovY) * Math.PI) / 360); // dp per metre at 1 m depth.
    const cx = w / 2, cy = h / 2;
    const top = safe.top + kTopClear, bottom = h - safe.bottom - kBottomClear;
    const inset = (size: number) => kEdgeInset * size; // Big badges stay flush with the edge.
    const spots: EdgeSpot[] = [];
    for (const m of list) {
        const behind = m.vz <= 1e-4;
        const px = behind ? 0 : cx + (m.vx / m.vz) * focal;
        const py = behind ? 0 : cy - (m.vy / m.vz) * focal;
        // On screen: the tag over the robot shows it (the engine's own test for WorldUI).
        if (!behind && px >= 0 && px <= w && py >= 0 && py <= h) continue;
        // From the screen centre toward the point (behind: its side in view space).
        let dx = behind ? m.vx : px - cx, dy = behind ? -m.vy : py - cy;
        if (Math.hypot(dx, dy) < 1e-4) dy = 1;
        const size = sizeFor(m.d);
        const left = safe.left + inset(size), right = w - safe.right - inset(size);
        const sx = dx > 0 ? (right - cx) / dx : dx < 0 ? (left - cx) / dx : Infinity;
        const sy = dy > 0 ? (bottom - cy) / dy : dy < 0 ? (top - cy) / dy : Infinity;
        const k = Math.min(sx, sy);
        const x = cx + dx * k, y = cy + dy * k;
        const side = sy <= sx && dy > 0 ? "bottom" : dx >= 0 ? "right" : "left";
        const angle = (Math.atan2(dx, -dy) * 180) / Math.PI; // Clockwise from up, on screen.
        spots.push({ name: m.name, color: kHunterColors[m.name] ?? "#ffffff", size, danger: m.danger, shown: inRange(m.d), point: pointer(angle), side, x, y });
    }
    // Keep badges on one edge apart: walk them in order and push the next one along.
    for (const side of ["left", "right", "bottom"] as const) {
        const row = spots.filter((s) => s.side === side && s.shown); // Hidden ones take no room.
        const key = side === "bottom" ? "x" : "y";
        row.sort((p, q) => p[key] - q[key]);
        for (let i = 1; i < row.length; ++i) {
            const gap = ((row[i].size + row[i - 1].size) / 2) * kBox * kGap;
            if (row[i][key] - row[i - 1][key] < gap) row[i][key] = row[i - 1][key] + gap;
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
        return edgeSpots(m.list, s.width, s.height, s.safe, m.fov);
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
                    // Placed with translate / scale only (no layout per update, docs/perf-plan.md P1).
                    return (
                        <view style={{ position: "absolute", left: 0, top: 0, pointerEvents: "none" }}>
                            <Show when={sp().danger && sp().shown}>
                                <image
                                    src="ui/icons/glow.png"
                                    style={{
                                        position: "absolute",
                                        left: 0,
                                        top: 0,
                                        width: gw(),
                                        height: gh(),
                                        translateX: edgeX() - gw() / 2,
                                        translateY: edgeY() - gh() / 2,
                                        tintColor: sp().color,
                                        opacity: pulse() ? 0.85 : 0.4,
                                        transition: "opacity:0.3",
                                    }}
                                />
                            </Show>
                            <view
                                style={{
                                    position: "absolute",
                                    left: 0,
                                    top: 0,
                                    width: kBigBox,
                                    height: kBigBox,
                                    translateX: sp().x - kBigBox / 2,
                                    translateY: sp().y - kBigBox / 2,
                                    scale: sp().size / kBig,
                                    opacity: sp().shown ? 1 : 0,
                                    transition: kFade,
                                }}
                            >
                                <Badge color={sp().color} point={sp().point} />
                            </view>
                        </view>
                    );
                }}
            </Index>
        </view>
    );
}
