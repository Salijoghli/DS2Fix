#include <doctest/doctest.h>

#include "barrierlogic.h"
#include "cutscenetimed.h"

using namespace barrierlogic;

TEST_CASE("Barrier: up only after its script activated it") {
    CHECK_FALSE(Up(Last::None));
    CHECK(Up(Last::Activate));
    CHECK_FALSE(Up(Last::Deactivate));
}

TEST_CASE("Barrier: rescue after 10 s of gameplay with the barrier up while it should be down, Death near") {
    Rescue r;
    for (int i = 0; i < 9; ++i) CHECK_FALSE(r.Step(true, true, true, true, 1.0));
    CHECK(r.Step(true, true, true, true, 1.0));
    CHECK(r.Fired());
    CHECK_FALSE(r.Step(true, true, true, true, 1.0));  // once per level load
    r.NewLevel();
    CHECK_FALSE(r.Fired());
}

TEST_CASE("Barrier: no rescue while it may still go down by itself or Death is away") {
    Rescue r;
    for (int i = 0; i < 30; ++i) CHECK_FALSE(r.Step(false, true, true, true, 1.0));  // flag not set, scene not done
    for (int i = 0; i < 30; ++i) CHECK_FALSE(r.Step(true, false, true, true, 1.0));  // already down
    for (int i = 0; i < 30; ++i) CHECK_FALSE(r.Step(true, true, false, true, 1.0));  // Death elsewhere
    CHECK(r.Step(true, true, true, true, 1.0));  // the wait ran while away: acts as soon as he's back
}

TEST_CASE("Barrier: menus pause the wait, going down resets it, long gaps are capped") {
    Rescue r;
    for (int i = 0; i < 5; ++i) r.Step(true, true, true, true, 1.0);
    for (int i = 0; i < 30; ++i) CHECK_FALSE(r.Step(true, true, true, false, 1.0));
    CHECK(r.Overdue() == doctest::Approx(5.0));
    r.Step(true, false, true, true, 1.0);
    CHECK(r.Overdue() == 0.0);
    CHECK_FALSE(r.Step(true, true, true, true, 60.0));
    CHECK(r.Overdue() == doctest::Approx(Rescue::kMaxStep));
}

TEST_CASE("Barrier: test grace") {
    Rescue r;
    CHECK_FALSE(r.Step(true, true, true, true, 1.0, 3.0));
    CHECK_FALSE(r.Step(true, true, true, true, 1.0, 3.0));
    CHECK(r.Step(true, true, true, true, 1.0, 3.0));
}

TEST_CASE("Barrier: each barrier's scene is a walk scene") {
    for (const auto& b : kBarriers) {
        bool found = false;
        for (const auto& w : cutscenetimed::kWalks) found |= w.scene == b.scene;
        CHECK(found);
    }
}
