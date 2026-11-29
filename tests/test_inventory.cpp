#include <doctest/doctest.h>

#include "inventorylogic.h"

using namespace inventorylogic;

TEST_CASE("Inventory: bag containers get the setting, never less than their own size") {
    CHECK(EffectiveSlots(21, 42) == 42);
    CHECK(EffectiveSlots(22, 42) == 42);
    CHECK(EffectiveSlots(21, 21) == 21);  // the game's size: unchanged
    CHECK(EffectiveSlots(50, 42) == 50);  // already larger: kept
}

TEST_CASE("Inventory: unsized containers are left alone") {
    CHECK(EffectiveSlots(kUnlimited, 42) == kUnlimited);
    CHECK(EffectiveSlots(kUnlimited, kMaxSlots) == kUnlimited);
    CHECK(EffectiveSlots(0, 42) == 0);
    CHECK(EffectiveSlots(-1, 42) == -1);
}

TEST_CASE("Inventory: room check matches the game's count < slots") {
    CHECK(HasRoom(20, 21, 21));
    CHECK_FALSE(HasRoom(21, 21, 21));
    CHECK(HasRoom(21, 21, 42));
    CHECK(HasRoom(41, 21, 42));
    CHECK_FALSE(HasRoom(42, 21, 42));
    CHECK_FALSE(HasRoom(30, 21, 21));  // a save with more items than the game's size: nothing more fits
    CHECK(HasRoom(999, kUnlimited, 42));
}

TEST_CASE("Inventory: setting is clamped to 21..210") {
    CHECK(ClampSetting(0) == kMinSlots);
    CHECK(ClampSetting(21) == 21);
    CHECK(ClampSetting(42) == 42);
    CHECK(ClampSetting(5000) == kMaxSlots);
}
