#pragma once
// Probe for the shop popup fix (fixes/shop.cpp: the "Random Item" popup only for rolled results); one section of a
// combined test session. Inactive unless the flag file DS2Fix_shoptest is in the game folder at launch: then it deletes
// the flag file, switches the save guard on for the session (box purchases autosave: every save of the session goes
// to a temp folder, as with the dev toolkit) and logs "ShopTest:" lines.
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
//   2. Gives 100000 gilt and 30 Boatman coins (Player::addCurrency / addBoatmanCurrency).
//   3. Highlights the row whose name has `fixed` (default "artifact": the Legacy Artifact; Up / Down presses), buys
//      one (Space, and Space again for the "Buy?" confirmation): the result must count as fixed, its item popup must
//      be recognised and (with [Shop] SkipFixedPopup on) answered at once; SHOT shop_fixed.
//   4. Highlights the row with `rolled` (default "gilded": the Gilded Box) and buys one: the result must count as
//      rolled and its item popup stay open; SHOT shop_rolled; Space closes it.
//   "ShopTest: RESULT PASS|FAIL|SKIP ...". Flag file content (optional, one per line or separated by ';'):
//   "wait=<seconds>" (30-3600, default 600, counted from the first gameplay), "talk=0|1", "fixed=<text>",
//   "rolled=<text>" (matched in the row's item name, any case).
#include <string>

namespace shoptest {
// After fixes::shop and fixes::gun. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace shoptest
