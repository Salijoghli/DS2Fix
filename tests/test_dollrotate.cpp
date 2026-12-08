#include <doctest/doctest.h>

#include <cmath>

#include "dollrotatelogic.h"

using namespace dollrotate;

TEST_CASE("doll rotate: the picture's place follows m_PageMC") {
    Rect r = PictureRect(0, 0, 100, 100);
    CHECK(r.l == 490);
    CHECK(r.r == 1002);
    CHECK(r.t == 100);
    CHECK(r.b == 612);
    // The page slides in from the right (x 140 on the first frame) and could be scaled.
    r = PictureRect(140, 10, 50, 50);
    CHECK(r.l == doctest::Approx(385));
    CHECK(r.r == doctest::Approx(641));
    CHECK(r.t == doctest::Approx(60));
    CHECK(r.b == doctest::Approx(316));
    CHECK(Inside(PictureRect(0, 0, 100, 100), 746, 356));
    CHECK_FALSE(Inside(PictureRect(0, 0, 100, 100), 489, 356));
    CHECK_FALSE(Inside(PictureRect(0, 0, 100, 100), 746, 99));
    CHECK_FALSE(Inside(PictureRect(0, 0, 100, 100), 1002, 356));
}

TEST_CASE("doll rotate: a drag across the picture is one turn (degrees, the game's unit), at any page scale") {
    // The yaw is in degrees (2026-12-08: radians kept it within +-3.14 degrees, Death never turned).
    CHECK(DragYaw(512, 100) == doctest::Approx(kDragSign * 360));
    CHECK(DragYaw(-256, 100) == doctest::Approx(kDragSign * -180));
    CHECK(DragYaw(256, 50) == doctest::Approx(kDragSign * 360));  // half-size page: half the stage units, same turn
    CHECK(DragYaw(100, 0) == 0);
    // A short drag still turns visibly (not a fraction of a degree): 50 units = ~35 degrees.
    CHECK(std::abs(DragYaw(50, 100)) > 30);
}

TEST_CASE("doll rotate: right stick dead zone, scale and speed (degrees a second)") {
    CHECK(StickYaw(0, 125, 0.016) == 0);
    CHECK(StickYaw(8000, 125, 0.016) == 0);
    CHECK(StickYaw(-8689, 125, 0.016) == 0);
    // The game's desc speed (125, logged in game): full tilt for 0.1 s = 12.5 degrees, the game's own sign.
    CHECK(StickYaw(32767, 125, 0.1) == doctest::Approx(12.5));
    CHECK(StickYaw(-32768, 125, 0.1) == doctest::Approx(-12.5));
    CHECK(StickYaw(32767, 2, 0.5 - 1e-9) == doctest::Approx(1.0).epsilon(1e-6));
    // Halfway past the dead zone: half speed.
    int half = kStickDeadZone + (32767 - kStickDeadZone) / 2;
    CHECK(StickYaw(half, 100, 0.1) == doctest::Approx(5).epsilon(0.01));
    // An unusable speed falls back; an odd frame time turns nothing.
    CHECK(StickYaw(32767, 0, 0.1) == doctest::Approx(kFallbackStickSpeed * 0.1));
    CHECK(StickYaw(32767, 1e9, 0.1) == doctest::Approx(kFallbackStickSpeed * 0.1));
    CHECK(StickYaw(32767, 125, 0) == 0);
    CHECK(StickYaw(32767, 125, 3) == 0);
}

TEST_CASE("doll rotate: angles stay in (-180, 180] degrees") {
    CHECK(WrapDegrees(0) == 0);
    CHECK(WrapDegrees(90) == doctest::Approx(90));  // a real turn is kept (radians wrapping would cut it to ~-4.25)
    CHECK(WrapDegrees(180) == doctest::Approx(180));
    CHECK(WrapDegrees(-180) == doctest::Approx(180));
    CHECK(WrapDegrees(270) == doctest::Approx(-90));
    CHECK(WrapDegrees(-450) == doctest::Approx(-90));
    CHECK(WrapDegrees(40 * 360 + 0.5) == doctest::Approx(0.5));
    CHECK(WrapDegrees(NAN) == 0);
}

TEST_CASE("doll rotate: a drag starts only on a press on the picture and ends on the release") {
    Drag d;
    int asked = 0;
    auto yes = [&] { ++asked; return true; };
    auto no = [&] { ++asked; return false; };
    // Pointer moves with the button up: nothing.
    CHECK(d.Step(false, 600, yes) == 0);
    CHECK(d.Step(false, 650, yes) == 0);
    CHECK(asked == 0);
    // Press on the picture: no turn on the press frame, then the movement.
    CHECK(d.Step(true, 700, yes) == 0);
    CHECK(asked == 1);
    CHECK(d.active);
    CHECK(d.Step(true, 720, yes) == 20);
    CHECK(d.Step(true, 710, yes) == -10);
    CHECK(asked == 1);  // asked only on the press
    // Release ends it.
    CHECK(d.Step(false, 800, yes) == 0);
    CHECK_FALSE(d.active);
    CHECK(d.Step(false, 900, yes) == 0);
    // A press on a clickable clip (an item tile) never drags, also when the pointer then crosses the picture.
    CHECK(d.Step(true, 500, no) == 0);
    CHECK_FALSE(d.active);
    CHECK(d.Step(true, 700, yes) == 0);
    CHECK(d.Step(true, 760, yes) == 0);
    CHECK(asked == 2);
    CHECK(d.Step(false, 760, yes) == 0);
    // Reset (inventory left mid-drag) forgets the held button: the next frame with it down counts as a press.
    CHECK(d.Step(true, 700, yes) == 0);
    d.Reset();
    CHECK(d.Step(true, 720, yes) == 0);
    CHECK(d.active);
    CHECK(d.Step(true, 730, yes) == 10);
}
