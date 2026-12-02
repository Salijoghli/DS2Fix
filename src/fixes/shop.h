#pragma once
#include <string>

namespace fixes::shop {
// Shops (merchants, Vulgrim): buy several of a row at once ([Shop] MultiBuy), and no "Random Item" popup for
// purchases whose result is not rolled ([Shop] SkipFixedPopup). See shop.cpp.
void Install();
void Reload();  // re-read settings (menus)

// menuscroll, game thread, before it turns wheel notches into Up / Down presses in a menu: true when the pointer is
// over the highlighted shop row that takes a quantity, which then changes by `notches` (+ = up = more) instead.
bool TakeWheel(int notches);

// ---- For the in-game check (shoptest.cpp). Game thread. ----
struct TestState {
    bool open = false;          // a shop window (merchant / Vulgrim) is in front, in Buy mode
    bool overlay = false;       // a popup is open over it
    int focus = -1;             // highlighted row (merchantIndex)
    std::string name;           // its item's name
    bool eligible = false;      // the row takes a quantity
    int quantity = 1, max = 1;  // chosen quantity, most the player can buy now
    long long price = 0, boatman = 0;
    bool display = false;       // the row's number fields were found in the movie
    std::string shownQuantity, shownPrice, shownCoins;  // what they show now ("" = field not found)
};
TestState Test();
long long Gilt();   // -1 unknown
long long Coins();  // -1 unknown
struct LastBuy {
    int serial = 0;           // +1 per Accept handled (single purchases too)
    int asked = 0, bought = 0;
    bool rolled = false;      // the last purchase's result was rolled from a loot table
    bool popupSkipped = false;    // fixed result: the item popup was closed at once
    int popupsClosed = 0;         // item popups DS2Fix closed (skipped or in between a multi-buy)
    std::string summary;          // the summary line set in the last popup ("" none)
    std::string stopReason;       // why a multi-buy stopped early ("" = it didn't)
    long long giltSpent = 0, coinsSpent = 0;
};
LastBuy Last();
// Changes the highlighted row's quantity by `delta` as a key press would (applied at the next frame).
void TestStep(int delta);
// Works the highlighted row out again at the next frame (after the probe gave gilt).
void TestRefresh();
}  // namespace fixes::shop
