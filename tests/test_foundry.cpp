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

TEST_CASE("Foundry: the third stone only counts while it lies on Rm12's floor") {
    const Vec3 hang{3200, -53056, 14012};
    CHECK(StoneDown({3226, -52942, 13600}, hang));   // where it falls, by Karn's pickup spot
    CHECK_FALSE(StoneDown(hang, hang));              // still hanging
    CHECK_FALSE(StoneDown({3200, -53056, 13900}, hang));  // only 112 lower: not down yet
    CHECK_FALSE(StoneDown({3200, -45184, 13900}, hang));  // in Rm06 (guardian / carried there)
    CHECK_FALSE(StoneDown({4500, -53056, 13600}, hang));  // 1300 away: carried off
    State s;
    s.inFoundry = s.onGround = s.obtained = true;
    s.stoneAtSpot = false;  // Rm06 reset HasHeartStoneRm12 after taking it: the stone isn't in Rm12 any more
    CHECK_FALSE(Stuck(s));
    s.stoneAtSpot = true;
    CHECK(Stuck(s));
}

TEST_CASE("Foundry: the grace can be shortened for the probe") {
    Rescue r;
    r.grace = 5;
    State s;
    s.inFoundry = s.onGround = s.obtained = true;
    int at = -1;
    for (int i = 1; i <= 10 && at < 0; ++i)
        if (r.Step(s, true, 1.0)) at = i;
    CHECK(at == 5);
}

TEST_CASE("Foundry: Karn standing still far from Death is reported once after 2 minutes of play") {
    KarnWatch w;
    const Vec3 karn{1000, 0, 0}, farAway{5000, 0, 0}, close{1500, 0, 0};
    CHECK_FALSE(w.Step(karn, farAway, true, 1.0));  // comes to rest here
    int at = -1;
    for (int i = 1; i <= 200 && at < 0; ++i)
        if (w.Step(karn, farAway, true, 1.0)) at = i;
    CHECK(at == 120);
    for (int i = 0; i < 500; ++i) CHECK_FALSE(w.Step(karn, farAway, true, 1.0));  // once per level load
    w.NewLevel();
    CHECK_FALSE(w.Step(karn, farAway, true, 1.0));
    // Death near him, Karn walking, or a scene: not counted.
    for (int i = 0; i < 300; ++i) CHECK_FALSE(w.Step(karn, close, true, 1.0));
    CHECK(w.StillFor() == 0.0);
    for (int i = 0; i < 300; ++i) CHECK_FALSE(w.Step({1000.f + 150.f * static_cast<float>(i % 2), 0, 0}, farAway, true, 1.0));
    for (int i = 0; i < 300; ++i) CHECK_FALSE(w.Step(karn, farAway, false, 1.0));
}
