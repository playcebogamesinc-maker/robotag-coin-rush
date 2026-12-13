// The game's title on the menu (roadmap M2, Dec 13 2026; Vlad chose the clean look over a neon
// one): "COIN RUSH" over the roaming camera in white display letters, the O of COIN a gold coin,
// the goal in one line under it. Drawn from text and shapes (no image).
import { type Style } from "@robotag/ui";
import { kFont, kUi } from "./style";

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

export function Title() {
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
