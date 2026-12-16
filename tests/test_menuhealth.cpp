// The character menu's health block on screens that aren't 16:9 (menuhealthlogic.h). The boxes are the ones the game
// gave in a test session at each size.
#include <doctest/doctest.h>

#include "menuhealthlogic.h"

using namespace menuhealth;

TEST_CASE("menu health block: 16:9 keeps the game's own rectangle") {
    Box out{1, 2, 3, 4};
    CHECK_FALSE(Fix({1669, 388, 960, 409}, 2560, 1440, out));
    CHECK_FALSE(Fix({1251, 291, 720, 307}, 1920, 1080, out));
    CHECK_FALSE(Fix({890, 206, 512, 218}, 1366, 768, out));  // "16:9", a hair wider
    CHECK(out.l == 1);
}

TEST_CASE("menu health block: 21:9, 32:9 and 16:10 get the place it has on the panel at 16:9") {
    struct Case {
        Box game;
        int w, h;
    };
    const Case cases[] = {{{1669, 291, 960, 307}, 2560, 1080},
                          {{2242, 388, 1290, 409}, 3440, 1440},
                          {{1669, 194, 960, 204}, 2560, 720},
                          {{3338, 388, 1920, 409}, 5120, 1440},
                          {{1251, 324, 720, 341}, 1920, 1200},
                          {{667, 206, 384, 218}, 1024, 768}};
    const Span want = OnMenuStage({1669, 388, 960, 409}, 2560, 1440, 0, 600, 0);
    for (auto& c : cases) {
        CAPTURE(c.w);
        CAPTURE(c.h);
        Box out;
        REQUIRE(Fix(c.game, c.w, c.h, out));
        Span s = OnMenuStage(out, c.w, c.h, 0, 600, 0);
        CHECK(s.l == doctest::Approx(want.l).epsilon(0.002));
        CHECK(s.r == doctest::Approx(want.r).epsilon(0.002));
        CHECK(s.top == doctest::Approx(want.top).epsilon(0.008));
    }
    // What the game did at 3440x1440: ~300 px too far right.
    Box out;
    REQUIRE(Fix({2242, 388, 1290, 409}, 3440, 1440, out));
    const double game = 2242 + 1290 / 2.0, fixed = out.l + out.w / 2.0;
    CHECK(game - fixed == doctest::Approx(299).epsilon(0.02));
}

TEST_CASE("menu health block: the HUD's own bars and full-screen movies are never touched") {
    Box out;
    CHECK_FALSE(Fix({-84, -120, 1200, 512}, 2560, 1080, out));  // the HUD's health movie, top left
    CHECK_FALSE(Fix({0, 0, 2560, 1080}, 2560, 1080, out));
    CHECK_FALSE(Fix({0, 0, 600, 256}, 600, 256, out));  // a set-up viewport
    CHECK_FALSE(Fix({1669, 291, 960, 307}, 0, 0, out));
}
