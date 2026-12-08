#pragma once
// Turning Death in the inventory (src/fixes/dollrotate.cpp): the picture's place on the stage, the mouse drag and the
// right stick turned into a yaw change for the game's PaperDoll. Pure logic, unit tested (tests/test_dollrotate.cpp).
#include <cmath>

namespace dollrotate {
constexpr double kPi = 3.14159265358979323846;
// The paper doll's picture: shape 136 at depth 1 of _root.m_PageMC (the bitmap "!paperdoll-nopack"), in m_PageMC units.
constexpr double kDollL = 490, kDollR = 1002, kDollT = 100, kDollB = 612;
// A drag across the whole picture's width turns Death once around.
constexpr double kRadPerUnit = 2 * kPi / (kDollR - kDollL);
// Right stick: XInput's right-stick dead zone, and the turn speed when the game's own (PaperDollDesc +0x58) is unusable.
constexpr int kStickDeadZone = 8689;
constexpr double kFallbackStickSpeed = kPi;  // radians a second at full tilt

struct Rect {
    double l = 0, r = 0, t = 0, b = 0;
};
// The picture in _root (stage) coordinates, from m_PageMC's _x / _y / _xscale / _yscale (percent).
inline Rect PictureRect(double pageX, double pageY, double xscale, double yscale) {
    double sx = xscale / 100, sy = yscale / 100;
    return Rect{pageX + kDollL * sx, pageX + kDollR * sx, pageY + kDollT * sy, pageY + kDollB * sy};
}
inline bool Inside(const Rect& r, double x, double y) { return x >= r.l && x < r.r && y >= r.t && y < r.b; }

// Stage units moved by the pointer -> radians (the page may be scaled: a drag across the picture is one turn).
inline double DragYaw(double dxStage, double xscale) {
    double sx = xscale / 100;
    return sx > 0.01 ? dxStage / sx * kRadPerUnit : 0;
}

// Right stick X (XInput, -32768..32767) -> radians this frame: past the dead zone, scaled to 0..1, times the speed.
inline double StickYaw(int thumbX, double speed, double dt) {
    if (!(speed > 0 && speed < 100)) speed = kFallbackStickSpeed;
    if (!(dt > 0 && dt < 0.5)) return 0;
    int mag = thumbX < 0 ? -thumbX : thumbX;
    if (mag <= kStickDeadZone) return 0;
    double v = static_cast<double>(mag - kStickDeadZone) / (32767 - kStickDeadZone);
    if (v > 1) v = 1;
    return (thumbX < 0 ? -v : v) * speed * dt;
}

// Keeps an angle in (-pi, pi] (the game adds to its yaw without wrapping).
inline double WrapAngle(double a) {
    if (!std::isfinite(a)) return 0;
    a = std::fmod(a, 2 * kPi);
    if (a > kPi) a -= 2 * kPi;
    if (a <= -kPi) a += 2 * kPi;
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
}  // namespace dollrotate
