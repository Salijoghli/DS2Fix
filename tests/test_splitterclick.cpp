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

TEST_CASE("splitter pad gear button: a press with Soul Splitter selected splits and is hidden until released") {
    PadGear s;
    auto o = PadStep(s, true, true, true, kTake);
    CHECK(o.use);
    CHECK(o.hide);
    o = PadStep(s, true, true, true, kTake);  // held: hidden, no second use
    CHECK_FALSE(o.use);
    CHECK(o.hide);
    o = PadStep(s, false, true, true, kTake);  // released
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    o = PadStep(s, true, true, true, kTake);  // the next press rejoins
    CHECK(o.use);
    CHECK(o.hide);
}

TEST_CASE("splitter pad gear button: the game's contextual actions keep the button") {
    for (int pass : {(int)kHookTarget, (int)kNoGearState, (int)kCarrying, (int)kEnemyTarget}) {
        PadGear s;
        auto o = PadStep(s, true, true, true, pass);
        CHECK_FALSE(o.use);
        CHECK_FALSE(o.hide);
        CHECK(o.passed);
    }
}

TEST_CASE("splitter pad gear button: another gear, aim, riding or the switch off: the game's button") {
    PadGear s;
    auto o = PadStep(s, true, true, false, kTake);  // not selected / aiming / riding / menu
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    CHECK_FALSE(o.passed);
    PadGear t;
    o = PadStep(t, true, false, true, kTake);  // F2 Testing switch off
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
}

TEST_CASE("splitter pad gear button: a press decides once, at its start") {
    PadGear s;
    PadStep(s, true, true, false, kTake);  // held before Soul Splitter was selected: the game's
    auto o = PadStep(s, true, true, true, kTake);
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    PadGear t;
    PadStep(t, true, true, true, kTake);  // taken: stays hidden even if the state changes while held
    o = PadStep(t, true, true, true, kCarrying);
    CHECK(o.hide);
    CHECK_FALSE(o.use);
}
