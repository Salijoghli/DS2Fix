#include <doctest/doctest.h>

#include "splitterclicklogic.h"

using namespace splitterclick;

TEST_CASE("splitter click: free state uses Soul Splitter") {
    CHECK(Decide(1, false, false, true) == kTake);
    CHECK(Decide(-1, false, false, true) == kTake);
}

TEST_CASE("splitter click: carrying something goes to the game (throw), even where the state allows gear") {
    CHECK(Decide(1, true, false, true) == kCarrying);
    CHECK(Decide(0, true, false, true) == kCarrying);
    CHECK(Decide(1, true, true, true) == kCarrying);
}

TEST_CASE("splitter click: the old rules stay") {
    CHECK(Decide(0, false, false, true) == kNoGearState);
    CHECK(Decide(1, false, true, true) == kHookTarget);
}

TEST_CASE("splitter click: carry check off is the old behaviour") {
    CHECK(Decide(1, true, false, false) == kTake);
    CHECK(Decide(0, true, false, false) == kNoGearState);
}
