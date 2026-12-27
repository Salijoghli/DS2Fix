#pragma once
// Turning Death in the inventory (src/fixes/dollrotate.cpp): the picture's place on the stage, the mouse drag and the
// right stick turned into a yaw change for the game's PaperDoll. Pure logic, unit tested (tests/test_dollrotate.cpp).
// The doll's yaw (doll+0x1D4) is in degrees: PaperDoll::update's turn back to the front multiplies it by pi / 180
// (the constant at 0x141F0CC20, set at startup to pi / 180.0), puts it on the root node as is, and the desc's own stick
// speed is 125 (degrees a second).
#include <cmath>

namespace dollrotate {
// The paper doll's picture: shape 136 at depth 1 of _root.m_PageMC (the bitmap "!paperdoll-nopack"), in m_PageMC units.
constexpr double kDollL = 490, kDollR = 1002, kDollT = 100, kDollB = 612;
// A drag across the whole picture's width turns Death once around.
constexpr double kDegPerUnit = 360.0 / (kDollR - kDollL);
// Drag right = the yaw grows: his front turns to the right, following the pointer (measured in game 2026-12-08).
constexpr double kDragSign = 1;
// Right stick: XInput's dead zone, and the turn speed when the game's own (PaperDollDesc +0x58) is unusable.
constexpr int kStickDeadZone = 8689;
constexpr double kFallbackStickSpeed = 180;  // degrees a second at full tilt
constexpr double kMaxStickSpeed = 3600;

struct Rect {
    double l = 0, r = 0, t = 0, b = 0;
};
// The picture in _root (stage) coordinates, from m_PageMC's _x / _y / _xscale / _yscale (percent).
inline Rect PictureRect(double pageX, double pageY, double xscale, double yscale) {
    double sx = xscale / 100, sy = yscale / 100;
    return Rect{pageX + kDollL * sx, pageX + kDollR * sx, pageY + kDollT * sy, pageY + kDollB * sy};
}
inline bool Inside(const Rect& r, double x, double y) { return x >= r.l && x < r.r && y >= r.t && y < r.b; }

// The hint under Death, "< Rotate >": its middle and top in m_PageMC units (between his feet and the button bar), the text's size, the
// controller's stick picture before the text, and the arrows at both ends, which turn him while the mouse button is held on them.
constexpr double kHintX = 746, kHintY = 597, kHintText = 17, kHintH = 24, kHintIcon = 26, kHintGap = 6, kArrowGap = 12, kArrowW = 10;
struct HintPlace {
    double icon = 0, text = 0, half = 0;  // left edge of the picture and of the text from the middle; half the width of both
};
inline HintPlace PlaceHint(double textWidth, bool icon) {
    const double w = textWidth + (icon ? kHintIcon + kHintGap : 0);
    return {-w / 2, -w / 2 + (icon ? kHintIcon + kHintGap : 0), w / 2};
}
// The arrow under the pointer (m_PageMC units): -1 left, 1 right, 0 none. A little room around each.
inline int ArrowAt(double x, double y, double half) {
    const double dx = x - kHintX, a = std::fabs(dx);
    if (half <= 0 || y < kHintY - 6 || y > kHintY + kHintH + 6 || a < half + kArrowGap / 2 || a > half + kArrowGap + kArrowW + 10) return 0;
    return dx < 0 ? -1 : 1;
}
constexpr double kArrowSpeed = 125;  // degrees a second, the game's own stick speed

// Stage units moved by the pointer -> degrees (the page may be scaled: a drag across the picture is one turn).
inline double DragYaw(double dxStage, double xscale) {
    double sx = xscale / 100;
    return sx > 0.01 ? kDragSign * dxStage / sx * kDegPerUnit : 0;
}

// Right stick X (XInput, -32768..32767) -> degrees this frame: past the dead zone, scaled to 0..1, times the speed
// (degrees a second), the same sign as the game's own turn (yaw += stick X * speed * dt).
inline double StickYaw(int thumbX, double speed, double dt) {
    if (!(speed > 0 && speed < kMaxStickSpeed)) speed = kFallbackStickSpeed;
    if (!(dt > 0 && dt < 0.5)) return 0;
    int mag = thumbX < 0 ? -thumbX : thumbX;
    if (mag <= kStickDeadZone) return 0;
    double v = static_cast<double>(mag - kStickDeadZone) / (32767 - kStickDeadZone);
    if (v > 1) v = 1;
    return (thumbX < 0 ? -v : v) * speed * dt;
}

// Keeps an angle in degrees in (-180, 180] (the game adds to its yaw without wrapping).
inline double WrapDegrees(double a) {
    if (!std::isfinite(a)) return 0;
    a = std::fmod(a, 360.0);
    if (a > 180) a -= 360;
    if (a <= -180) a += 360;
    return a;
}

// The left button drag. A drag starts only on a press (button down now, up the frame before) that `startHere` allows
// (asked only on that press: pointer on the picture, not on a clickable clip); it moves while the button is held and
// ends on the release. A press that started elsewhere never turns into a drag when the pointer reaches the picture.
struct Drag {
    bool active = false;
    bool wasDown = false;
    double lastX = 0;

    // Stage units the pointer moved this frame while dragging (0 otherwise).
    template <class StartHere>
    double Step(bool down, double x, StartHere&& startHere) {
        double dx = 0;
        if (!down) {
            active = false;
        } else if (!wasDown) {
            active = startHere();
            lastX = x;
        } else if (active) {
            dx = x - lastX;
            lastX = x;
        }
        wasDown = down;
        return dx;
    }
    void Reset() { *this = Drag(); }
};

// Room above Death's head in the picture. The game's doll camera (PaperDoll::update) is level: eye (0, dist, height),
// target (0, 0, height), vertical FOV `fovRad` (PaperDollDesc +0x40, 45 degrees), so at Death's plane it shows the
// heights height +- dist * tan(fov / 2); with the desc's framing (distance 90, height 30 at the starting zoom) the
// tips of the horns the Abyssal shoulders put on his head end at the top edge. Headroom adds `topExtra` (a fraction of
// that view's height) above it and keeps the bottom where it is (the feet stay put): the eye moves back and up. Bad
// input: unchanged.
struct DollCamera {
    double dist = 0, height = 0;
};
constexpr double kMaxTopExtra = 0.5;
inline DollCamera Headroom(double dist, double height, double fovRad, double topExtra) {
    DollCamera c{dist, height};
    if (!std::isfinite(dist) || !std::isfinite(height) || !std::isfinite(fovRad) || !std::isfinite(topExtra)) return c;
    if (!(dist > 0.01 && dist < 100000) || !(fovRad > 0.01 && fovRad < 3.0) || !(topExtra > 0)) return c;
    if (topExtra > kMaxTopExtra) topExtra = kMaxTopExtra;
    double t = std::tan(fovRad / 2), half = dist * t, extra = 2 * half * topExtra;
    c.dist = (half + extra / 2) / t;
    c.height = height + extra / 2;
    return c;
}
}  // namespace dollrotate
