#include <doctest/doctest.h>

#include "possessedarmorlogic.h"

using namespace possessedarmor;

TEST_CASE("possessed armor: which items") {
    for (int slot = 0; slot < 4; ++slot) {
        for (int rarity = 0; rarity <= 3; ++rarity) {
            CHECK(CanPossess(false, true, slot, rarity));
            CHECK_FALSE(CanPossess(false, false, slot, rarity));  // off: the game's answer
        }
        CHECK_FALSE(CanPossess(false, true, slot, kLegendary));
        CHECK_FALSE(CanPossess(false, true, slot, kPossessed));
        CHECK_FALSE(CanPossess(false, true, slot, -1));  // not read
    }
    CHECK_FALSE(CanPossess(false, true, -1, 2));  // talismans, everything else
    CHECK_FALSE(CanPossess(false, true, 5, 2));   // a weapon the game refuses
    CHECK(CanPossess(true, false, 4, 0));         // weapons as ever
}

TEST_CASE("possessed armor: its name") {
    CHECK(Name("Wanderer Shroud") == "Possessed Wanderer Shroud");
    CHECK(Name("Possessed Wanderer Shroud").empty());
    CHECK(Name("$Item.Armor.PickupTitle").empty());
    CHECK(Name("").empty());
}

TEST_CASE("possessed armor: how often") {
    CHECK(Chance(true, 1, -1, -1) == kChance);
    CHECK(Chance(true, 1, 0, -1) == 0);    // a table that says never
    CHECK(Chance(true, 1, 20, -1) == 20);
    CHECK(Chance(false, 1, -1, -1) == -1);
    CHECK(Chance(true, 4, 5, 100) == 5);   // weapons are never changed
    CHECK(Chance(true, 2, -1, 100) == 100);
}
