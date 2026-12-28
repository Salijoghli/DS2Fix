#include <doctest/doctest.h>

#include "warhuntlogic.h"

using namespace warhuntlogic;

TEST_CASE("war hunt: he comes along the way Death came") {
    Trail t;
    Point p;
    CHECK_FALSE(t.Pick({0, 0, 0}, &p));
    for (int i = 0; i <= 20; ++i) t.Add({i * 200.f, 0, 0});
    REQUIRE(t.Pick({4000, 0, 0}, &p));
    CHECK(p.x == 3000);  // the newest place at least kNear away
    t.Add({4010, 0, 0});  // a small step isn't kept
    REQUIRE(t.Pick({4010, 0, 0}, &p));
    CHECK(p.x == 3000);
    CHECK_FALSE(t.Pick({4000, 0, 900}, &p));   // climbed up meanwhile
    CHECK_FALSE(t.Pick({20000, 0, 0}, &p));    // too far
    t.Add({9000, 0, 0});  // a jump cuts the way
    CHECK_FALSE(t.Pick({9000, 0, 0}, &p));
    for (int i = 0; i < 200; ++i) t.Add({9000 + i * 160.f, 0, 0});  // longer than it keeps
    REQUIRE(t.Pick({9000 + 199 * 160.f, 0, 0}, &p));
    CHECK(p.x == 9000 + 193 * 160.f);
}

TEST_CASE("war hunt: how often and where") {
    CHECK(Wait(0) == 600);
    CHECK(Wait(1) == 1200);
    CHECK(Hunted("Z1_OS", "Z1_OS_08_01"));
    CHECK(Hunted("Z2_OS", ""));
    CHECK_FALSE(Hunted("Z2_OS", "Z2_OS_Tree"));
    CHECK_FALSE(Hunted("Z1_OS", "Z1_Twn_Rm02"));
    CHECK_FALSE(Hunted("Z1_MD3", "Z1_MD3_Rm13"));
    CHECK_FALSE(Hunted("", ""));
}

TEST_CASE("war hunt: he turns up again only where the camera doesn't look") {
    CHECK(InView({100, 0, 0}, {0, 1, 0}, {900, 500, 0}));
    CHECK_FALSE(InView({100, 0, 0}, {0, 1, 0}, {100, -500, 0}));
    CHECK(InView({100, 0, 0}, {-0.8f, 0, -0.6f}, {-500, 0, 0}));
    CHECK_FALSE(InView({100, 0, 0}, {-0.8f, 0, -0.6f}, {500, 0, 0}));
    CHECK(kBehind > kNear);
}

TEST_CASE("War hunts: held up by something on the way, he turns up closer") {
    Still s;
    s.Add({1000, 0, 0}, 0.1);
    double held = 0;
    for (int i = 0; i < 60; ++i) held = s.Add({1000 + (i % 3) * 5.f, 0, 0}, 0.1);  // steps on the spot
    CHECK(held > kStuckFor);
    CHECK(s.Add({1000 + 48.f, 0, 0}, 0.1) == 0);  // walks again
    double walking = 0;
    for (int i = 0; i < 100; ++i) walking = std::max(walking, s.Add({2000 + i * 4.8f, 0, 0}, 0.1));  // 48 units a second
    CHECK(walking < 1.5);
    Trail t;
    for (int x = 0; x <= 2000; x += 160) t.Add({float(x), 0, 0});
    Point p;
    REQUIRE(t.Pick({2000, 0, 0}, &p, kStuckNear));
    CHECK(p.x == 1440);
    CHECK(kStuckNear < kStuckAt);
    CHECK(kBehind < kLostAt);
}

TEST_CASE("War hunts: he is caught when he falls, not when he walks") {
    Drop d;
    bool fell = false;
    for (int i = 0; i < 600; ++i) fell |= d.Add(1000 - i * 0.8, 1 / 60.0);  // 48 units a second straight down a slope
    CHECK_FALSE(fell);
    d.Clear();
    double z = 1000, v = 0;
    int frames = 0;
    for (; frames < 120 && !fell; ++frames) v += 1000 / 60.0, z -= v / 60, fell = d.Add(z, 1 / 60.0);
    CHECK(fell);
    CHECK(d.Falling());
    CHECK(frames < 50);
    d.Clear();
    CHECK_FALSE(d.Falling());
    CHECK_FALSE(d.Add(z - 5000, 1 / 60.0));  // put somewhere else
    CHECK_FALSE(d.Add(z + 5000, 1 / 60.0));
}

TEST_CASE("War hunts: a pit's damage is told from a blow") {
    CHECK(Pit(153444, 53444));
    CHECK_FALSE(Pit(153444, 153444));
    CHECK_FALSE(Pit(153444, 140250));
    CHECK_FALSE(Pit(153444, 900));
}

TEST_CASE("War hunts: only ground Death stood on is on the trail") {
    CHECK(OnGround("Idle - Move"));
    CHECK(OnGround("Mounted - Normal"));
    for (const char* s : {"Fall", "Interactive_Death", "KillRegion - Respawn", "zTraversal Climb Wall - IdleR", ""}) CHECK_FALSE(OnGround(s));
}

TEST_CASE("war hunt: when it is over") {
    CHECK(Over({true, 5000, 800, 0}) == End::None);
    CHECK(Over({true, 0, 800, 0}) == End::Beaten);
    CHECK(Over({false, 5000, 800, 0}) == End::Lost);  // Death travelled away
    CHECK(Over({false, 0, 800, 0}) == End::Beaten);
    CHECK(Over({true, 5000, 800, 0, true}) == End::Beaten);  // his script keeps his health above 0
    CHECK(Over({true, 5000, 9000, 5}) == End::None);
    CHECK(Over({true, 5000, 9000, 9}) == End::Lost);
}
