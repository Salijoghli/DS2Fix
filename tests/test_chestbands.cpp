#include <doctest/doctest.h>

#include "chestbandslogic.h"

using namespace chestbandslogic;

namespace {
Child C(int rarity, int chance, int min = 0, int max = 100) { return {{min, max}, rarity, chance, 7}; }
Band T(int min, int max, std::vector<Child> ch, int chance = 100) { return {true, {min, max}, chance, std::move(ch)}; }
Band Link(int chance = 100) { return {false, {0, 100}, chance, {}}; }

// Loot_ChestMedium as shipped: the range on each link.
std::vector<Band> Medium() {
    return {T(0, 100, {C(0, 75, 1, 9), C(1, 10, 1, 9), C(2, 3, 1, 9)}),
            T(0, 100, {C(1, 75, 10, 16), C(2, 10, 10, 16), C(3, 3, 10, 16)}),
            T(0, 100, {C(1, 3, 17, 20), C(2, 75, 17, 20), C(3, 10, 17, 20)}),
            T(0, 100, {C(0, 75, 21, 25), C(1, 10, 21, 25), C(2, 3, 21, 25)}),
            T(0, 100, {C(1, 75, 26, 28), C(2, 10, 26, 28), C(3, 3, 26, 28)}),
            T(0, 100, {C(1, 3, 29, 30), C(2, 75, 29, 30), C(3, 10, 29, 30)}),
            Link(), Link(), Link(50), Link(25), Link(5)};
}
// Loot_ChestSmall as shipped: the range on the nested table, mixed ranges inside 10-16, fewer entries from 21 on.
std::vector<Band> Small() {
    return {T(1, 9, {C(0, 75), C(1, 5)}, 50),
            T(10, 16, {C(0, 75), C(1, 10, 10, 16), C(2, 3, 10, 16)}, 50),
            T(17, 20, {C(1, 75), C(2, 10), C(3, 3)}, 50),
            T(21, 25, {C(0, 75), C(1, 10)}, 50),
            T(26, 28, {C(0, 75), C(2, 3)}, 50),
            T(29, 30, {C(1, 75), C(2, 10), C(3, 3)}, 50),
            Link(), Link(), Link(50), Link(5)};
}
// Loot_ChestLarge: two entries in the 17-20 band, three in the copies.
std::vector<Band> Large() {
    return {T(0, 100, {C(1, 75, 1, 9), C(2, 20, 1, 9), C(3, 5, 1, 9)}),
            T(0, 100, {C(1, 5, 10, 16), C(2, 75, 10, 16), C(3, 20, 10, 16)}),
            T(0, 100, {C(2, 60, 17, 20), C(3, 40, 17, 20)}),
            T(0, 100, {C(1, 75, 21, 25), C(2, 20, 21, 25), C(3, 5, 21, 25)}),
            T(0, 100, {C(1, 5, 26, 28), C(2, 75, 26, 28), C(3, 20, 26, 28)}),
            T(0, 100, {C(2, 60, 29, 30), C(3, 40, 29, 30)}),
            Link(), Link(50), Link(50)};
}

void CheckFixed(std::vector<Band> bands) {
    std::vector<Band> before = bands;
    Plan p = MakePlan(bands);
    REQUIRE(p.Ok());
    CHECK(p.source == 2);
    CHECK(p.targets == std::vector<int>{3, 4, 5});
    CHECK(p.top == 30);
    // Vanilla: 21-25 rolls other (early-game) odds than 17-20.
    CHECK(Describe(bands, 21) != Describe(bands, 20));
    Apply(bands, Writes(bands, p));
    for (int l = 17; l <= 30; ++l) {
        CAPTURE(l);
        CHECK(Describe(bands, l, true) == Describe(before, 20, true));
    }
    for (int l = 0; l <= 16; ++l) CHECK(Describe(bands, l, true) == Describe(before, l, true));  // untouched below 17
    CHECK(Describe(bands, 31) == Describe(before, 31));
    for (size_t i = 6; i < bands.size(); ++i) CHECK(bands[i].level.max == before[i].level.max);  // gilt, consumables
    // Fixed tables aren't planned again.
    CHECK_FALSE(MakePlan(bands).Ok());
}
}  // namespace

TEST_CASE("Chest bands: the three chest tables roll the 17-20 band from 21 on") {
    CheckFixed(Medium());
    CheckFixed(Small());
    CheckFixed(Large());
}

TEST_CASE("Chest bands: writes go where the 20 bound is") {
    auto m = Medium();
    auto wm = Writes(m, MakePlan(m));
    // three links of the 17-20 band, then the three copied bands' own MaxLevel
    REQUIRE(wm.size() == 6);
    for (int i = 0; i < 3; ++i) {
        CHECK(wm[i].band == 2);
        CHECK(wm[i].child == i);
        CHECK(wm[i].value == 30);
    }
    CHECK(wm[3].band == 3);
    CHECK(wm[3].child == -1);
    CHECK(wm[3].value == -1);  // 0..-1: never counts
    auto s = Small();
    auto ws = Writes(s, MakePlan(s));
    REQUIRE(ws.size() == 4);
    CHECK((ws[0].band == 2 && ws[0].child == -1 && ws[0].value == 30));
    CHECK((ws[1].band == 3 && ws[1].value == 20));
    CHECK((ws[2].band == 4 && ws[2].value == 25));
    CHECK((ws[3].band == 5 && ws[3].value == 28));
}

TEST_CASE("Chest bands: unexpected layouts are left alone") {
    auto noSource = Medium();
    noSource[2] = T(0, 100, {C(1, 3, 17, 21)});
    CHECK(MakePlan(noSource).error == "a band spans levels 20-21");
    auto gap = Small();
    gap[4].level = {27, 28};
    CHECK(MakePlan(gap).error == "the bands from level 21 on have a gap");
    auto overlap = Small();
    overlap[4].level = {25, 28};
    CHECK(MakePlan(overlap).error == "the bands from level 21 on overlap");
    auto none = Small();
    none.resize(3);
    CHECK(MakePlan(none).error == "no band from level 21 on");
    std::vector<Band> links{Link(), Link()};
    CHECK(MakePlan(links).error == "no band ends at level 20");
    auto two = Small();
    two[1].level = {10, 20};
    CHECK(MakePlan(two).error == "two bands end at level 20");
    CHECK(Writes(two, MakePlan(two)).empty());
}

TEST_CASE("Chest bands: description") {
    auto s = Small();
    CHECK(Describe(s, 18) == "[50 | Enchanted 75, Rare 10, Elite 3]");
    CHECK(Describe(s, 12) == "[50 | Common 75, Enchanted 10, Rare 3]");
    CHECK(Describe(s, 0) == "-");
    CHECK(Effective(Medium()[2]).min == 17);
    CHECK(Effective(Medium()[2]).max == 20);
    CHECK(Effective(s[1]).max == 16);
}
