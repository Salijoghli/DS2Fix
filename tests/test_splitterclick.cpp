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

TEST_CASE("splitter click: a creature in Deathgrip's record goes to the game only with Deathgrip under Soul Splitter") {
    CHECK(EnemyTarget(4, false, true));
    CHECK_FALSE(EnemyTarget(4, false, false));  // Redemption / Voidwalker under it: Soul Splitter as before
    CHECK_FALSE(EnemyTarget(0, false, true));   // nothing in reach
    CHECK_FALSE(EnemyTarget(4, true, true));    // a validated target is the contextual rule (kHookTarget)
    CHECK(Decide(1, false, false, true, true) == kEnemyTarget);
    CHECK(Decide(-1, false, false, true, true) == kEnemyTarget);
    CHECK(Decide(1, false, false, true, false) == kTake);
}

TEST_CASE("splitter click: the enemy target keeps the existing priority") {
    CHECK(Decide(1, true, false, true, true) == kCarrying);
    CHECK(Decide(0, false, false, true, true) == kNoGearState);
    CHECK(Decide(1, false, true, true, true) == kHookTarget);
}
