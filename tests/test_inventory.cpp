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
