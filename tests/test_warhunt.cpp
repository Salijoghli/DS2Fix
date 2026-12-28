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
    CHECK(HowOften(L"Off").to == 0);
    CHECK(HowOften(L"").to == 0);
    CHECK(Wait(HowOften(L"Often"), 0) == 240);
    CHECK(Wait(HowOften(L"Often"), 1) == 480);
    CHECK(HowOften(L"Sometimes").from > HowOften(L"Often").to);
    CHECK(HowOften(L"Rarely").from > HowOften(L"Sometimes").to);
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

TEST_CASE("war hunt: when it is over") {
    CHECK(Over({true, 5000, 800, 0}) == End::None);
    CHECK(Over({true, 0, 800, 0}) == End::Beaten);
    CHECK(Over({false, 5000, 800, 0}) == End::Beaten);
    CHECK(Over({true, 5000, 800, 0, true}) == End::Beaten);  // his script keeps his health above 0
    CHECK(Over({true, 5000, 9000, 5}) == End::None);
    CHECK(Over({true, 5000, 9000, 9}) == End::Lost);
    CHECK(Shared("Interactive_Emerge"));
    CHECK_FALSE(Shared("Idle - Move"));
    CHECK_FALSE(Shared(""));
}
