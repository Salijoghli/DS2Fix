#pragma once

namespace fixes::shop {
// Shops: no "Random Item" popup for purchases whose result is not rolled ([Shop] SkipFixedPopup). See shop.cpp.
void Install();
void Reload();  // re-read settings (menus)

// Merchant dialogs: the list's focus is given back after a Buy? / Sell? question if the movie lost it (F2 Dev >
// Testing, on until confirmed). The dialogs and the focus are logged either way.
bool FocusFix();
void SetFocusFix(bool on);

// ---- For the in-game check (shoptest.cpp). Game thread. ----
struct LastBuy {
    int serial = 0;              // +1 per purchase (commitTransaction while buying)
    bool rolled = false;         // its result was rolled from a loot table
    bool popupSeen = false;      // the item popup was set up for it
    bool popupSkipped = false;   // fixed result: the item popup was answered at once
};
LastBuy Last();
bool ItemPopupOpen();  // the item popup DS2Fix saw set up last is the overlay window now
}  // namespace fixes::shop
