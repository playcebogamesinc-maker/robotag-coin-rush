// The game's title on the menu (roadmap M2, Dec 13 2026): "COIN RUSH" over the roaming camera,
// drawn from text and shapes (no image), in two looks for Vlad to pick from:
//   - "clean": white display letters, the O of COIN a gold coin, a muted line under it; the
//     rest of the UI's minimal look.
//   - "neon": slanted letters with a gold-to-pink fill and a dark rim, three sunset stripes
//     under them; the retro arcade level's sky.
import { type Style } from "@robotag/ui";
import { kFont, kUi } from "./style";

export type TitleLook = "clean" | "neon";

const kGold = "#ffd23c";
const kGoldDeep = "#f59e0b";

// A coin as a round shape: gold disc, darker rim, a lighter inner ring.
export function CoinGlyph(props: { size: number; style?: Style }) {
    const s = () => props.size;
    return (
        <view
            style={{
                width: s(),
                height: s(),
                borderRadius: s() / 2,
                alignItems: "center",
                justifyContent: "center",
                backgroundColor: kGold,
                backgroundGradientColor: kGoldDeep,
                borderColor: "#b45309",
                borderWidth: Math.max(2, s() * 0.06),
                shadowColor: "#ffd23c99",
                shadowBlur: s() * 0.5,
                ...props.style,
            }}
        >
            <view
                style={{
                    width: s() * 0.56,
                    height: s() * 0.56,
                    borderRadius: s() * 0.28,
                    borderColor: "#fff3c4",
                    borderWidth: Math.max(2, s() * 0.07),
                }}
            />
        </view>
    );
}

function Clean() {
    const big: Style = {
        color: kUi.white,
        fontFamily: kFont,
        fontSize: 72,
        fontWeight: 700,
        lineHeight: 68,
        textShadowColor: "#000000aa",
        textShadowBlur: 14,
    };
    return (
        <view style={{ alignItems: "center", gap: 6 }}>
            <view style={{ flexDirection: "row", alignItems: "center", gap: 2 }}>
                <text style={big}>C</text>
                <CoinGlyph size={50} style={{ marginHorizontal: 3 }} />
                <text style={big}>IN</text>
            </view>
            <text style={{ ...big, marginTop: -6 }}>RUSH</text>
            <text style={{ color: kUi.text, fontFamily: kFont, fontSize: 15, fontWeight: 600, textShadowColor: kUi.shadow, textShadowBlur: 6 }}>
                GRAB MORE COINS THAN THE BOT
            </text>
        </view>
    );
}

function Neon() {
    const word: Style = {
        color: "#fff2a8",
        textGradientColor: "#ff4fa3",
        fontFamily: kFont,
        fontSize: 76,
        fontWeight: 700,
        fontStyle: "italic",
        lineHeight: 70,
        textStrokeWidth: 3,
        textStrokeColor: "#2a0f45",
        textShadowColor: "#ff4fa3",
        textShadowBlur: 22,
    };
    const stripe = (w: number, h: number): Style => ({ width: w, height: h, borderRadius: h / 2, backgroundColor: "#ff7ac0", backgroundGradientColor: "#ff4fa3" });
    return (
        <view style={{ alignItems: "center", gap: 0 }}>
            <text style={word}>COIN</text>
            <text style={{ ...word, marginTop: -8, marginLeft: 26 }}>RUSH</text>
            <view style={{ alignItems: "center", gap: 4, marginTop: 8 }}>
                <view style={stripe(170, 5)} />
                <view style={stripe(130, 4)} />
                <view style={stripe(90, 3)} />
            </view>
            <text style={{ marginTop: 10, color: kUi.text, fontFamily: kFont, fontSize: 15, fontWeight: 600, textShadowColor: "#2a0f45", textShadowBlur: 8 }}>
                GRAB MORE COINS THAN THE BOT
            </text>
        </view>
    );
}

export function Title(props: { look: TitleLook }) {
    return props.look === "neon" ? <Neon /> : <Clean />;
}
