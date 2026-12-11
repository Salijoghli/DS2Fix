#pragma once
// Possessed weapons' tile frames in the possessed red (fixes/possessedframe.cpp): the decisions, testable offline.
//
// The item tiles of every item list are the SH_CLIK_Library component InventorySlot (sprite 253). Its
// updateAfterStateChange sends three child clips to the frame `rarity + 2` of the item's rarity: m_Frame
// (ui_IconFrameMC, sprite 251: the tile's outline, one shape per frame, all cut from the same texture), m_HL (the
// hover glow) and m_Equipped (the equipped item's border). Frames: 1 blank, 2 common, 3 enchanted, 4 rare, 5 elite,
// 6 legendary, 7 possessed. The possessed outline (frame 7) is the same gold as the legendary one (frame 6), so DS2Fix
// tints the m_Frame and m_Equipped clips of a tile on frame 7 with a colour transform (multipliers) that turns that
// gold into the possessed red of the names (itemhelplogic::PossessedNameColour), and takes it off again when the
// tile shows another item. The hover glow already has its own orange-red for possessed (HighLightMC frame 7).
#include <cstdint>
#include <cstdlib>
#include <string>

namespace possessedframelogic {

constexpr int kPossessedRarity = 5;
// The frame InventorySlot sends its clips to for a rarity (m_Frame.gotoAndStop(rarity + 2)).
constexpr int FrameOf(int rarity) { return rarity + 2; }
constexpr int kPossessedFrame = FrameOf(kPossessedRarity);  // 7, label "possessed"

struct Rgb {
    double r = 0, g = 0, b = 0;
};

// "0xff3f3f" / "ff3f3f" -> (255, 63, 63); anything unreadable -> black.
inline Rgb ParseHex(const std::string& s) {
    std::string h = s.rfind("0x", 0) == 0 || s.rfind("0X", 0) == 0 ? s.substr(2) : s;
    if (h.size() != 6) return {};
    char* end = nullptr;
    unsigned long v = std::strtoul(h.c_str(), &end, 16);
    if (!end || *end) return {};
    return {static_cast<double>((v >> 16) & 0xFF), static_cast<double>((v >> 8) & 0xFF),
            static_cast<double>(v & 0xFF)};
}

// The frame texture's gold, the median of the outline pixels of the possessed and legendary tiles in the inventory
// grid (a screenshot of the game's own grid at 1080p, 2026-12-12; both frames are the same colour).
constexpr Rgb kFrameGold{172, 134, 31};
// Multipliers are capped: a channel the texture hardly has (blue) would otherwise blow its noise up.
constexpr double kMaxMultiplier = 4.0;

// The colour transform multipliers that turn `base` into `target` (per channel target / base, 0..kMaxMultiplier; a
// channel with no base keeps 1). Offsets stay 0, so the texture's shading stays.
inline Rgb Multipliers(Rgb target, Rgb base) {
    auto m = [](double t, double b) {
        if (b <= 0) return 1.0;
        double v = t / b;
        return v < 0 ? 0.0 : v > kMaxMultiplier ? kMaxMultiplier : v;
    };
    return {m(target.r, base.r), m(target.g, base.g), m(target.b, base.b)};
}

// A colour after a multiplier-only colour transform (as the renderer does it: clamped to 0..255).
inline Rgb Apply(Rgb c, Rgb mult) {
    auto a = [](double v, double k) {
        double x = v * k;
        return x < 0 ? 0.0 : x > 255 ? 255.0 : x;
    };
    return {a(c.r, mult.r), a(c.g, mult.g), a(c.b, mult.b)};
}

// A tile's tint as DS2Fix knows it: not known yet (a movie found again after a window switch may still have tinted
// clips), plain (no transform from DS2Fix) or red.
enum class State : int8_t { Unknown = -1, Plain = 0, Red = 1 };
enum class Act { None, Tint, Clear };

// What to do with a tile whose m_Frame is on `frame` (0 = unreadable: the tile is not there). `on` = the feature is
// on. Unknown is resolved by the caller first (the clip's own marker), so it is treated as possibly tinted here.
inline Act Decide(int frame, State state, bool on) {
    if (frame <= 0) return Act::None;
    bool want = on && frame == kPossessedFrame;
    if (want) return state == State::Red ? Act::None : Act::Tint;
    return state == State::Plain ? Act::None : Act::Clear;
}

}  // namespace possessedframelogic
