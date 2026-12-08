#include <doctest/doctest.h>

#include "dialogskiplogic.h"

using namespace dialogskiplogic;

TEST_CASE("Dialogue skip: flag cleared only when on with no dialog running for a moment") {
    Watch w;
    CHECK_FALSE(w.Step(true, 0, 0.2));
    CHECK_FALSE(w.Step(true, 0, 0.2));
    CHECK(w.Step(true, 0, 0.2));  // 0.6 s on with no dialog
    CHECK_FALSE(w.Step(true, 0, 0.1));  // counting starts over after a clear
}

TEST_CASE("Dialogue skip: a running dialog or the flag off keeps it") {
    Watch w;
    for (int i = 0; i < 20; ++i) CHECK_FALSE(w.Step(true, 2, 0.1));  // early wheel in a running talk: the game's
    for (int i = 0; i < 20; ++i) CHECK_FALSE(w.Step(false, 0, 0.1));  // off: nothing to do
    CHECK_FALSE(w.Step(true, -1, 1.0));  // frames unreadable: never
    CHECK_FALSE(w.Step(true, 0, 0.4));
    CHECK_FALSE(w.Step(true, 1, 0.1));  // a dialog started: start over
    CHECK_FALSE(w.Step(true, 0, 0.4));
    CHECK(w.Step(true, 0, 0.1));
}

TEST_CASE("Dialogue skip: log lines rate limited, held clears counted") {
    LogLimit l;
    int unlogged = -1;
    CHECK(l.Allow(10.0, unlogged));
    CHECK(unlogged == 0);
    CHECK_FALSE(l.Allow(20.0, unlogged));
    CHECK_FALSE(l.Allow(30.0, unlogged));
    CHECK(l.Allow(71.0, unlogged));
    CHECK(unlogged == 2);
    CHECK(l.Allow(200.0, unlogged));
    CHECK(unlogged == 0);
}
