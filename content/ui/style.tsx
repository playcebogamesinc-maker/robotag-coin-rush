// Coin Rush's UI style (Vlad, Dec 3 2026: modern, simple, cool and comfortable; references: a
// sci-fi HUD of dark translucent panels and a compact tutorial card). Dark smoked-glass panels
// with rounded corners and a faint hairline rim, bold condensed numbers (Rajdhani, tabular),
// small capital kickers above them, slim segmented bars, rounded-square icon tiles and key-chip
// buttons. White text; the only colour is the current round's (yellow, green, blue, red,
// violet), the colour the platforms and the ceiling strips light up in, and the hunter's on a
// catch. No orange as the main colour. Every screen and the HUD build from these pieces.
import { createSignal, haptic, playSound, type ElementProps, type Style } from "@robotag/ui";

// The display face (content/fonts/Rajdhani-*.ttf, SIL OFL): numbers, titles, buttons.
// Labels stay in the built-in Inter.
export const kFont = "Rajdhani";

// Every press: a soft console tick and a light tap (M28 sounds and haptics).
export function pressFeedback(kind: "light" | "medium" = "light") {
    playSound("sounds/ui/click.sound.json");
    haptic(kind);
}

export const kUi = {
    glass: "#0a0d12b3", // Smoked glass: HUD panels and buttons over the game.
    card: "#0b0f15eb", // The pause / results cards (darker: text on them stays readable).
    tile: "#ffffff0f", // Inner surfaces (stat cells, chips).
    glassPressed: "#1a1f28d9",
    line: "#ffffff24", // Hairline borders and dividers.
    lineStrong: "#ffffff59",
    text: "#f4f6fa",
    muted: "#9aa3b2",
    faint: "#ffffff1a",
    ink: "#0a0d12", // Text on the white button.
    white: "#f4f6fa",
    whitePressed: "#c9ced8",
    scrim: "#05070acc", // Behind the pause card.
    scrimLight: "#05070a73", // Behind the results: the win orbit / catch stays visible.
    shadow: "#000000b3", // Text shadow over the 3D view.
};

// The round colours (the coins' levels and the platforms' glow before the coin race): yellow, green, blue,
// red, violet. `level` is 1..5.
export const kRoundColors = ["#ffd23c", "#4cf075", "#4f88ff", "#ff5a32", "#c46bff"];
export const kRoundNames = ["Yellow", "Green", "Blue", "Red", "Violet"];
export function roundColor(level: number): string {
    return kRoundColors[Math.min(Math.max(level, 1), 5) - 1];
}

// The race's two sides (Dec 8 2026): you in your robot's blue, the bot in its orange
// (content/materials/olly_blue, bot_orange).
export const kYouColor = "#4f9bff";
export const kBotColor = "#ff7a1a";

// 12345 -> "12,345".
export function grouped(n: number): string {
    const s = String(Math.max(0, Math.round(n)));
    let out = "";
    for (let i = 0; i < s.length; i++) {
        if (i > 0 && (s.length - i) % 3 === 0) out += ",";
        out += s[i];
    }
    return out;
}

// A big number or word in the display face.
export function Display(props: { text: string; color?: string; size?: number; glow?: boolean; style?: Style }) {
    const color = () => props.color ?? kUi.text;
    return (
        <text
            style={{
                color: color(),
                fontFamily: kFont,
                fontSize: props.size ?? 44,
                fontWeight: 700,
                fontVariant: "tabular-nums",
                textShadowColor: props.glow ? color() : kUi.shadow,
                textShadowBlur: props.glow ? 12 : 6,
                ...props.style,
            }}
        >
            {props.text}
        </text>
    );
}

// Two bars.
export function PauseGlyph(props: { color?: string; height?: number }) {
    const h = () => props.height ?? 14;
    return (
        <view style={{ flexDirection: "row", gap: h() * 0.3 }}>
            <view style={{ width: h() * 0.26, height: h(), borderRadius: h() * 0.13, backgroundColor: props.color ?? kUi.text }} />
            <view style={{ width: h() * 0.26, height: h(), borderRadius: h() * 0.13, backgroundColor: props.color ?? kUi.text }} />
        </view>
    );
}

// A small kicker in capitals over a value or a title ("ROUND 2", "PAUSED").
export function Kicker(props: { text: string; color?: string; size?: number; style?: Style }) {
    return (
        <text style={{ color: props.color ?? kUi.muted, fontFamily: kFont, fontSize: props.size ?? 13, fontWeight: 600, ...props.style }}>
            {props.text.toUpperCase()}
        </text>
    );
}

// A dark glass panel with a hairline rim (the HUD's blocks).
export function Panel(props: { children?: ElementProps["children"]; style?: Style }) {
    return (
        <view
            style={{
                paddingHorizontal: 12,
                paddingVertical: 9,
                borderRadius: 14,
                backgroundColor: kUi.glass,
                borderColor: kUi.line,
                borderWidth: 1,
                ...props.style,
            }}
        >
            {props.children}
        </view>
    );
}

// A slim bar in segments: `value` 0..1 fills them from the left in `color`.
export function SegmentBar(props: { value: number; color: string; segments?: number; height?: number; style?: Style }) {
    const n = () => props.segments ?? 10;
    const lit = () => Math.floor(Math.min(Math.max(props.value, 0), 1) * n() + 1e-6);
    return (
        <view style={{ flexDirection: "row", gap: 3, ...props.style }}>
            {Array.from({ length: n() }, (_, i) => (
                <view
                    style={{
                        flex: 1,
                        height: props.height ?? 4,
                        borderRadius: 1,
                        backgroundColor: i < lit() ? props.color : kUi.faint,
                        transition: "background:0.3",
                    }}
                />
            ))}
        </view>
    );
}

// The race bar: one slim bar for every coin of the race, your share filling it from the left
// in your colour, the bot's from the right in its colour, the coins still out in between.
export function RaceBar(props: { you: number; bot: number; total: number; height?: number; style?: Style }) {
    const share = (n: number) => (props.total > 0 ? Math.min(Math.max(n / props.total, 0), 1) : 0);
    const height = () => props.height ?? 4;
    return (
        <view style={{ flexDirection: "row", height: height(), borderRadius: height() / 2, backgroundColor: kUi.faint, overflow: "hidden", ...props.style }}>
            <view style={{ flexGrow: share(props.you), flexBasis: 0, backgroundColor: kYouColor }} />
            <view style={{ flexGrow: Math.max(0, 1 - share(props.you) - share(props.bot)), flexBasis: 0 }} />
            <view style={{ flexGrow: share(props.bot), flexBasis: 0, backgroundColor: kBotColor }} />
        </view>
    );
}

// A rounded-square tile with a glyph inside (the cards' header icon).
export function IconTile(props: { color: string; size?: number; children?: ElementProps["children"]; style?: Style }) {
    const size = () => props.size ?? 44;
    return (
        <view
            style={{
                width: size(),
                height: size(),
                borderRadius: size() * 0.26,
                alignItems: "center",
                justifyContent: "center",
                backgroundColor: props.color,
                shadowColor: props.color,
                shadowBlur: 18,
                shadowSpread: -4,
                ...props.style,
            }}
        >
            {props.children}
        </view>
    );
}

// A tick drawn from two bars (the "cleared" icon).
export function CheckGlyph(props: { color?: string; size?: number }) {
    const s = () => props.size ?? 20;
    const c = () => props.color ?? kUi.ink;
    return (
        <view style={{ width: s(), height: s() }}>
            <view style={{ position: "absolute", left: s() * 0.06, top: s() * 0.5, width: s() * 0.42, height: s() * 0.16, borderRadius: s() * 0.08, backgroundColor: c(), rotate: 45 }} />
            <view style={{ position: "absolute", left: s() * 0.26, top: s() * 0.38, width: s() * 0.74, height: s() * 0.16, borderRadius: s() * 0.08, backgroundColor: c(), rotate: -50 }} />
        </view>
    );
}

// Buttons on the cards. "primary": a solid white bar with dark text (the one thing to press);
// otherwise a key chip: dark tile, hairline rim, white capitals.
export function ActionButton(props: { title: string; primary?: boolean; onPress: () => void; style?: Style }) {
    const [held, setHeld] = createSignal(false);
    const primary = () => props.primary ?? false;
    return (
        <view
            style={{
                height: primary() ? 50 : 42,
                borderRadius: 12,
                paddingHorizontal: 14,
                alignItems: "center",
                justifyContent: "center",
                backgroundColor: primary() ? (held() ? kUi.whitePressed : kUi.white) : held() ? kUi.glassPressed : kUi.tile,
                borderColor: primary() ? kUi.white : kUi.line,
                borderWidth: 1,
                scale: held() ? 0.96 : 1,
                transition: "transform:0.18 background:0.1",
                transitionEasing: "spring",
                ...props.style,
            }}
            onPressIn={() => setHeld(true)}
            onPressOut={() => setHeld(false)}
            onPress={() => {
                pressFeedback(primary() ? "medium" : "light");
                props.onPress();
            }}
        >
            <text style={{ color: primary() ? kUi.ink : kUi.text, fontFamily: kFont, fontSize: primary() ? 19 : 15, fontWeight: 700 }}>
                {props.title.toUpperCase()}
            </text>
        </view>
    );
}

// A square glass button with an icon (pause in the HUD).
export function SquareButton(props: { size?: number; onPress: () => void; children?: ElementProps["children"]; style?: Style }) {
    const [held, setHeld] = createSignal(false);
    const size = () => props.size ?? 46;
    return (
        <view
            style={{
                width: size(),
                height: size(),
                borderRadius: 14,
                alignItems: "center",
                justifyContent: "center",
                backgroundColor: held() ? kUi.glassPressed : kUi.glass,
                borderColor: kUi.line,
                borderWidth: 1,
                scale: held() ? 0.92 : 1,
                transition: "transform:0.18 background:0.1",
                transitionEasing: "spring",
                ...props.style,
            }}
            onPressIn={() => setHeld(true)}
            onPressOut={() => setHeld(false)}
            onPress={() => {
                pressFeedback();
                props.onPress();
            }}
        >
            {props.children}
        </view>
    );
}
