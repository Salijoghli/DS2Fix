#include <doctest/doctest.h>

#include "lookretrylogic.h"

using namespace lookretry;

TEST_CASE("a look that took is put back after every trip") {
    Tries t;
    for (double now : {10.0, 100.0, 200.0, 300.0, 400.0, 500.0}) {
        CHECK(May(t, now));
        Start(t, now);
        Done(t, true, now + 0.5);
        CHECK(t.fails == 0);
    }
}

TEST_CASE("a look that never takes is tried three times, further apart") {
    Tries t;
    double now = 0;
    int tries = 0;
    for (; now < 1000; now += 0.25)
        if (May(t, now)) {
            Start(t, now);
            Done(t, false, now);
            ++tries;
            CHECK_FALSE(May(t, now + 1));
        }
    CHECK(tries == kMaxFails);
}

TEST_CASE("a look the game takes away at once is not reloaded for ever") {
    Tries t;
    int tries = 0;
    for (double now = 0; now < 1000; now += 0.25)
        if (May(t, now)) {
            Start(t, now);
            Done(t, true, now);
            ++tries;
        }
    CHECK(tries <= kMaxFails + 2);
}
