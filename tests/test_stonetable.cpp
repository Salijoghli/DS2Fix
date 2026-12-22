#include <doctest/doctest.h>

#include <set>
#include <string>

#include "stonetablelogic.h"

using namespace stonetable;

TEST_CASE("stonetable: every mix of three stones has exactly one reward") {
    std::set<int> seen;
    int mixes = 0;
    for (int p = 0; p <= 3; ++p)
        for (int m = 0; p + m <= 3; ++m) {
            Placed s;
            s.count[kPower] = p;
            s.count[kMystic] = m;
            s.count[kResistance] = 3 - p - m;
            int r = Result(s);
            REQUIRE(r >= 0);
            CHECK(seen.insert(r).second);
            ++mixes;
        }
    CHECK(mixes == kCombos);
}

TEST_CASE("stonetable: rewards as the game gives them") {
    auto reward = [](int p, int m, int r) {
        Placed s;
        s.count[kPower] = p;
        s.count[kMystic] = m;
        s.count[kResistance] = r;
        int i = Result(s);
        return i < 0 ? std::string("-") : std::string(kTable[i].label).substr(17) + " " + kTable[i].value;
    };
    CHECK(reward(3, 0, 0) == "Strength +5");
    CHECK(reward(2, 1, 0) == "CriticalChance +2%");
    CHECK(reward(2, 0, 1) == "CriticalDamage +10%");
    CHECK(reward(1, 2, 0) == "ArcaneCriticalChance +2%");
    CHECK(reward(1, 1, 1) == "Health +30");
    CHECK(reward(1, 0, 2) == "Defense +20");
    CHECK(reward(0, 3, 0) == "Arcane +5");
    CHECK(reward(0, 2, 1) == "ArcaneCriticalDamage +10%");
    CHECK(reward(0, 1, 2) == "Wrath +20");
    CHECK(reward(0, 0, 3) == "Resistance +20");
    CHECK(reward(1, 1, 0) == "-");
    CHECK(reward(0, 0, 0) == "-");
}

TEST_CASE("stonetable: combinations still possible with the placed stones") {
    Placed s;
    int n = 0;
    for (auto& c : kTable) n += Reachable(c, s);
    CHECK(n == 10);
    s.count[kMystic] = 1;
    n = 0;
    for (auto& c : kTable) n += Reachable(c, s);
    CHECK(n == 6);
    s.count[kResistance] = 1;
    n = 0;
    for (auto& c : kTable) n += Reachable(c, s);
    CHECK(n == 3);
    s.count[kPower] = 1;
    n = 0;
    for (auto& c : kTable) n += Reachable(c, s);
    CHECK(n == 1);
}

TEST_CASE("stonetable: stones by icon, and in drawing order") {
    CHECK(StoneOf("img://ui_icons_small/ui_blackroot_icon_red") == kPower);
    CHECK(StoneOf("ui_blackroot_icon_blue") == kMystic);
    CHECK(StoneOf("ui_blackroot_icon_yellow") == kResistance);
    CHECK(StoneOf("ui_blackroot_icon_lure") == -1);
    CHECK(StoneOf("") == -1);
    for (auto& c : kTable) {
        Placed s;
        for (int i = 0; i < kSlots; ++i) {
            int st = StoneAt(c, i);
            REQUIRE(st >= 0);
            ++s.count[st];
            CHECK(StoneOf(IconOf(st)) == st);
        }
        CHECK(&kTable[Result(s)] == &c);
        CHECK(StoneAt(c, 3) == -1);
    }
    CHECK(StoneAt(kTable[7], 0) == kResistance);  // Defense: the pair first, the single stone last
    CHECK(StoneAt(kTable[7], 2) == kPower);
}

TEST_CASE("stonetable: names and letters tell the stones apart without colour") {
    std::set<std::string> names, letters;
    for (int s = 0; s < kStones; ++s) {
        names.insert(NameOf(s));
        letters.insert(LetterOf(s));
    }
    CHECK(names.size() == 3);
    CHECK(letters.size() == 3);
    CHECK(std::string(LetterOf(-1)).empty());
}

TEST_CASE("stonetable: the list grows with the menu text and stays on the page") {
    auto p = PlaceList(452, 195, 330, 1.0);
    CHECK(p.y == 195);
    CHECK(p.scale == 1);
    for (double k = 1; k <= 1.5; k += 0.05) {
        p = PlaceList(452, 195, 330, k);
        CHECK(p.scale == doctest::Approx(k));
        CHECK(p.y >= 107.9);
        CHECK(p.y + 330 * p.scale <= 612.1);
        CHECK(p.x + 350 * p.scale + 30 < 1280);
    }
}

TEST_CASE("stonetable: the prompt is there while stones are picked, not over the reward") {
    CHECK(WantsPrompt("$UI.Blackroot.Nav.AddStone"));
    CHECK(WantsPrompt("$UI.Blackroot.Nav.TradeStones"));
    CHECK_FALSE(WantsPrompt("$UI.Blackroot.Nav.Confirm"));
    CHECK_FALSE(WantsPrompt("$UI.Nav.Accept"));
    CHECK_FALSE(WantsPrompt(""));
}
