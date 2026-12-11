#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "diaglogic.h"
#include "recentlogic.h"

using namespace recentlogic;

TEST_CASE("recent: press text") {
    int jump[] = {0x04};
    CHECK(PressText("Space", jump, 1) == "Space (Jump)");
    int two[] = {0x04, 0x05, 0x04};
    CHECK(PressText("Space", two, 3) == "Space (Jump, Interact)");
    int odd[] = {0x7E};
    CHECK(PressText("F5", odd, 1) == "F5 (cmd 0x7E)");
    CHECK(PressText("F5", nullptr, 0) == "F5");
}

TEST_CASE("recent: ring merges repeats and keeps the last 30 s") {
    Ring r;
    r.Push(100.0, Kind::Screen, "gameplay");
    r.Push(110.0, Kind::Input, "W (Move forward)");
    r.Push(110.5, Kind::Input, "W (Move forward)");
    r.Push(111.2, Kind::Input, "W (Move forward)");
    r.Push(120.0, Kind::Move, "Idle");
    r.Push(120.3, Kind::Move, "Run");
    r.Push(120.8, Kind::Move, "Jump");
    r.Push(121.5, Kind::Move, "Fall");
    r.Push(125.0, Kind::Menu, "F2 menu opened");
    auto l = r.Lines(135.0);
    // 100.0 is 35 s back: left out.
    REQUIRE(l.size() == 4);
    CHECK(l[0] == "  -25.0 s  input: W (Move forward) x3");
    CHECK(l[1] == "  -15.0 s  move: Idle > Run > Jump");
    CHECK(l[2] == "  -13.5 s  move: Fall");
    CHECK(l[3] == "  -10.0 s  DS2Fix: F2 menu opened");
    // Events after `now` (the note prompt's time) are not shown.
    CHECK(r.Lines(122.0).size() == 4);
    CHECK(r.Lines(120.5).back().find("Idle > Run") != std::string::npos);
}

TEST_CASE("recent: ring overflow and line cap") {
    Ring r;
    for (int i = 0; i < 600; ++i) r.Push(i * 0.01, Kind::Input, "key " + std::to_string(i));
    CHECK(r.Size() == Ring::kCap);
    CHECK(std::string(r.At(Ring::kCap - 1).text) == "key 599");
    auto l = r.Lines(6.0, 30, 60);
    REQUIRE(l.size() == 61);
    CHECK(l[0] == "  (196 earlier lines left out)");
    CHECK(l.back().find("key 599") != std::string::npos);
    // Long texts are cut, never overflow.
    Ring t;
    t.Push(1, Kind::Screen, std::string(300, 'x'));
    CHECK(std::string(t.At(0).text).size() == sizeof(Event::text) - 1);
}

TEST_CASE("recent: equipment changes and gear names") {
    std::vector<std::string> a = {"Primary: Scythe A", "Chest: own look"};
    std::vector<std::string> b = {"Primary: Scythe B", "Chest: own look"};
    auto c = EquipChanges(a, b);
    REQUIRE(c.size() == 1);
    CHECK(c[0] == "Primary: Scythe B");
    CHECK(EquipChanges(a, a).empty());
    CHECK(std::string(GearSlotName(1)) == "Death Grip");
    CHECK(Rel(0.04) == "-0.0 s");
}

TEST_CASE("diag: the player's note") {
    using diaglogic::NoteLine;
    CHECK(NoteLine("  froze\tafter the\r\nswing  ") == "froze after the swing");
    CHECK(NoteLine("   ") == "");
    std::string longText(300, 'a');
    CHECK(NoteLine(longText, 10) == "aaaaaaaaaa...");
    // Cut at a character boundary: "é" is two bytes.
    CHECK(NoteLine("aaaaaaaaa\xC3\xA9", 10) == "aaaaaaaaa...");
}
