#pragma once
// Minimap marker placement (fixes/minimap.cpp): where the game draws the minimap's markers against where the
// minimap itself is, at any screen aspect ratio. Pure maths, unit tested (tests/test_minimap.cpp).
//
// The game (HudMinimap init, 0x1402893C8) turns its MapOffset / MapRadius / RadiusOffset properties (hudcanvas stage
// units, 1280 x 720 stage) into pixels for a W x H window as if the stage were scaled to the window's WIDTH and
// centred vertically: k = W / 1280,
//   +0x1C4 = k * MapRadius,  +0x1C8 = k * MapOffset.x,  +0x1CC = k * MapOffset.y + (H - 720 k) / 2,
//   +0x1A0 = RadiusOffset * W   (RadiusOffset itself, -1/1280 by default, is overwritten in place).
// The marker pass then puts the minimap centre at (+0x1C8 + +0x1C4 / 2, +0x1CC + +0x1C4 / 2) and the ring at
// +0x1C4 / 2 + +0x1A0 pixels. The minimap picture is a clip of the hudcanvas movie, which is shown whole and centred
// (ShowAll: scale s = min(W / 1280, H / 720)). Up to 16:9 (and on narrower screens: 16:10, 4:3) both are the same.
// Wider than 16:9 the movie is scaled to the HEIGHT and centred sideways, so the game's markers sit too far right
// and down and on a ring too large (21:9: 4/3 of the size, ~250 px right at 2560x1080): drawn outside the minimap.
#include <algorithm>
#include <cmath>

namespace minimaplogic {
constexpr double kStageW = 1280.0, kStageH = 720.0;

// HudMinimap fields (floats in the object).
struct Fields {
    float radiusOffset = 0;  // +0x1A0: RadiusOffset * W after init
    float mapRadius = 0;     // +0x1A4: MapRadius (stage units, 189 by default)
    float offX = 0, offY = 0;  // +0x1A8 / +0x1AC: MapOffset (stage units: the minimap box's top-left, 1044 / 482)
    float radius = 0;        // +0x1C4: MapRadius in pixels
    float x = 0, y = 0;      // +0x1C8 / +0x1CC: MapOffset in pixels
};

// The four values the marker pass reads.
struct Placement {
    float radiusOffset = 0, radius = 0, x = 0, y = 0;
};

// What the game's init stores for a W x H window (the same float operations as 0x1402893C8), from the raw properties
// (`f.radiusOffset` = the property, not yet multiplied). For the tests.
inline Fields GameInit(Fields f, float w, float h) {
    float k = w / 1280.0f;
    f.radiusOffset = w * f.radiusOffset;
    f.radius = k * f.mapRadius;
    f.x = k * f.offX;
    f.y = k * f.offY;
    float extra = (h - k * 720.0f) * 0.5f;
    f.y = extra + f.y;
    return f;
}

inline Placement Of(const Fields& f) { return {f.radiusOffset, f.radius, f.x, f.y}; }

// The placement for the hudcanvas stage shown whole and centred in a W x H window (ShowAll), from the fields as the
// game's init left them. False if they can't be read back (no MapRadius: the init's scale is unknown).
// A moved minimap ([HUDLayout] Minimap*, minimapmovelogic.h): the stage circle goes through p -> (tx, ty) + k p first,
// the same transform the minimap clip gets (k 1, t 0: the game's place).
inline bool Correct(const Fields& f, double w, double h, Placement& out, double k = 1, double tx = 0, double ty = 0) {
    if (!(w > 0 && h > 0) || !(std::fabs(f.mapRadius) > 1e-3f) || !(std::fabs(f.radius) > 1e-3f) || !(k > 0)) return false;
    double kInit = static_cast<double>(f.radius) / f.mapRadius;  // the init's W / 1280
    double ro1280 = f.radiusOffset / kInit;                       // RadiusOffset * 1280 (stage units)
    double s = std::min(w / kStageW, h / kStageH);
    double ox = (w - kStageW * s) / 2, oy = (h - kStageH * s) / 2;
    out.radius = static_cast<float>(s * k * f.mapRadius);
    out.x = static_cast<float>(ox + s * (tx + k * f.offX));
    out.y = static_cast<float>(oy + s * (ty + k * f.offY));
    out.radiusOffset = static_cast<float>(ro1280 * k * s);
    return std::isfinite(out.radius) && std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.radiusOffset);
}

// Whether `want` differs from what the game has by more than `tol` pixels anywhere (the fix only writes then, so up
// to 16:9 the game's own numbers are used untouched). Half a pixel: the "16:9" modes that are a hair wider (1366x768:
// 0.2 px apart) keep the game's numbers too.
inline bool Differs(const Placement& have, const Placement& want, double tol = 0.5) {
    return std::fabs(have.radiusOffset - want.radiusOffset) > tol || std::fabs(have.radius - want.radius) > tol ||
           std::fabs(have.x - want.x) > tol || std::fabs(have.y - want.y) > tol;
}

// The screen is wider than 16:9 (by more than rounding: 1366x768 counts as 16:9).
inline bool Wide(double w, double h) { return w * 9 > h * 16 + 8; }

// What the game's init gives for a W x H window started fresh at that size, from the fields as an init at any size
// left them (MapRadius / MapOffset are kept; +0x1A0 = RadiusOffset * the init's width). The game keeps its init's
// values over a live resolution change, so after one its numbers are those of the size it started at. False if the
// fields can't be read back.
inline bool FreshGame(const Fields& f, float w, float h, Placement& out) {
    if (!(std::fabs(f.mapRadius) > 1e-3f) || !(std::fabs(f.radius) > 1e-3f) || !(w > 0 && h > 0)) return false;
    Fields raw = f;
    raw.radiusOffset = f.radiusOffset / (1280.0f * (f.radius / f.mapRadius));
    out = Of(GameInit(raw, w, h));
    return true;
}

// The marker pass's circle (pixels, before the canvas' base transform): centre and ring radius.
struct Circle {
    double x = 0, y = 0, r = 0;
};
inline Circle PassCircle(const Placement& p) {
    return {p.x + p.radius * 0.5, p.y + p.radius * 0.5, p.radius * 0.5 + p.radiusOffset};
}

// The minimap circle where the movie draws it: the stage circle (MapOffset + MapRadius / 2, radius MapRadius / 2 +
// RadiusOffset * 1280) through the ShowAll mapping of a W x H window.
inline Circle StageCircle(double offX, double offY, double mapRadius, double ro1280, double w, double h) {
    double s = std::min(w / kStageW, h / kStageH);
    double ox = (w - kStageW * s) / 2, oy = (h - kStageH * s) / 2;
    return {ox + s * (offX + mapRadius / 2), oy + s * (offY + mapRadius / 2), s * (mapRadius / 2 + ro1280)};
}

// ---- For the probe (minimaptest.cpp)

// Stage -> window pixels from Stage.visibleRect (the part of the stage that fills the window); ShowAll if unknown.
struct StageMap {
    double sx = 1, sy = 1, ox = 0, oy = 0;
    double X(double x) const { return ox + x * sx; }
    double Y(double y) const { return oy + y * sy; }
};
inline StageMap FromVisibleRect(double vx, double vy, double vw, double vh, double w, double h) {
    StageMap m;
    m.sx = w / vw, m.sy = h / vh, m.ox = -vx * m.sx, m.oy = -vy * m.sy;
    return m;
}
inline StageMap ShowAll(double w, double h) {
    StageMap m;
    double s = std::min(w / kStageW, h / kStageH);
    m.sx = m.sy = s, m.ox = (w - kStageW * s) / 2, m.oy = (h - kStageH * s) / 2;
    return m;
}

// A marker at (x, y) lies outside the circle `c` by more than `tol` pixels.
inline bool Outside(double x, double y, const Circle& c, double tol) {
    return std::hypot(x - c.x, y - c.y) > c.r + tol;
}
// The probe's live sizes (minimaptest.cpp) on the monitor it runs on: a size the monitor holds (w <= monW, h <= monH)
// stays; a larger one (3840x1080 on a 2560x1440 monitor ended at a 3620x2036 back buffer and showed a garbage frame
// at the switch) becomes the largest size of the same shape that fits, both sides even (32:9 on 2560x1440: 2560x720).
// Unknown monitor (0): as asked.
struct FitSize {
    int w = 0, h = 0;
    bool changed = false;
};
inline FitSize FitToMonitor(int w, int h, int monW, int monH) {
    FitSize f{w, h, false};
    if (w <= 0 || h <= 0 || monW <= 0 || monH <= 0 || (w <= monW && h <= monH)) return f;
    double k = std::min(static_cast<double>(monW) / w, static_cast<double>(monH) / h);
    f.w = static_cast<int>(std::floor(w * k / 2)) * 2;
    f.h = static_cast<int>(std::floor(h * k / 2)) * 2;
    f.changed = true;
    return f;
}
}  // namespace minimaplogic
