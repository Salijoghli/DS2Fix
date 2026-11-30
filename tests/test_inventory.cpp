#include <doctest/doctest.h>

#include "inventorylogic.h"

using namespace inventorylogic;

TEST_CASE("Inventory: gear categories get 3 more rows of 7") {
    CHECK(kSlots == 42);
    CHECK(EffectiveSlots(21) == 42);
    CHECK(EffectiveSlots(22) == 43);  // armor: the hidden base item keeps its own slot, 42 stay visible
}

TEST_CASE("Inventory: unsized containers are left alone") {
    CHECK(EffectiveSlots(kUnlimited) == kUnlimited);
    CHECK(EffectiveSlots(0) == 0);
    CHECK(EffectiveSlots(-1) == -1);
}

TEST_CASE("Inventory: room check matches the game's count < slots, with the extra rows") {
    CHECK(HasRoom(21, 21));
    CHECK(HasRoom(41, 21));
    CHECK_FALSE(HasRoom(42, 21));
    CHECK(HasRoom(42, 22));
    CHECK_FALSE(HasRoom(43, 22));
    CHECK(HasRoom(999, kUnlimited));
}

TEST_CASE("Inventory grid: gear categories are padded to their full capacity") {
    CHECK(PaddedLength(0) == 42);
    CHECK(PaddedLength(1) == 42);
    CHECK(PaddedLength(21) == 42);
    CHECK(PaddedLength(42) == 42);
    CHECK(PaddedLength(43) == 49);  // more than the capacity (an old save): a full last row
    CHECK(PaddedLength(-1) == -1);
}

TEST_CASE("Inventory grid: gear category names") {
    CHECK(IsGearCategory("PrimaryWeapon"));
    CHECK(IsGearCategory("bodyarmor"));
    CHECK(IsGearCategory("Talisman"));
    CHECK_FALSE(IsGearCategory("overview"));
    CHECK_FALSE(IsGearCategory("Quest"));
    CHECK_FALSE(IsGearCategory("Bootsx"));
    CHECK_FALSE(IsGearCategory(""));
    CHECK_FALSE(IsGearCategory(nullptr));
}

TEST_CASE("Inventory grid: a selection on an empty tile sticks at the last item, as the game's grid does") {
    CHECK(ClampSelection(5, 10, 42) == 5);    // a real entry stays
    CHECK(ClampSelection(10, 10, 42) == 9);   // the first empty tile -> the last item
    CHECK(ClampSelection(41, 10, 42) == 9);
    CHECK(ClampSelection(3, 0, 42) == -1);    // no items: nothing selected
    CHECK(ClampSelection(-1, 10, 42) == -1);  // nothing selected stays so
    CHECK(ClampSelection(30, 30, 30) == 30);  // no padding: left alone
}

TEST_CASE("Inventory grid: indicator right of the grid, panel moved by what it adds") {
    // grid right 473, gap 10, column left at 514 (the component's place) -> moved 31 left to 483
    CHECK(IndicatorDx(473, 10, 514) == doctest::Approx(-31));
    CHECK(IndicatorDx(473, 10, 483) == doctest::Approx(0));
    CHECK(PanelShift(524, 473) == doctest::Approx(51));
    CHECK(PanelShift(400, 473) == doctest::Approx(0));
}
