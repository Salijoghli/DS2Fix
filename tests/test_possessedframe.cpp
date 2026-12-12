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

TEST_CASE("possessedframe: the possessed frame art becomes the names' red, never pink") {
    Rgb red = ParseHex(itemhelplogic::PossessedNameColour());
    Ct t = FrameCt(red);
    Rgb out = Apply(kPossessedArt, t);
    CHECK(out.r == doctest::Approx(red.r).epsilon(0.01));
    CHECK(out.g == doctest::Approx(red.g).epsilon(0.01));
    CHECK(out.b == doctest::Approx(red.b).epsilon(0.01));
    // Brighter and darker parts of the art stay red: red clearly above green and blue (pink = blue near red).
    for (double k : {0.4, 0.7, 1.3}) {
        Rgb c = Apply(Rgb{kPossessedArt.r * k, kPossessedArt.g * k, kPossessedArt.b * k}, t);
        CHECK(c.r > 2 * c.g);
        CHECK(c.r > 2 * c.b);
    }
}

TEST_CASE("possessedframe: the equipped border's possessed orange becomes the names' red exactly") {
    Rgb red = ParseHex(itemhelplogic::PossessedNameColour());
    Rgb out = Apply(kEquippedPossessed, EquippedCt(red));
    CHECK(out.r == 255);
    CHECK(out.g == 63);
    CHECK(out.b == 63);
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
