#pragma once
// Radial menu (Tab wheel, fixes/radialmenu.cpp): the mouse's virtual cursor, the mouse wheel's steps from item to item
// and Tab closing the wheel. Pure logic, unit tested (tests/test_radialmenu.cpp).
#include <cmath>

namespace radialmenu {
constexpr double kRadius = 200;   // mouse counts: the virtual cursor is clamped to this circle
constexpr double kDeadzone = 35;  // closer to the middle than this the selection doesn't change
constexpr double kPi = 3.14159265358979;

struct Cursor {
    double x = 0, y = 0;  // mouse counts from the wheel's middle (screen axes: y down)
};

// A mouse movement while the wheel is open: the cursor moves by it and is clamped to the circle. True when the cursor
// is out of the deadzone: then (ux, uy) is its direction as a unit vector (the movie needs length >= 0.9 to select).
inline bool Move(Cursor& c, double dx, double dy, double& ux, double& uy) {
    c.x += dx;
    c.y += dy;
    double len = std::sqrt(c.x * c.x + c.y * c.y);
    if (len > kRadius) {
        c.x *= kRadius / len;
        c.y *= kRadius / len;
        len = kRadius;
    }
    if (len < kDeadzone) return false;
    ux = c.x / len;
    uy = c.y / len;
    return true;
}

// The wheel's options as the movie places them (its m_Option<n> clips), and whether each one can be picked.
struct Item {
    double x = 0, y = 0;
    bool active = false;
};

// Where a wheel step starts: the cursor's direction, or with no selection yet (inside the deadzone) just past the top,
// so the first step lands on the item next to the top. dir: 1 clockwise (screen y is down: + angle), -1 the other way.
inline double StartAngle(const Cursor& c, int dir) {
    return std::hypot(c.x, c.y) >= kDeadzone ? std::atan2(c.y, c.x) : -kPi / 2 - dir * 0.2;
}

// The next usable item from angle `cur` in direction dir (the one at `cur` itself is skipped), around the wheel's
// middle (cx, cy). False if no item is usable; else its angle in `best`.
inline bool NextItem(double cur, int dir, const Item* items, int n, double cx, double cy, double& best) {
    double bestDelta = 10;
    for (int i = 0; i < n; ++i) {
        if (!items[i].active) continue;
        double a = std::atan2(items[i].y - cy, items[i].x - cx);
        double delta = (a - cur) * dir;          // angle to travel in the step direction
        while (delta <= 0.05) delta += 2 * kPi;  // skip the current item
        while (delta > 2 * kPi + 0.05) delta -= 2 * kPi;
        if (delta < bestDelta) bestDelta = delta, best = a;
    }
    return bestDelta <= 2 * kPi + 0.05;
}

// The cursor put on an item's angle (the edge of the circle, as if the mouse had moved there).
inline Cursor OnAngle(double a) { return {std::cos(a) * kRadius, std::sin(a) * kRadius}; }

// The mouse wheel: `dw` = wheel total now minus the total last used (120 per notch). Returns the whole notches to step
// (> 0 = scrolled up: counter-clockwise; down = clockwise); `keep` = how much of dw stays unused for the next frame
// (part of a notch). Closed wheel: nothing is kept (movement from before it opened never counts).
inline int WheelNotches(long dw, bool open, long& keep) {
    if (!open) {
        keep = 0;
        return 0;
    }
    if (dw >= 120 || dw <= -120) {
        keep = dw % 120;
        return static_cast<int>(dw / 120);
    }
    keep = dw;
    return 0;
}

// Tab while the wheel is open closes it: the press (and its release) become Escape, the movie's Back. The release of
// the Tab press that opened the wheel is left alone (or the wheel would close at once). `remap`: a Tab press is being
// turned into Escape (kept between the press and its release). True = send this event as Escape.
inline bool TabToEscape(bool down, bool open, bool& remap) {
    if (down && open) remap = true;
    if (!remap) return false;
    if (!down) remap = false;
    return true;
}
}  // namespace radialmenu
