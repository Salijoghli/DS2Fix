#include <doctest/doctest.h>

#include "exitwaitlogic.h"

using namespace exitwaitlogic;

TEST_CASE("Exit wait: a busy leaderboard manager is waited for at most kLimit") {
    Wait w;
    CHECK_FALSE(w.Step(true, 10.0));
    CHECK_FALSE(w.Step(true, 10.1));
    CHECK_FALSE(w.Step(true, 10.0 + kLimit - 0.05));
    CHECK(w.Step(true, 10.0 + kLimit));
}

TEST_CASE("Exit wait: not busy never ends anything and starts the count over") {
    Wait w;
    CHECK_FALSE(w.Step(false, 0.0));
    CHECK_FALSE(w.Step(true, 1.0));
    CHECK_FALSE(w.Step(false, 5.0));  // finished: the game's loop ends by itself
    CHECK_FALSE(w.Step(true, 6.0));   // a new wait counts from here
    CHECK(w.Step(true, 6.0 + kLimit));
}
