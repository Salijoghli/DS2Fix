#include <doctest/doctest.h>

#include <string>

#include "liftlogic.h"

using liftlogic::Ride;

namespace {
constexpr double kFrame = 1.0 / 60.0;
constexpr uintptr_t kLift = 0x1000, kOther = 0x2000;
}  // namespace

TEST_CASE("Lift: a ride starts after sustained one-way motion and carries all of the lift's travel") {
    Ride r;
    double t = 0;
    float z = 100;
    auto first = r.Step(true, kLift, z, t);  // first sight: no height change yet
    CHECK(first.event == Ride::Event::None);
    CHECK(first.carry == 0.0f);
    // A lift going up at 120 units/s (2 a frame): confirmed after kConfirmTime, nothing carried before.
    float carried = 0;
    int started = -1;
    for (int i = 1; i <= 60; ++i) {
        z += 2;
        auto s = r.Step(true, kLift, z, t += kFrame);
        if (s.event == Ride::Event::Started) {
            started = i;
            CHECK(s.travel == doctest::Approx(2.0f * i));
            CHECK(s.speed == doctest::Approx(120.0f).epsilon(0.01));
        }
        if (started < 0) CHECK(s.carry == 0.0f);
        carried += s.carry;
    }
    CHECK(started * kFrame == doctest::Approx(Ride::kConfirmTime).epsilon(0.1));
    CHECK(r.Riding());
    // The travel of the confirmation is carried in over kCatchUp: by now the camera carried the whole ride.
    CHECK(carried == doctest::Approx(120.0f));
    for (int i = 0; i < 30; ++i) {
        z -= 3;  // the lift turns round: going down is carried the same way
        carried += r.Step(true, kLift, z, t += kFrame).carry;
    }
    CHECK(carried == doctest::Approx(120.0f - 90.0f));
}

TEST_CASE("Lift: a physics prop jiggling under Death never rides (2026-12-04: breakable bench)") {
    // Logged from a bench: 0.0 .. 0.7 units a frame, up and down every few frames, +8 units in 14 frames at most.
    Ride r;
    double t = 0;
    float z = 0;
    const float pattern[] = {0.2f, 0.6f, 0.7f, 0.4f, -0.3f, -0.6f, -0.2f, 0.1f, 0.5f, 0.6f, 0.6f, 0.5f, 0.3f, -0.7f,
                             -0.5f, -0.1f, 0.0f, 0.2f, -0.2f};
    for (int rep = 0; rep < 20; ++rep)
        for (float d : pattern) {
            auto s = r.Step(true, kLift, z += d, t += 1.0 / 90.0);
            CHECK(s.event == Ride::Event::None);
            CHECK(s.carry == 0.0f);
        }
    // Pushed up steadily, but slowly and briefly (+8 in 14 frames at 90 fps): not a lift either.
    for (int i = 0; i < 14; ++i) CHECK(r.Step(true, kLift, z += 8.0f / 14, t += 1.0 / 90.0).event == Ride::Event::None);
    CHECK(r.Step(true, kLift, z, t += 1.0 / 90.0).event == Ride::Event::None);
    // A slow steady creep (20 units/s) for a whole second: below kMinSpeed.
    for (int i = 0; i < 60; ++i) CHECK(r.Step(true, kLift, z += 20.0f / 60, t += kFrame).event == Ride::Event::None);
    CHECK_FALSE(r.Riding());
    CHECK_FALSE(liftlogic::LiftJump(t, r.LastRideAt()));  // so a jump off it keeps the jump camera hold
}

TEST_CASE("Lift: a slow lift (40 units/s) still rides, at any frame rate") {
    for (double fps : {30.0, 60.0, 144.0}) {
        Ride r;
        double t = 0;
        float z = 0;
        r.Step(true, kLift, z, t);
        bool started = false;
        for (int i = 0; i < static_cast<int>(fps); ++i) {
            auto s = r.Step(true, kLift, z -= static_cast<float>(40.0 / fps), t += 1.0 / fps);
            if (s.event == Ride::Event::Started) {
                started = true;
                CHECK(t == doctest::Approx(Ride::kConfirmTime).epsilon(0.15));
            }
        }
        CHECK(started);
        CHECK(r.Riding());
    }
}

TEST_CASE("Lift: standing on still or static ground never rides") {
    Ride r;
    double t = 0;
    for (int i = 0; i < 120; ++i) {
        auto s = r.Step(true, kLift, 100.0f + (i % 2) * 0.001f, t += kFrame);  // physics jitter below kMinStep
        CHECK(s.carry == 0.0f);
        CHECK(s.event == Ride::Event::None);
    }
    for (int i = 0; i < 60; ++i) CHECK(r.Step(false, 0, 0, t += kFrame).carry == 0.0f);  // level geometry: no object
    CHECK_FALSE(r.Riding());
}

TEST_CASE("Lift: a ride ends when Death steps off, stands on another object, or the lift stops") {
    double t = 0;
    {
        Ride r;
        float z = 0;
        for (int i = 0; i < 30; ++i) r.Step(true, kLift, z += 2, t += kFrame);
        REQUIRE(r.Riding());
        auto s = r.Step(false, 0, 0, t += kFrame);
        CHECK(s.event == Ride::Event::Ended);
        CHECK(std::string(s.why) == "stepped off or jumped");
        CHECK(s.carry == 0.0f);
    }
    {
        Ride r;
        float z = 0;
        for (int i = 0; i < 30; ++i) r.Step(true, kLift, z += 2, t += kFrame);
        auto s = r.Step(true, kOther, 500, t += kFrame);
        CHECK(s.event == Ride::Event::Ended);
        CHECK(std::string(s.why) == "other ground object");
        CHECK(s.carry == 0.0f);  // no height jump from one object to the other
    }
    {
        Ride r;
        float z = 0;
        for (int i = 0; i < 30; ++i) r.Step(true, kLift, z += 2, t += kFrame);
        Ride::Result s;
        int frames = 0;
        do {
            s = r.Step(true, kLift, z, t += kFrame);
            CHECK(s.carry == 0.0f);
            ++frames;
        } while (s.event != Ride::Event::Ended && frames < 200);
        CHECK(std::string(s.why) == "platform stopped");
        CHECK(frames * kFrame == doctest::Approx(Ride::kStopAfter).epsilon(0.1));
    }
}

TEST_CASE("Lift: a teleport is not carried") {
    Ride r;
    double t = 0;
    float z = 0;
    for (int i = 0; i < 30; ++i) r.Step(true, kLift, z += 2, t += kFrame);
    REQUIRE(r.Riding());
    auto s = r.Step(true, kLift, z += 5000, t += kFrame);  // respawned / warped with its object
    CHECK(s.carry == 0.0f);
}

TEST_CASE("Lift: Stop ends a ride; the next movement starts a new one") {
    Ride r;
    double t = 0;
    float z = 0;
    for (int i = 0; i < 30; ++i) r.Step(true, kLift, z += 2, t += kFrame);
    r.Stop();
    CHECK_FALSE(r.Riding());
    CHECK(r.Step(true, kLift, z += 2, t += kFrame).event == Ride::Event::None);  // not confirmed again yet
    bool again = false;
    for (int i = 0; i < 30 && !again; ++i)
        again = r.Step(true, kLift, z += 2, t += kFrame).event == Ride::Event::Started;
    CHECK(again);
}

TEST_CASE("Lift: jumps during or right after a ride keep the game's camera") {
    Ride r;
    double t = 10;
    float z = 0;
    CHECK_FALSE(liftlogic::LiftJump(t, r.LastRideAt()));  // never rode
    for (int i = 0; i < 30; ++i) r.Step(true, kLift, z -= 2, t += kFrame);
    REQUIRE(r.Riding());
    double last = r.LastRideAt();
    CHECK(liftlogic::LiftJump(t, last));                // jump while riding
    CHECK(liftlogic::LiftJump(last - 0.05, last));      // the ride still read active a few frames after take-off
    CHECK(liftlogic::LiftJump(last + 0.4, last));       // jumped right after it stopped
    CHECK_FALSE(liftlogic::LiftJump(last + 2.0, last));  // a normal jump later on
}

TEST_CASE("Lift: ground pick takes the first object under the feet and keeps last frame's one") {
    liftlogic::GroundPick g;
    CHECK(g.Pick() == 0);
    g.Offer(0, 1);  // no object (level geometry): ignored
    CHECK(g.Pick() == 0);
    g.Offer(kLift, 1);
    g.Offer(kOther, 1);
    CHECK(g.Pick() == kLift);
    CHECK(g.Frame() == 1);
    g.Offer(kOther, 2);  // other object first this frame, but the lift comes too: the lift stays
    CHECK(g.Pick() == kOther);
    g.Offer(kLift, 2);
    CHECK(g.Pick() == kLift);
    g.Offer(kOther, 3);  // only the other object: it takes over
    CHECK(g.Pick() == kOther);
    CHECK(g.Frame() == 3);
    g.Offer(kLift, 5);
    g.Offer(kOther, 5);  // last pick (kOther) offered again wins
    CHECK(g.Pick() == kOther);
}

TEST_CASE("Lift: a contact is ground when its normal is nearly vertical") {
    const float floor[3] = {0, 0, 1}, floorNeg[3] = {0, 0, -1}, wall[3] = {1, 0, 0}, slope[3] = {0.6f, 0, 0.8f},
                steep[3] = {0.8f, 0, 0.6f};
    CHECK(liftlogic::GroundNormal(floor));
    CHECK(liftlogic::GroundNormal(floorNeg));
    CHECK(liftlogic::GroundNormal(slope));
    CHECK_FALSE(liftlogic::GroundNormal(wall));
    CHECK_FALSE(liftlogic::GroundNormal(steep));
}

TEST_CASE("Lift: hold takes the offsets from before the lift moved and steps toward them") {
    liftlogic::Hold h;
    CHECK_FALSE(h.Start(1.0));
    for (int i = 0; i <= 120; ++i) h.Record(i * kFrame, i < 60 ? 80.0f : 80.0f - (i - 60), 40.0f);
    REQUIRE(h.Start(59 * kFrame));  // the lift started at frame 59: the drift after it is not taken
    CHECK(h.CamRel() == doctest::Approx(80.0f));
    CHECK(h.LookRel() == doctest::Approx(40.0f));
    REQUIRE(h.Start(-5.0));  // older than the history: the oldest entry
    CHECK(h.CamRel() == doctest::Approx(80.0f));
    // Step: the lift's step plus the catch-up rate at most, never past the target.
    CHECK(liftlogic::Hold::Step(0.0f, 100.0f, 2.0f, 0.01) == doctest::Approx(6.0f));
    CHECK(liftlogic::Hold::Step(0.0f, -100.0f, -2.0f, 0.01) == doctest::Approx(-6.0f));
    CHECK(liftlogic::Hold::Step(0.0f, 3.0f, 2.0f, 0.01) == doctest::Approx(3.0f));
}

TEST_CASE("Lift: a ground object older than 3 frames is stale and not read") {
    CHECK(liftlogic::GroundFresh(true, 100, 100));
    CHECK(liftlogic::GroundFresh(true, 103, 100));
    CHECK_FALSE(liftlogic::GroundFresh(true, 104, 100));
    CHECK_FALSE(liftlogic::GroundFresh(false, 100, 100));
}
