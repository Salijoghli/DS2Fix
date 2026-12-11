#include <doctest/doctest.h>

#include "itemhelplogic.h"
#include "possessedframelogic.h"

using namespace possessedframelogic;

TEST_CASE("possessedframe: the movie's frame per rarity") {
    CHECK(FrameOf(4) == 6);  // legendary
    CHECK(kPossessedFrame == 7);
    CHECK(FrameOf(0) == 2);  // common
}

TEST_CASE("possessedframe: hex colours") {
    Rgb c = ParseHex("0xff3f3f");
    CHECK(c.r == 255);
    CHECK(c.g == 63);
    CHECK(c.b == 63);
    Rgb d = ParseHex("10A0f0");
    CHECK(d.r == 16);
    CHECK(d.g == 160);
    CHECK(d.b == 240);
    Rgb bad = ParseHex("0xff3f");
    CHECK(bad.r == 0);
    CHECK(ParseHex("zzzzzz").g == 0);
}

TEST_CASE("possessedframe: the gold frame becomes the possessed names' red") {
    Rgb red = ParseHex(itemhelplogic::PossessedNameColour());
    Rgb m = Multipliers(red, kFrameGold);
    Rgb out = Apply(kFrameGold, m);
    CHECK(out.r == doctest::Approx(red.r).epsilon(0.01));
    CHECK(out.g == doctest::Approx(red.g).epsilon(0.01));
    CHECK(out.b == doctest::Approx(red.b).epsilon(0.01));
    // Brighter and darker parts of the texture stay red (red clearly above green and blue).
    Rgb bright = Apply({219, 176, 25}, m), dark = Apply({110, 85, 20}, m);
    CHECK(bright.r == 255);
    CHECK(bright.g < 100);
    CHECK(dark.r > 2 * dark.g);
    CHECK(dark.r > 2 * dark.b);
}

TEST_CASE("possessedframe: multipliers are capped and a missing channel stays") {
    Rgb m = Multipliers({255, 255, 255}, {200, 0, 10});
    CHECK(m.r == doctest::Approx(1.275));
    CHECK(m.g == 1.0);
    CHECK(m.b == kMaxMultiplier);
    CHECK(Multipliers({0, 0, 0}, {1, 1, 1}).r == 0.0);
}

TEST_CASE("possessedframe: tint only possessed tiles, take it off when the tile changes") {
    // A possessed tile gets the tint once.
    CHECK(Decide(kPossessedFrame, State::Plain, true) == Act::Tint);
    CHECK(Decide(kPossessedFrame, State::Red, true) == Act::None);
    // Scrolled / re-sorted: the same clip now shows a legendary or anything else.
    CHECK(Decide(FrameOf(4), State::Red, true) == Act::Clear);
    CHECK(Decide(FrameOf(1), State::Red, true) == Act::Clear);
    CHECK(Decide(FrameOf(4), State::Plain, true) == Act::None);
    // Not readable: left alone.
    CHECK(Decide(0, State::Red, true) == Act::None);
    // Switched off: every tinted tile goes back to the game's frame.
    CHECK(Decide(kPossessedFrame, State::Red, false) == Act::Clear);
    CHECK(Decide(kPossessedFrame, State::Plain, false) == Act::None);
    // Unknown (not resolved by the caller): cleared unless it should be red.
    CHECK(Decide(FrameOf(4), State::Unknown, true) == Act::Clear);
    CHECK(Decide(kPossessedFrame, State::Unknown, true) == Act::Tint);
}
