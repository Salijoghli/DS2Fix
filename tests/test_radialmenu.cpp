#include <doctest/doctest.h>

#include <cmath>

#include "radialmenulogic.h"

using namespace radialmenu;

namespace {
// The eight options of the wheel around its middle (400, 300), 100 px out, the first at the top, clockwise on screen.
struct Wheel {
    Item items[8];
    Wheel() {
        for (int i = 0; i < 8; ++i) {
            double a = -kPi / 2 + i * kPi / 4;
            items[i] = {400 + 100 * std::cos(a), 300 + 100 * std::sin(a), true};
        }
    }
    // The option at angle a (index), -1 if none.
    int At(double a) const {
        for (int i = 0; i < 8; ++i)
            if (std::fabs(std::remainder(std::atan2(items[i].y - 300, items[i].x - 400) - a, 2 * kPi)) < 1e-6) return i;
        return -1;
    }
};
}  // namespace

TEST_CASE("Radial menu: the mouse cursor selects only outside the deadzone, by its direction") {
    Cursor c;
    double ux = 0, uy = 0;
    CHECK_FALSE(Move(c, 20, 0, ux, uy));  // a small nudge selects nothing
    CHECK(Move(c, 20, 0, ux, uy));        // 40 counts out: right
    CHECK(ux == doctest::Approx(1));
    CHECK(uy == doctest::Approx(0));
    CHECK(Move(c, -40, 40, ux, uy));  // now straight down (screen y down)
    CHECK(ux == doctest::Approx(0).epsilon(1e-9));
    CHECK(uy == doctest::Approx(1));
    CHECK(std::hypot(ux, uy) == doctest::Approx(1));  // a unit vector: the movie needs length >= 0.9
}

TEST_CASE("Radial menu: the cursor is clamped to the circle, so turning back is quick") {
    Cursor c;
    double ux, uy;
    CHECK(Move(c, 5000, 0, ux, uy));
    CHECK(c.x == doctest::Approx(kRadius));
    CHECK(c.y == doctest::Approx(0));
    // a movement the radius long the other way lands near the middle, not 4800 counts out
    CHECK_FALSE(Move(c, -kRadius + 10, 0, ux, uy));
    CHECK(std::hypot(c.x, c.y) < kDeadzone);
}

TEST_CASE("Radial menu: wheel steps go to the next usable item, skipping the current and the unusable ones") {
    Wheel w;
    double best = 0;
    // no selection yet: the first step clockwise lands on the top item (start just before the top)
    Cursor none;
    REQUIRE(NextItem(StartAngle(none, 1), 1, w.items, 8, 400, 300, best));
    CHECK(w.At(best) == 0);
    REQUIRE(NextItem(StartAngle(none, -1), -1, w.items, 8, 400, 300, best));
    CHECK(w.At(best) == 0);
    // from item 0 clockwise: item 1; counter-clockwise: item 7
    Cursor on0 = OnAngle(-kPi / 2);
    REQUIRE(NextItem(StartAngle(on0, 1), 1, w.items, 8, 400, 300, best));
    CHECK(w.At(best) == 1);
    REQUIRE(NextItem(StartAngle(on0, -1), -1, w.items, 8, 400, 300, best));
    CHECK(w.At(best) == 7);
    // items 1 and 2 not usable: clockwise from 0 goes to 3
    w.items[1].active = w.items[2].active = false;
    REQUIRE(NextItem(StartAngle(on0, 1), 1, w.items, 8, 400, 300, best));
    CHECK(w.At(best) == 3);
    // the step puts the cursor on the item, at the circle's edge
    Cursor c = OnAngle(best);
    CHECK(std::hypot(c.x, c.y) == doctest::Approx(kRadius));
    CHECK(std::atan2(c.y, c.x) == doctest::Approx(best));
}

TEST_CASE("Radial menu: a wheel step with one usable item stays on it; none usable: no step") {
    Wheel w;
    for (auto& it : w.items) it.active = false;
    double best = 123;
    CHECK_FALSE(NextItem(0, 1, w.items, 8, 400, 300, best));
    CHECK(best == 123);
    w.items[4].active = true;  // bottom
    Cursor on4 = OnAngle(kPi / 2);
    REQUIRE(NextItem(StartAngle(on4, 1), 1, w.items, 8, 400, 300, best));
    CHECK(w.At(best) == 4);  // all the way round to itself
}

TEST_CASE("Radial menu: mouse wheel notches, the part of a notch kept, nothing while closed") {
    long keep = 0;
    CHECK(WheelNotches(-120, true, keep) == -1);  // one notch down: clockwise
    CHECK(keep == 0);
    CHECK(WheelNotches(250, true, keep) == 2);
    CHECK(keep == 10);
    CHECK(WheelNotches(60, true, keep) == 0);  // half a notch (smooth wheels): kept until it adds up
    CHECK(keep == 60);
    CHECK(WheelNotches(-130, true, keep) == -1);
    CHECK(keep == -10);
    CHECK(WheelNotches(480, false, keep) == 0);  // closed: no steps, nothing kept for later
    CHECK(keep == 0);
}

TEST_CASE("Radial menu: Tab closes the open wheel (Escape), the opening press's release is left alone") {
    bool remap = false;
    // Tab down opens the wheel (it is not open yet): the game's
    CHECK_FALSE(TabToEscape(true, false, remap));
    // the release of that press, wheel now open: still the game's (or the wheel would close at once)
    CHECK_FALSE(TabToEscape(false, true, remap));
    // a new press while open: Escape, and its release too even though the wheel has closed by then
    CHECK(TabToEscape(true, true, remap));
    CHECK(TabToEscape(false, false, remap));
    CHECK_FALSE(remap);
    // key repeat while held open: every repeat is Escape
    CHECK(TabToEscape(true, true, remap));
    CHECK(TabToEscape(true, false, remap));
    CHECK(TabToEscape(false, false, remap));
    CHECK_FALSE(TabToEscape(true, false, remap));  // closed wheel: Tab opens it again
}
