#include <doctest/doctest.h>

#include "foundrylogic.h"

using namespace foundrylogic;

namespace {
State StuckState() {
    State s;
    s.inFoundry = s.onGround = s.obtained = true;
    return s;
}
}  // namespace

TEST_CASE("Foundry: stuck only with the stone down, its cutscene done and Karn without it") {
    CHECK(Stuck(StuckState()));
    State s = StuckState();
    s.inFoundry = false;
    CHECK_FALSE(Stuck(s));
    s = StuckState();
    s.onGround = false;  // still hanging: the player hasn't pulled it down yet
    CHECK_FALSE(Stuck(s));
    s = StuckState();
    s.obtained = false;  // knockdown / cutscene still running
    CHECK_FALSE(Stuck(s));
    s = StuckState();
    s.hasStone = true;  // the room script got to the pickup
    CHECK_FALSE(Stuck(s));
    s = StuckState();
    s.placed = true;  // already in the guardian
    CHECK_FALSE(Stuck(s));
    s = StuckState();
    s.karnBusy = true;
    CHECK_FALSE(Stuck(s));
}

TEST_CASE("Foundry: Karn's heartstone move states count as busy") {
    CHECK(KarnBusy("HS_Pickup"));
    CHECK(KarnBusy("HS_Idle"));
    CHECK(KarnBusy("HS_MoveTo"));
    CHECK_FALSE(KarnBusy("IdleNC"));
    CHECK_FALSE(KarnBusy("MoveToNC"));
    CHECK_FALSE(KarnBusy(""));
    CHECK_FALSE(KarnBusy("HS"));
}

TEST_CASE("Foundry: fires once after 30 s of stuck gameplay") {
    Rescue r;
    State s = StuckState();
    int fired = 0;
    for (int i = 0; i < 29; ++i) fired += r.Step(s, true, 1.0);
    CHECK(fired == 0);
    CHECK(r.Step(s, true, 1.0));
    CHECK(r.Fired());
    for (int i = 0; i < 100; ++i) CHECK_FALSE(r.Step(s, true, 1.0));
}

TEST_CASE("Foundry: time outside gameplay doesn't count, leaving the stuck state restarts the wait") {
    Rescue r;
    State s = StuckState();
    for (int i = 0; i < 20; ++i) r.Step(s, true, 1.0);
    for (int i = 0; i < 100; ++i) CHECK_FALSE(r.Step(s, false, 1.0));  // cutscene / menu: held
    CHECK(r.StuckFor() == doctest::Approx(20.0));
    State picking = s;
    picking.karnBusy = true;  // the game's own pickup started
    CHECK_FALSE(r.Step(picking, true, 1.0));
    CHECK(r.StuckFor() == 0.0);
    for (int i = 0; i < 29; ++i) CHECK_FALSE(r.Step(s, true, 1.0));
    CHECK(r.Step(s, true, 1.0));
}

TEST_CASE("Foundry: a long gap counts as at most 2 s; a new level allows one more try") {
    Rescue r;
    State s = StuckState();
    CHECK_FALSE(r.Step(s, true, 600.0));
    CHECK(r.StuckFor() == doctest::Approx(Rescue::kMaxStep));
    CHECK_FALSE(r.Step(s, true, -5.0));  // never backwards
    CHECK(r.StuckFor() == doctest::Approx(Rescue::kMaxStep));
    for (int i = 0; i < 14; ++i) r.Step(s, true, 2.0);
    CHECK(r.Fired());
    r.NewLevel();
    CHECK_FALSE(r.Fired());
    CHECK(r.StuckFor() == 0.0);
    int fired = 0;
    for (int i = 0; i < 40; ++i) fired += r.Step(s, true, 1.0);
    CHECK(fired == 1);
}

TEST_CASE("Foundry: the Rm06 socket flag only after the pickup, with the water back, when missing") {
    CHECK(NeedDemoFlag(true, true, false));
    CHECK_FALSE(NeedDemoFlag(false, true, false));
    CHECK_FALSE(NeedDemoFlag(true, false, false));
    CHECK_FALSE(NeedDemoFlag(true, true, true));
}
