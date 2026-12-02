#pragma once
// Probe for the shop features (fixes/shop.cpp: buy several at once, the item popup only for rolled results); one
// section of a combined test session. Inactive unless the flag file DS2Fix_shoptest is in the game folder at launch:
// then it deletes the flag file, switches the save guard on for the session (box purchases autosave: every save of
// the session goes to a temp folder, as with the dev toolkit) and logs "ShopTest:" lines.
//   1. Waits (up to `wait`) for a shop in Buy mode whose highlighted row takes a quantity: open Vulgrim's shop and
//      highlight the Gilded Box (with the dev toolkit, a DS2Fix_devtest with fasttravel=Z1_OS_05_Vulgrim_Icon_01
//      takes Death to the world map's Vulgrim point in the first world, as the map's own fast travel does; talk to
//      him, Shop).
//   2. Gives gilt and Boatman coins if the row's price for `qty` is more than Death has (the game's own
//      Player::addCurrency / addBoatmanCurrency).
//   3. Presses Right qty-1 times as a player would and checks the quantity and the row's text fields (the number,
//      price x qty, coins x qty); SHOT shop_quantity.
//   4. Presses Accept (Space; once more if a confirmation popup comes) and checks: qty bought, gilt and coins spent =
//      qty x the row's prices, and for a rolled result (boxes) the item popup open with the summary line;
//      SHOT shop_summary; Space closes the popup. A fixed result must leave no item popup.
//   5. With fixed=1 (default): asks for another row (highlight the Legacy Artifact) and buys one: a fixed result
//      must leave no item popup (and is in the inventory), a rolled one keeps it (closed with Space); SHOT shop_fixed.
//   "ShopTest: RESULT PASS|FAIL|SKIP ...". Flag file content (optional, one per line or separated by ';'):
//   "wait=<seconds>" (30-3600, default 600), "qty=<n>" (2-5, default 3), "fixed=0|1".
#include <string>

namespace shoptest {
// After fixes::shop. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace shoptest
