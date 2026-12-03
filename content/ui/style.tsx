// Coin Rush's UI style (Vlad, Dec 2 2026: like the spaceship games' UI he showed): dark navy
// glass panels with a thin amber rim, a small orange kicker line in capitals over a bold white
// title, light body text, a muted byline, amber-rimmed key chips and an orange main button,
// numbered rows for stats. Every screen and the HUD build from these pieces.
import { createSignal, haptic, playSound, type ElementProps, type Style } from "@robotag/ui";

// The display face (content/fonts/Rajdhani-*.ttf, SIL OFL): titles, kickers, numbers, buttons.
// Body text stays in the built-in Inter.
export const kFont = "Rajdhani";

// Every press: a soft console tick and a light tap (M28 sounds and haptics).
export function pressFeedback(kind: "light" | "medium" = "light") {
    playSound("sounds/ui/click.sound.json");
    haptic(kind);
}

export const kUi = {
    panel: "#0d1626eb", // Navy glass.
    panelSolid: "#101b2e",
    panelPressed: "#1c2a44f0",
    row: "#18243acc", // Rows inside a panel.
    rim: "#e0912a", // Amber rim.
    rimDim: "#e0912a59",
    accent: "#ff9d1e", // Orange: kickers, icons, the main button.
    accentPressed: "#d9821a",
    accentText: "#1b1206", // Text on orange.
    text: "#f1f4f9",
    body: "#d5dce8",
    muted: "#8b97aa",
    backdrop: "#03060cb8",
    backdropDark: "#020409d9",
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

// A navy glass panel with an amber rim. `pressable` panels darken while held.
export function Frame(props: ElementProps & { radius?: number }) {
    const [held, setHeld] = createSignal(false);
    const radius = () => props.radius ?? 10;
    return (
        <view
            style={{
                backgroundColor: held() ? kUi.panelPressed : kUi.panel,
                borderColor: kUi.rim,
                borderWidth: 1.5,
                borderRadius: radius(),
                transition: "background:0.1",
                ...props.style,
            }}
            onPressIn={props.onPress ? () => setHeld(true) : undefined}
            onPressOut={props.onPress ? () => setHeld(false) : undefined}
            onPress={props.onPress ? () => { pressFeedback(); props.onPress?.(); } : undefined}
        >
            {props.children}
        </view>
    );
}

// The small orange line in capitals over a title ("THE UNION ON THE LINE").
export function Kicker(props: { text: string; color?: string; style?: Style }) {
    return (
        <text style={{ color: props.color ?? kUi.accent, fontFamily: kFont, fontSize: 13, fontWeight: 700, ...props.style }}>
            {props.text.toUpperCase()}
        </text>
    );
}

export function Title(props: { text: string; color?: string; size?: number; style?: Style }) {
    return (
        <text style={{ color: props.color ?? kUi.text, fontFamily: kFont, fontSize: props.size ?? 30, fontWeight: "bold", textShadowColor: "#00000099", textShadowY: 2, textShadowBlur: 4, ...props.style }}>
            {props.text}
        </text>
    );
}

export function Body(props: { text: string; style?: Style }) {
    return (
        <text style={{ color: kUi.body, fontSize: 15, lineHeight: 21, ...props.style }}>{props.text}</text>
    );
}

// The muted signature line under a text ("- UNION COMMISSION ...").
export function Byline(props: { text: string; style?: Style }) {
    return (
        <text style={{ color: kUi.muted, fontSize: 10, fontWeight: 600, alignSelf: "flex-end", ...props.style }}>
            {"– " + props.text.toUpperCase()}
        </text>
    );
}

// A square with an amber rim holding an icon (the panel header's antenna box).
export function IconBox(props: { size?: number; children?: ElementProps["children"]; style?: Style }) {
    const size = () => props.size ?? 40;
    return (
        <view
            style={{
                width: size(),
                height: size(),
                borderRadius: 8,
                borderColor: kUi.rim,
                borderWidth: 1.5,
                backgroundColor: "#1a1408",
                alignItems: "center",
                justifyContent: "center",
                ...props.style,
            }}
        >
            {props.children}
        </view>
    );
}

// A key chip ("SPACE"): dark with an amber rim, text in capitals.
export function KeyChip(props: { text: string; style?: Style }) {
    return (
        <view
            style={{
                paddingHorizontal: 6,
                paddingVertical: 2,
                borderRadius: 5,
                borderColor: kUi.rim,
                borderWidth: 1,
                backgroundColor: "#1a1408",
                ...props.style,
            }}
        >
            <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 12, fontWeight: 700 }}>{props.text.toUpperCase()}</text>
        </view>
    );
}

// A full-width button: "primary" = orange with dark text, else navy with an amber rim. `hint`
// = a key chip in front of the title (desktop keys: the phone just taps).
export function ActionButton(props: { title: string; primary?: boolean; hint?: string; onPress: () => void; style?: Style }) {
    const [held, setHeld] = createSignal(false);
    const primary = () => props.primary ?? false;
    return (
        <view
            style={{
                alignSelf: "stretch",
                height: 50,
                borderRadius: 8,
                flexDirection: "row",
                gap: 10,
                alignItems: "center",
                justifyContent: "center",
                backgroundColor: primary() ? (held() ? kUi.accentPressed : kUi.accent) : held() ? kUi.panelPressed : "#101b2ecc",
                borderColor: primary() ? kUi.accent : kUi.rim,
                borderWidth: 1.5,
                scale: held() ? 0.95 : 1,
                transition: "transform:0.18 background:0.1",
                transitionEasing: "spring",
                ...props.style,
            }}
            onPressIn={() => setHeld(true)}
            onPressOut={() => setHeld(false)}
            onPress={() => { pressFeedback(primary() ? "medium" : "light"); props.onPress(); }}
        >
            {props.hint ? <KeyChip text={props.hint} style={primary() ? { backgroundColor: "#00000033", borderColor: kUi.accentText } : {}} /> : null}
            <text style={{ color: primary() ? kUi.accentText : kUi.text, fontFamily: kFont, fontSize: 18, fontWeight: 700 }}>
                {props.title.toUpperCase()}
            </text>
        </view>
    );
}

// A numbered row ("1 CARGO HOLD ......... 170"): stats on the pause and results screens.
export function StatRow(props: { index: number; label: string; value: string; color?: string; highlight?: boolean }) {
    return (
        <view
            style={{
                alignSelf: "stretch",
                height: 38,
                flexDirection: "row",
                alignItems: "center",
                gap: 10,
                paddingHorizontal: 8,
                borderRadius: 6,
                backgroundColor: kUi.row,
                borderColor: props.highlight ? kUi.rim : "#00000000",
                borderWidth: 1,
            }}
        >
            <view
                style={{
                    width: 22,
                    height: 22,
                    borderRadius: 4,
                    backgroundColor: "#24324c",
                    alignItems: "center",
                    justifyContent: "center",
                }}
            >
                <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 13, fontWeight: 700 }}>{String(props.index)}</text>
            </view>
            <text style={{ flex: 1, color: kUi.body, fontFamily: kFont, fontSize: 14, fontWeight: 600 }}>{props.label.toUpperCase()}</text>
            <text style={{ color: props.color ?? kUi.text, fontFamily: kFont, fontSize: 19, fontWeight: 700, fontVariant: "tabular-nums" }}>{props.value}</text>
        </view>
    );
}

// The round in five bars: rounds done full, this one in its colour, the rest dim.
export function RoundBars(props: { level: number; width?: number; style?: Style }) {
    const bar = () => props.width ?? 16;
    return (
        <view style={{ flexDirection: "row", gap: 3, ...props.style }}>
            {kRoundColors.map((c, i) => (
                <view
                    style={{
                        width: bar(),
                        height: 4,
                        borderRadius: 1,
                        backgroundColor: c,
                        opacity: i + 1 <= props.level ? 1 : 0.22,
                        transition: "opacity:0.3",
                    }}
                />
            ))}
        </view>
    );
}
