#include <doctest/doctest.h>

#include <string>

#include "liftlogic.h"

using liftlogic::Ride;

namespace {
constexpr double kFrame = 1.0 / 60.0;
constexpr uintptr_t kLift = 0x1000, kOther = 0x2000;
}  // namespace

TEST_CASE("Lift: a ride starts after two moving frames and carries the lift's motion") {
    Ride r;
    double t = 0;
    float z = 100;
    auto first = r.Step(true, kLift, z, t);  // first sight: no height change yet
    CHECK(first.event == Ride::Event::None);
    CHECK(first.carry == 0.0f);
    z += 2;
    auto a = r.Step(true, kLift, z, t += kFrame);
    CHECK(a.event == Ride::Event::None);
    CHECK(a.carry == 0.0f);  // one moving frame: not confirmed yet
    z += 2;
    auto b = r.Step(true, kLift, z, t += kFrame);
    CHECK(b.event == Ride::Event::Started);
    CHECK(b.carry == doctest::Approx(2.0f));
    CHECK(r.Riding());
    float carried = b.carry;
    for (int i = 0; i < 30; ++i) {
        z -= 3;  // the lift turns round: going down is carried the same way
        carried += r.Step(true, kLift, z, t += kFrame).carry;
    }
    CHECK(carried == doctest::Approx(2.0f - 90.0f));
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
        for (int i = 0; i < 5; ++i) r.Step(true, kLift, z += 1, t += kFrame);
        REQUIRE(r.Riding());
        auto s = r.Step(false, 0, 0, t += kFrame);
        CHECK(s.event == Ride::Event::Ended);
        CHECK(std::string(s.why) == "stepped off or jumped");
        CHECK(s.carry == 0.0f);
    }
    {
        Ride r;
        float z = 0;
        for (int i = 0; i < 5; ++i) r.Step(true, kLift, z += 1, t += kFrame);
        auto s = r.Step(true, kOther, 500, t += kFrame);
        CHECK(s.event == Ride::Event::Ended);
        CHECK(std::string(s.why) == "other ground object");
        CHECK(s.carry == 0.0f);  // no height jump from one object to the other
    }
    {
        Ride r;
        float z = 0;
        for (int i = 0; i < 5; ++i) r.Step(true, kLift, z += 1, t += kFrame);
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
    for (int i = 0; i < 5; ++i) r.Step(true, kLift, z += 1, t += kFrame);
    REQUIRE(r.Riding());
    auto s = r.Step(true, kLift, z += 5000, t += kFrame);  // respawned / warped with its object
    CHECK(s.carry == 0.0f);
}

TEST_CASE("Lift: Stop ends a ride; the next movement starts a new one") {
    Ride r;
    double t = 0;
    float z = 0;
    for (int i = 0; i < 5; ++i) r.Step(true, kLift, z += 1, t += kFrame);
    r.Stop();
    CHECK_FALSE(r.Riding());
    CHECK(r.Step(true, kLift, z += 1, t += kFrame).event == Ride::Event::None);
    CHECK(r.Step(true, kLift, z += 1, t += kFrame).event == Ride::Event::Started);
}

TEST_CASE("Lift: jumps during or right after a ride keep the game's camera") {
    Ride r;
    double t = 10;
    float z = 0;
    CHECK_FALSE(liftlogic::LiftJump(t, r.LastRideAt()));  // never rode
    for (int i = 0; i < 5; ++i) r.Step(true, kLift, z -= 2, t += kFrame);
    REQUIRE(r.Riding());
    double last = r.LastRideAt();
    CHECK(liftlogic::LiftJump(t, last));                // jump while riding
    CHECK(liftlogic::LiftJump(last - 0.05, last));      // the ride still read active a few frames after take-off
    CHECK(liftlogic::LiftJump(last + 0.4, last));       // jumped right after it stopped
    CHECK_FALSE(liftlogic::LiftJump(last + 2.0, last));  // a normal jump later on
}
