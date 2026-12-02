#include <doctest/doctest.h>

#include "shoplogic.h"

using namespace shoplogic;

TEST_CASE("Shop: affordable quantity is limited by gilt and Boatman coins") {
    CHECK(Affordable(5000, 10, 1000, 1) == 5);   // Gilded Box: 1000 gilt + 1 coin
    CHECK(Affordable(5000, 2, 1000, 1) == 2);    // coins run out first
    CHECK(Affordable(999, 10, 1000, 1) == 0);    // not even one
    CHECK(Affordable(30000, 0, 25000, 0) == 1);  // Legacy Artifact: no coin price
    CHECK(Affordable(1000000, 100, 1000, 1) == kMaxQuantity);
    CHECK(Affordable(1000000, 100, 1000, 1, 3) == 3);
    CHECK(Affordable(0, 0, 0, 0) == kMaxQuantity);  // free: only the cap
    CHECK(Affordable(-1, 5, 1000, 0) == 0);         // unknown funds count as none
    CHECK(Affordable(25000, 25, 5000, 5) == 5);     // Jeweled Box
}

TEST_CASE("Shop: quantity steps stay between 1 and the maximum") {
    CHECK(Step(1, 1, 5) == 2);
    CHECK(Step(5, 1, 5) == 5);
    CHECK(Step(1, -1, 5) == 1);
    CHECK(Step(3, -10, 5) == 1);
    CHECK(Step(2, 30, 5) == 5);
    CHECK(Step(4, 1, 0) == 1);  // can't afford more than one: stays at 1
    CHECK(Step(4, 0, 3) == 3);  // funds dropped below the shown quantity
}

TEST_CASE("Shop: totals") {
    CHECK(Total(1000, 3) == 3000);
    CHECK(Total(25000, 1) == 25000);
    CHECK(Total(0, 3) == 0);
    CHECK(Total(LLONG_MAX / 2, 3) == LLONG_MAX);
}

TEST_CASE("Shop: only loot boxes are bought several at once") {
    CHECK(IsRepeatable("$Items.Consumable.LootBox.Gilded"));
    CHECK(IsRepeatable("$Items.Consumable.LootBox.Jeweled"));
    CHECK(IsRepeatable("$Items.Consumable.LootBox.Artifact"));
    CHECK_FALSE(IsRepeatable("$Items.Consumable.Respec.Label"));
    CHECK_FALSE(IsRepeatable("$Items.Consumable.LootBox."));
    CHECK_FALSE(IsRepeatable("Gilded Box"));
    CHECK_FALSE(IsRepeatable(""));
}

TEST_CASE("Shop: numbers read like the movie shows them") {
    CHECK(ParseCount("1000") == 1000);
    CHECK(ParseCount(" 1 ") == 1);
    CHECK(ParseCount("25,000") == 25000);
    CHECK(ParseCount("25 000") == 25000);
    CHECK(ParseCount("") == -1);
    CHECK(ParseCount("Respec") == -1);
    CHECK(ParseCount("x3") == -1);
    CHECK(ParseCount("-5") == -1);
}

TEST_CASE("Shop: summary lists what a multi-buy gave") {
    CHECK(Summary({"Talisman", "Axe", "Talisman", "Talisman"}) == "3x Talisman, 1x Axe");
    CHECK(Summary({"Axe"}) == "1x Axe");
    CHECK(Summary({"", "Axe", ""}) == "1x Axe");
    CHECK(Summary({}).empty());
    CHECK(SummaryLine("You received:", {"Axe", "Axe"}, false) == "You received: 2x Axe");
    CHECK(SummaryLine("You received:", {}, false) == "You received:");
    CHECK(SummaryLine("", {"Axe"}, false) == "1x Axe");
    CHECK(SummaryLine("You received:", {"Bow & <Arrow>"}, true) == "You received: 1x Bow &amp; &lt;Arrow&gt;");
}

TEST_CASE("Shop: windows and the item popup by name") {
    CHECK(IsShopWindow("ui_vulgrim_menu/vendermenu"));
    CHECK(IsShopWindow("ui_merchant/MerchantMenu"));
    CHECK_FALSE(IsShopWindow("ui_merchant/blackrootmenu"));
    CHECK_FALSE(IsShopWindow("ui_merchant/trainermenu"));
    CHECK_FALSE(IsShopWindow(nullptr));
    CHECK(IsItemPopup("ui_merchant/genericitempopup"));
    CHECK(IsItemPopup("ui_merchant/GenericItemPopup"));
    CHECK_FALSE(IsItemPopup("ui_core/genericpopup"));
    CHECK_FALSE(IsItemPopup("ui_core/MerchantInfoDialog"));
}

