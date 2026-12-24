#pragma once

#include <string>

namespace fixes::shop {
// Shops: no "Random Item" popup for purchases whose result is not rolled ([Shop] SkipFixedPopup). See shop.cpp.
void Install();
void Reload();  // re-read settings (menus)
// The window is a merchant's (Vulgrim's and the trainers' too).
bool IsMerchantWindow(const char* name);

// Merchant dialogs: the list's focus is given back after a Buy? / Sell? question if the movie lost it. The dialogs and
// the focus are logged.

// Shop keys: Q / E switch the merchant screen's Buy / Sell tabs and A / D its item categories, as the pad's LB / RB
// and LT / RT do (the movie's own input handlers get the same key events). F2 Testing switch, on by default.
bool ShopKeys();
void SetShopKeys(bool on);

// ---- For the in-game check. Game thread. ----
struct Shown {
    bool valid = false;     // a merchant movie was read since it opened
    std::string mode;       // its g_Mode: "buy" / "sell"
    int category = -1;      // the category list's selected index
    int categories = 0;     // how many categories it lists
    int keyActions = 0;     // presses of the shop keys passed to the movie (whole session)
    int platform = -2;      // the game's button platform at the caps' last update (input::GameButtonPlatform)
    std::string caps;       // the letters on the four caps as drawn ("Q E A D", "-" for none), "" not read yet
};
Shown ShopShown();
struct LastBuy {
    int serial = 0;              // +1 per purchase (commitTransaction while buying)
    bool rolled = false;         // its result was rolled from a loot table
    bool popupSeen = false;      // the item popup was set up for it
    bool popupSkipped = false;   // fixed result: the item popup was answered at once
};
LastBuy Last();
bool ItemPopupOpen();  // the item popup DS2Fix saw set up last is the overlay window now
// The merchant list movie (ui_merchant/MerchantMenu.swf) while its window is in front and it was drawn; else nullptr.
// Game thread.
void* MerchantRoot();
}  // namespace fixes::shop
