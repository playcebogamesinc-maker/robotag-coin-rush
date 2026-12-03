// Coin Rush's UI style (Vlad, Dec 3 2026: modern, minimal, fits the dark spaceship deck, no
// orange): smoked-glass dark surfaces with a faint white hairline, white text, and the only
// colour is the current round's (yellow, green, blue, red, violet), the same colour the
// platforms and the ceiling strips light up in. The main button is a white pill with dark text,
// the others are hairline pills. Big numbers in Rajdhani, small labels in Inter capitals.
// Every screen and the HUD build from these pieces.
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
    glass: "#0a0d12b3", // Smoked glass: panels and round buttons.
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

// The round colours (tools/environment.py ROUNDS, the platforms' glow): yellow, green, blue,
// red, violet. `level` is 1..5.
export const kRoundColors = ["#ffd23c", "#4cf075", "#4f88ff", "#ff5a32", "#c46bff"];
export const kRoundNames = ["Yellow", "Green", "Blue", "Red", "Violet"];
export function roundColor(level: number): string {
    return kRoundColors[Math.min(Math.max(level, 1), 5) - 1];
}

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

// A small label in capitals ("PAUSED", "BEST").
export function Label(props: { text: string; color?: string; style?: Style }) {
    return (
        <text style={{ color: props.color ?? kUi.muted, fontSize: 11, fontWeight: 600, ...props.style }}>
            {props.text.toUpperCase()}
        </text>
    );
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

// The five rounds as dots: done and current in their colours, the rest faint.
export function RoundDots(props: { level: number; size?: number; style?: Style }) {
    const size = () => props.size ?? 6;
    return (
        <view style={{ flexDirection: "row", gap: size(), alignItems: "center", ...props.style }}>
            {kRoundColors.map((c, i) => (
                <view
                    style={{
                        width: i + 1 === props.level ? size() * 2.5 : size(),
                        height: size(),
                        borderRadius: size() / 2,
                        backgroundColor: i + 1 <= props.level ? c : kUi.faint,
                    }}
                />
            ))}
        </view>
    );
}

// A pill button: "primary" = white with dark text, else a hairline outline on glass.
export function PillButton(props: { title: string; primary?: boolean; onPress: () => void; style?: Style }) {
    const [held, setHeld] = createSignal(false);
    const primary = () => props.primary ?? false;
    return (
        <view
            style={{
                alignSelf: "stretch",
                height: 52,
                borderRadius: 26,
                alignItems: "center",
                justifyContent: "center",
                backgroundColor: primary() ? (held() ? kUi.whitePressed : kUi.white) : held() ? kUi.glassPressed : "#ffffff0d",
                borderColor: primary() ? kUi.white : kUi.lineStrong,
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
            <text style={{ color: primary() ? kUi.ink : kUi.text, fontFamily: kFont, fontSize: 19, fontWeight: 700 }}>
                {props.title.toUpperCase()}
            </text>
        </view>
    );
}

// A round glass button holding an icon (pause, settings).
export function RoundButton(props: { size?: number; onPress: () => void; children?: ElementProps["children"]; style?: Style }) {
    const [held, setHeld] = createSignal(false);
    const size = () => props.size ?? 44;
    return (
        <view
            style={{
                width: size(),
                height: size(),
                borderRadius: size() / 2,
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

// A thin line across a card.
export function Divider(props: { style?: Style }) {
    return <view style={{ alignSelf: "stretch", height: 1, backgroundColor: kUi.line, ...props.style }} />;
}
