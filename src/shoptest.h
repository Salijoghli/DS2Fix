#pragma once
// Probe for the shop features (fixes/shop.cpp: buy several at once, the item popup only for rolled results); one
// section of a combined test session. Inactive unless the flag file DS2Fix_shoptest is in the game folder at launch:
// then it deletes the flag file, switches the save guard on for the session (box purchases autosave: every save of
// the session goes to a temp folder, as with the dev toolkit) and logs "ShopTest:" lines.
//   1. Gets into Vulgrim's shop. Put Death next to Vulgrim with the dev toolkit (DS2Fix_devtest; Vulgrim's spots are
//      his spawn points in media/worlds.bin, each goto= ~250 units from him on the way in; the fast travel point's
//      own arrival, e.g. fasttravel=Z1_OS_05_Vulgrim_Icon_01, is the region's Start, far from him):
//        goto=Z1_OS_RN_5B/-15637,-19585,12720   first world, Z1_OS_05 spot (Vulgrim at -15424,-19716,12683)
//        goto=Z1_OS_06/18694,764,13090          first world, Z1_OS_06 spot (Vulgrim at 18795,992,13084)
//        goto=Z2_OS_Cave/-18297,-7108,2950      second world (Vulgrim at -18452,-7304,2946)
//        goto=Z3_AO_01/2671,-42671,-700         third world (Vulgrim at 2710,-42424,-741)
//      Within 700 units of a spot the probe does what the interact key does every 3 s (at most 6 times) until the
//      conversation opens, then selects its merchant option itself (talk=0: you talk and pick Shop). Vulgrim is only
//      there once the story has brought him to that spot; else the log shows "interact did nothing".
//   2. Moves the highlight down to the row whose name has `row` (default "box": the Gilded Box) and waits for it to
//      take a quantity; gives gilt and Boatman coins if Death can't pay for `qty` (Player::addCurrency /
//      addBoatmanCurrency).
//   3. Presses Right qty-1 times as a player would and checks the quantity and the row's text fields (the number,
//      price x qty, coins x qty); SHOT shop_quantity.
//   4. Presses Accept (Space; once more if a confirmation popup comes) and checks: qty bought, gilt and coins spent =
//      qty x the row's prices, and for a rolled result (boxes) the item popup open with the summary line;
//      SHOT shop_summary; Space closes the popup. A fixed result must leave no item popup.
//   5. With fixed=1 (default): moves the highlight to the row with `other` (default "artifact": the Legacy Artifact;
//      up first, then down) and buys one: a fixed result must leave no item popup (and is in the inventory), a rolled
//      one keeps it (closed with Space); SHOT shop_fixed.
//   "ShopTest: RESULT PASS|FAIL|SKIP ...". Flag file content (optional, one per line or separated by ';'):
//   "wait=<seconds>" (30-3600, default 600, counted from the first gameplay), "qty=<n>" (2-5, default 3),
//   "fixed=0|1", "talk=0|1", "row=<text>", "other=<text>" (matched in the row's item name, any case).
#include <string>

namespace shoptest {
// After fixes::shop and fixes::gun. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace shoptest
