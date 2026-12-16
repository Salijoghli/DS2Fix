#pragma once
// The health block of the character menu's Character Stats panel (fixes/hud.cpp): where it belongs at any screen aspect
// ratio. Pure maths, unit tested (tests/test_menuhealth.cpp).
//
// The Character and Inventory pages draw a second copy of the HudHealth movie (XP / health / wrath bars and the
// medallion) over the panel. The game takes its rectangle (stage units of a 1280 x 720 screen: 834.5, 194, 480 x 204.8)
// as fractions of the WINDOW: left 0.652 W, top 0.269 H, 0.375 W x 0.284 H. The menu's own movies are shown whole and
// centred (ShowAll: scale min(W / 1280, H / 720)), so on a screen that isn't 16:9 the block leaves the panel: at 21:9 it
// sits ~220 px too far right at 2560x1080 (~300 at 3440x1440), at 32:9 right of the whole menu, at 16:10 ~10 px too high.
// The fix maps the same stage rectangle the way the menu is shown.
#include <algorithm>
#include <cmath>

namespace menuhealth {
constexpr double kStageW = 1280.0, kStageH = 720.0;

struct Box {
    int l = 0, t = 0, w = 0, h = 0;
};

// A rectangle the game could have given the menu's copy: only part of the window, and not at the left edge, where the
// HUD's own health bars are (they are never to be moved by this).
inline bool Candidate(const Box& b, int bufferW, int bufferH) {
    return bufferW > 0 && bufferH > 0 && b.w > 0 && b.h > 0 && b.w < bufferW && b.h < bufferH && b.l * 4 > bufferW;
}

// The rectangle where the menu's stage has it. False (out untouched) when that is the game's own within rounding: 16:9.
inline bool Fix(const Box& b, int bufferW, int bufferH, Box& out) {
    if (!Candidate(b, bufferW, bufferH)) return false;
    const double kx = bufferW / kStageW, ky = bufferH / kStageH, k = std::min(kx, ky);
    const double ox = (bufferW - kStageW * k) / 2, oy = (bufferH - kStageH * k) / 2;
    const double l = ox + b.l / kx * k, t = oy + b.t / ky * k, w = b.w / kx * k, h = b.h / ky * k;
    if (std::fabs(l - b.l) < 1.5 && std::fabs(t - b.t) < 1.5 && std::fabs(w - b.w) < 1.5 && std::fabs(h - b.h) < 1.5)
        return false;
    out = {static_cast<int>(std::lround(l)), static_cast<int>(std::lround(t)), static_cast<int>(std::lround(w)),
           static_cast<int>(std::lround(h))};
    return true;
}

// For the probe: the part of the 600 x 256 HudHealth stage `x0..x1` (stage units of that movie, shown whole and centred in
// `b`) as stage units of the menu (ShowAll), so every screen size can be compared with 16:9.
struct Span {
    double l = 0, r = 0, top = 0;
};
inline Span OnMenuStage(const Box& b, int bufferW, int bufferH, double x0, double x1, double y0) {
    const double k = std::min(bufferW / kStageW, bufferH / kStageH);
    const double ox = (bufferW - kStageW * k) / 2, oy = (bufferH - kStageH * k) / 2;
    const double s = std::min(b.w / 600.0, b.h / 256.0);
    const double bx = b.l + (b.w - 600 * s) / 2, by = b.t + (b.h - 256 * s) / 2;
    return {(bx + x0 * s - ox) / k, (bx + x1 * s - ox) / k, (by + y0 * s - oy) / k};
}
}  // namespace menuhealth
