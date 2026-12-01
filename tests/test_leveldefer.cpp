#include <doctest/doctest.h>

#include "leveldeferlogic.h"

using namespace leveldeferlogic;

TEST_CASE("Level-up hold: during a scene and for a moment after it") {
    CHECK(ShouldHold(false, false, true, 0.0));
    CHECK(ShouldHold(false, false, false, 0.0));   // the scene's finish frame
    CHECK(ShouldHold(false, false, false, 1.4));
    CHECK_FALSE(ShouldHold(false, false, false, kSettleSeconds));
    CHECK_FALSE(ShouldHold(false, false, false, 60.0));
    CHECK_FALSE(ShouldHold(false, false, false, -1.0));  // no scene seen yet: plain gameplay
}

TEST_CASE("Level-up hold: bypass and test hold") {
    CHECK_FALSE(ShouldHold(true, false, true, 0.0));  // cheats Level up / the apply itself
    CHECK_FALSE(ShouldHold(true, true, true, 0.0));
    CHECK(ShouldHold(false, true, false, -1.0));
}

TEST_CASE("Level-up hold: apply only in gameplay once the hold is over") {
    CHECK(ShouldApply(true, true, false));
    CHECK_FALSE(ShouldApply(false, true, false));
    CHECK_FALSE(ShouldApply(true, false, false));  // menu, pause, loading, dialogue
    CHECK_FALSE(ShouldApply(true, true, true));
}
