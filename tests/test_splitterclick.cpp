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

TEST_CASE("splitter click: while split the press rejoins unless the record targets something but the other soul") {
    // Seen after every split: record type 3, valid 0, Deathgrip under Soul Splitter.
    CHECK(EnemyTarget(3, false, true, false));       // unsplit: a record target goes to Deathgrip, as before
    CHECK_FALSE(EnemyTarget(3, false, true, true));  // split, target not read: Soul Splitter rejoins
    CHECK_FALSE(EnemyTarget(4, false, true, true));
    CHECK_FALSE(EnemyTarget(3, false, true, true, kTargetOtherSoul));  // the other soul in view: rejoin
    CHECK(EnemyTarget(3, false, true, true, kTargetOther));            // Death's stone body (the mark shown): Deathgrip
    CHECK(EnemyTarget(4, false, true, true, kTargetOther));            // a creature while split: Deathgrip
    CHECK_FALSE(EnemyTarget(3, false, true, true, kTargetOther, false));  // switch off: the rejoin as before
    CHECK_FALSE(EnemyTarget(3, false, false, true, kTargetOther));       // another gear under Soul Splitter
    CHECK_FALSE(EnemyTarget(0, false, true, true, kTargetOther));        // nothing in the record
    CHECK(EnemyTarget(4, false, true, false, kTargetOtherSoul));         // unsplit: the target kind doesn't matter
    CHECK(Decide(1, false, false, true, EnemyTarget(3, false, true, true)) == kTake);
    CHECK(Decide(1, false, false, true, EnemyTarget(3, false, true, true, kTargetOther)) == kEnemyTarget);
    CHECK(Decide(1, false, true, true, EnemyTarget(7, true, true, true)) == kHookTarget);  // a real grab point still wins
}

TEST_CASE("splitter click: the enemy target keeps the existing priority") {
    CHECK(Decide(1, true, false, true, true) == kCarrying);
    CHECK(Decide(0, false, false, true, true) == kNoGearState);
    CHECK(Decide(1, false, true, true, true) == kHookTarget);
}

TEST_CASE("splitter pad gear button: a press with Soul Splitter selected splits and is hidden until released") {
    PadGear s;
    auto o = PadStep(s, true, true, kTake);
    CHECK(o.use);
    CHECK(o.hide);
    o = PadStep(s, true, true, kTake);  // held: hidden, no second use
    CHECK_FALSE(o.use);
    CHECK(o.hide);
    o = PadStep(s, false, true, kTake);  // released
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    o = PadStep(s, true, true, kTake);  // the next press rejoins
    CHECK(o.use);
    CHECK(o.hide);
}

TEST_CASE("splitter pad gear button: the game's contextual actions keep the button") {
    for (int pass : {(int)kHookTarget, (int)kNoGearState, (int)kCarrying, (int)kEnemyTarget}) {
        PadGear s;
        auto o = PadStep(s, true, true, pass);
        CHECK_FALSE(o.use);
        CHECK_FALSE(o.hide);
        CHECK(o.passed);
    }
}

TEST_CASE("splitter pad gear button: another gear, aim or riding: the game's button") {
    PadGear s;
    auto o = PadStep(s, true, false, kTake);  // not selected / aiming / riding / menu
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    CHECK_FALSE(o.passed);
}

TEST_CASE("splitter pad gear button: a press decides once, at its start") {
    PadGear s;
    PadStep(s, true, false, kTake);  // held before Soul Splitter was selected: the game's
    auto o = PadStep(s, true, true, kTake);
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    PadGear t;
    PadStep(t, true, true, kTake);  // taken: stays hidden even if the state changes while held
    o = PadStep(t, true, true, kCarrying);
    CHECK(o.hide);
    CHECK_FALSE(o.use);
}

TEST_CASE("splitter gear key: a key press uses Soul Splitter once; repeats and the release stay hidden") {
    PadGear s;
    auto o = EventStep(s, true, true, true, kTake);
    CHECK(o.use);
    CHECK(o.hide);
    o = EventStep(s, true, true, true, kTake);  // auto-repeat
    CHECK_FALSE(o.use);
    CHECK(o.hide);
    o = EventStep(s, false, true, true, kTake);  // release of the taken press
    CHECK_FALSE(o.use);
    CHECK(o.hide);
    o = EventStep(s, true, true, true, kTake);  // the next press rejoins
    CHECK(o.use);
}

TEST_CASE("splitter gear key: the game's contextual actions keep the key, press and release") {
    PadGear s;
    auto o = EventStep(s, true, true, true, kCarrying);
    CHECK(o.passed);
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    o = EventStep(s, false, true, true, kTake);
    CHECK_FALSE(o.hide);
    PadGear t;
    o = EventStep(t, true, true, false, kTake);  // another gear / aim / riding / menu
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.hide);
    CHECK_FALSE(o.passed);
}

TEST_CASE("splitter gear key: a mouse button press after a missed release is a new press") {
    PadGear s;
    EventStep(s, true, false, true, kTake);  // taken, its release never seen
    auto o = EventStep(s, true, false, true, kTake);
    CHECK(o.use);
    CHECK(o.hide);
}

TEST_CASE("splitter gear inputs: the bound inputs, or the middle click as before") {
    int bound[] = {'G', 0x04};
    uint32_t p = PackInputs(bound, 2);
    CHECK(IsGearInput(p, 'G'));
    CHECK(IsGearInput(p, 0x04));
    CHECK_FALSE(IsGearInput(p, 0x02));
    int key[] = {'G'};
    uint32_t k = PackInputs(key, 1);
    CHECK_FALSE(IsGearInput(k, 0x04));  // gear moved off the middle click: it isn't taken any more
    CHECK(IsGearInput(0, 0x04));         // nothing readable: the middle click
    CHECK_FALSE(IsGearInput(0, 'G'));
    int none[] = {0, 0x1FF, 0x02};
    CHECK(PackInputs(none, 3) == 0x02u);
}

TEST_CASE("splitter gear inputs: raw Shift / Ctrl / Alt match the side the map binds") {
    int ls[] = {0xA0};
    uint32_t p = PackInputs(ls, 1);
    CHECK(IsGearKey(p, 0x10, 0x2A, false));        // left Shift
    CHECK_FALSE(IsGearKey(p, 0x10, 0x36, false));  // right Shift
    int rc[] = {0xA3};
    uint32_t c = PackInputs(rc, 1);
    CHECK(IsGearKey(c, 0x11, 0x1D, true));
    CHECK_FALSE(IsGearKey(c, 0x11, 0x1D, false));
    CHECK_FALSE(IsGearKey(0, 0x04, 0, false));  // a key event is never the middle-click fallback
    int g[] = {'G'};
    CHECK(IsGearKey(PackInputs(g, 1), 'G', 0x22, false));
}

TEST_CASE("gear wheel: DS2Fix steps gear only while the wheel has just the lock-on target switch (or nothing)") {
    int none[1] = {};
    CHECK(WheelFree(none, 0));
    CHECK(WheelFree(none, -1));  // unreadable: as before
    int focus[] = {0x28, 0x29};
    CHECK(WheelFree(focus, 2));
    int scroll[] = {0x24, 0x29};  // the game's own GEAR_SCROLLUP moved to the wheel
    CHECK_FALSE(WheelFree(scroll, 2));
    int other[] = {0x04};
    CHECK_FALSE(WheelFree(other, 1));
}

TEST_CASE("splitterclick: a dropped press is hidden and does nothing") {
    PadGear s;
    auto o = PadStep(s, true, true, kDrop);
    CHECK(o.hide);
    CHECK_FALSE(o.use);
    CHECK_FALSE(o.passed);
    o = PadStep(s, false, true, kDrop);
    CHECK_FALSE(o.hide);
    o = EventStep(s, true, false, true, kDrop);
    CHECK(o.hide);
    CHECK_FALSE(o.use);
    o = EventStep(s, false, false, true, kDrop);
    CHECK(o.hide);  // the release of a hidden press is hidden too
}
