#pragma once
// HUD layout presets ([HUDLayout] Preset): one choice that sets X / Y / Scale of every movable HUD part at once.
// Pure, unit tested (tests/test_hudpresets.cpp) without a game; fixes/hud.cpp measures each part on screen and
// settings.cpp writes the result through the normal settings::Write path.
//
// The presets are not fixed numbers: the game places its parts in pixels that depend on the resolution and the
// aspect ratio, so a preset is a rule applied to where the game itself puts each part right now (the "default rect":
// the part's visible content as the game draws it, in pixels), on the current screen:
//   Original  every part where the game puts it (X 0, Y 0, Scale 100).
//   Compact   80% size, and half as far from the screen edges it sits at.
//   Centered  parts outside the centred 16:9 area (ultrawide screens) are pulled in, keeping their distance from
//             the edge, now the edge of that area; same size. On 16:9 and narrower screens nothing moves.
//   Large     125% size (TV / readability), same distance from the edges; never larger than the screen.
// Each part is anchored to the screen edges nearest to it (left / right third, top / bottom third; the middle third
// keeps the part's centre). Every result is kept inside the screen.

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace hudpresets {

enum Level { kOriginal, kCompact, kCentered, kLarge, kCount };
constexpr int kCustom = kCount;  // the player moved or scaled a part himself

// Ini text of each level, then Custom (Choice values of [HUDLayout] Preset, in menu order).
inline constexpr const wchar_t* kNames[kCount + 1] = {L"Original", L"Compact", L"Centered", L"Large", L"Custom"};
inline constexpr int kDefault = kOriginal;

// The movable parts, in [HUDLayout] order: ini keys <Part>X, <Part>Y, <Part>Scale.
constexpr int kParts = 6;
inline constexpr const wchar_t* kPartKeys[kParts] = {L"Health", L"Potions", L"ActiveGear", L"BossHealth", L"ButtonPrompts",
                                                     L"Souls"};

constexpr double kCompactScale = 80, kLargeScale = 125;
constexpr double kCompactMargin = 0.5;  // Compact: this much of the distance to the anchored edge is kept
constexpr double kXRange = 1280, kYRange = 720, kScaleMin = 10, kScaleMax = 400;  // the settings' ranges

inline int Index(const wchar_t* name) {
    for (int i = 0; i <= kCount; ++i)
        if (_wcsicmp(kNames[i], name) == 0) return i;
    return -1;
}

// A [HUDLayout] key that a preset sets (<Part>X / Y / Scale).
inline bool IsMember(const wchar_t* section, const wchar_t* key) {
    if (_wcsicmp(section, L"HUDLayout") != 0) return false;
    for (auto* p : kPartKeys) {
        size_t n = std::wcslen(p);
        if (_wcsnicmp(key, p, n) != 0) continue;
        const wchar_t* rest = key + n;
        if (_wcsicmp(rest, L"X") == 0 || _wcsicmp(rest, L"Y") == 0 || _wcsicmp(rest, L"Scale") == 0) return true;
    }
    return false;
}

struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
    double w() const { return r - l; }
    double h() const { return b - t; }
};

// One part, measured in pixels: `def` = its visible content where the game puts it (no DS2Fix move), (px, py) = the
// point its Scale is applied about (where the game puts it), `unit` = pixels per HUD unit of its X / Y.
struct Part {
    bool valid = false;
    Rect def;
    double px = 0, py = 0;
    double unit = 1;
};

struct Layout {
    double x = 0, y = 0, scale = 100;  // [HUDLayout] <Part>X / Y / Scale
};

// Where the part's content ends up with this layout (pixels).
inline Rect Place(const Part& p, const Layout& l) {
    double s = l.scale / 100.0;
    double left = p.px + l.x * p.unit + s * (p.def.l - p.px);
    double top = p.py + l.y * p.unit + s * (p.def.t - p.py);
    return {left, top, left + s * p.def.w(), top + s * p.def.h()};
}

inline bool Inside(const Rect& r, double w, double h, double tolerance = 0) {
    return r.l >= -tolerance && r.t >= -tolerance && r.r <= w + tolerance && r.b <= h + tolerance;
}

enum Anchor { kStart, kMiddle, kEnd };
inline Anchor AnchorOf(double lo, double hi, double size) {
    double c = (lo + hi) / 2;
    return c < size / 3 ? kStart : c > size * 2 / 3 ? kEnd : kMiddle;
}

// New low edge on one axis for content [lo, hi] that becomes `n` long, on a screen [0, size]. `marginMul` scales
// the distance to the anchored edge; [regLo, regHi] is the area the part must sit in (the whole screen, or the
// centred 16:9 area for Centered), only used when the part is outside it.
inline double AxisPlace(double lo, double hi, double n, double size, double marginMul, double regLo, double regHi) {
    Anchor a = AnchorOf(lo, hi, size);
    double newLo;
    bool inRegion = lo >= regLo - 0.5 && hi <= regHi + 0.5;
    if (a == kMiddle) newLo = (lo + hi) / 2 - n / 2;
    else if (a == kStart) newLo = (inRegion ? 0 : regLo) + std::max(lo, 0.0) * marginMul;
    else newLo = (inRegion ? size : regHi) - std::max(size - hi, 0.0) * marginMul - n;
    if (n >= size) return (size - n) / 2;
    return std::clamp(newLo, 0.0, size - n);
}

// The layout of preset `level` for one part on a w x h pixel screen. Original (or a part that could not be
// measured) = the game's own layout.
inline Layout Compute(int level, const Part& p, double w, double h) {
    Layout out;
    if (!p.valid || level <= kOriginal || level >= kCount || w <= 0 || h <= 0 || p.unit <= 0 || p.def.w() <= 0 ||
        p.def.h() <= 0)
        return out;
    double s = level == kCompact ? kCompactScale : level == kLarge ? kLargeScale : 100;
    s = std::min({s, std::floor(100.0 * w / p.def.w()), std::floor(100.0 * h / p.def.h())});  // never larger than the screen
    s = std::clamp(s, kScaleMin, kScaleMax);
    double nw = p.def.w() * s / 100, nh = p.def.h() * s / 100;
    double marginMul = level == kCompact ? kCompactMargin : 1.0;
    double regW = level == kCentered ? std::min(w, h * 16.0 / 9.0) : w;
    double regLo = (w - regW) / 2, regHi = regLo + regW;
    if (level == kCentered && p.def.l >= regLo - 0.5 && p.def.r <= regHi + 0.5) return out;  // already in the area
    double left = AxisPlace(p.def.l, p.def.r, nw, w, marginMul, regLo, regHi);
    double top = level == kCentered ? std::clamp(p.def.t, 0.0, std::max(0.0, h - nh))
                                    : AxisPlace(p.def.t, p.def.b, nh, h, marginMul, 0, h);
    // left = px + x * unit + s * (def.l - px)  ->  x
    double k = s / 100;
    double xf = (left - p.px - k * (p.def.l - p.px)) / p.unit;
    double yf = (top - p.py - k * (p.def.t - p.py)) / p.unit;
    // Whole units, rounded toward the inside of the screen when plain rounding would put an edge just outside.
    out.scale = s;
    out.x = std::round(xf);
    out.y = std::round(yf);
    Rect r = Place(p, out);
    if (r.l < 0) out.x = std::ceil(xf);
    else if (r.r > w) out.x = std::floor(xf);
    if (r.t < 0) out.y = std::ceil(yf);
    else if (r.b > h) out.y = std::floor(yf);
    out.x = std::clamp(out.x, -kXRange, kXRange);
    out.y = std::clamp(out.y, -kYRange, kYRange);
    if (out.x == 0) out.x = 0;  // no "-0" in the ini
    if (out.y == 0) out.y = 0;
    return out;
}

}  // namespace hudpresets
