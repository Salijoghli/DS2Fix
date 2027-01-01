#include <doctest/doctest.h>

#include <cstring>

#include "ngpluslogic.h"

using namespace ngpluslogic;

TEST_CASE("NG+ again: only the end-game handler is told 'not NG+'") {
    CHECK_FALSE(Answer(true, true, "ui_hud/endcreditshandler"));
    CHECK_FALSE(Answer(true, true, "UI_HUD/EndCreditsHandler"));  // names compare without case
    CHECK(Answer(true, true, "ui_hud/hudcanvas"));                // gameplay: the real value
    CHECK(Answer(true, true, ""));
    CHECK(Answer(true, true, nullptr));
    CHECK(Answer(true, true, "ui_hud/endcreditshandler2"));
    CHECK(Answer(false, true, "ui_hud/endcreditshandler"));  // switched off: vanilla
    // A first run stays as it is: the game already offers NG+ there.
    CHECK_FALSE(Answer(true, false, "ui_hud/endcreditshandler"));
    CHECK_FALSE(Answer(false, false, "ui_hud/endcreditshandler"));
    CHECK_FALSE(Answer(true, false, "ui_hud/hudcanvas"));
}

TEST_CASE("NG+ again: save header") {
    // A player's NG+ save (Deathinitive, NG+, played) and the bytes the NG+ save writes.
    uint8_t d[0x30] = {'D', 'S', 'A', 'V', 0, 0x0D, 0, 0, 0x80, 6, 3, 1, 0, 1, 0};
    d[0x23] = 30;
    Header h = ParseHeader(d, sizeof d);
    CHECK(h.ok);
    CHECK(h.difficulty == 3);
    CHECK(h.ngp);
    CHECK_FALSE(h.ngpAgain);
    CHECK(h.played);
    CHECK(h.level == 30);
    CHECK_FALSE(FreshNgpStart(h));
    d[12] = 1;  // the NG+ save from an NG+ run: +0x12 set, played cleared
    d[13] = 0;
    h = ParseHeader(d, sizeof d);
    CHECK(h.ngpAgain);
    CHECK(FreshNgpStart(h));
    d[11] = 0;  // not NG+
    CHECK_FALSE(FreshNgpStart(ParseHeader(d, sizeof d)));
    CHECK_FALSE(ParseHeader(d, 0x20).ok);  // too short
    d[0] = 'X';
    CHECK_FALSE(ParseHeader(d, sizeof d).ok);
    CHECK_FALSE(ParseHeader(nullptr, 64).ok);
}

TEST_CASE("New Game Plus: harder from the third run to the seventh") {
    CHECK(Step(false, 5) == 0);  // not New Game Plus
    CHECK(Step(true, -1) == 0);  // no save loaded
    CHECK(Step(true, 0) == 0);
    CHECK(Step(true, 1) == 0);  // the second run
    CHECK(Step(true, 2) == 1);
    CHECK(Step(true, 6) == 5);
    CHECK(Step(true, 7) == 5);
    CHECK(Step(true, 0x7FFFFFFF) == 5);
    CHECK(Health(0) == 1.f);
    CHECK(Damage(0) == 1.f);
    CHECK(Reward(0) == 1.f);
    CHECK(Health(5) == doctest::Approx(2.25));
    CHECK(Damage(5) == doctest::Approx(1.75));
    CHECK(Reward(5) == doctest::Approx(1.5));
}
