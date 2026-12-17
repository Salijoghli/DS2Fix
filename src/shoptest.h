#pragma once
// Probe for the shop popup fix (fixes/shop.cpp: the "Random Item" popup only for rolled results); one section of a
// combined test session. Inactive unless the flag file DS2Fix_shoptest is in the game folder at launch: then it deletes
// the flag file, switches the save guard on for the session (box purchases autosave: every save of the session goes
// to a temp folder, as with the dev toolkit) and logs "ShopTest:" lines.
//   1. Gets into Vulgrim's shop. Default (open=1): opens it directly, anywhere, through the game's own Shop path
//      without the conversation (the dialog manager's showMerchant with Vulgrim's merchant object, see shoptest.cpp):
//      his real stock, no travel, no merchant in the world needed; "ShopTest: direct open: showMerchant(...) called".
//      open=0 or go=1: through a merchant in the world instead. Put Death next to Vulgrim with the dev toolkit
//      (DS2Fix_devtest; Vulgrim's spots are his spawn points in media/worlds.bin, each goto= ~250 units from him on the
//      way in; the fast travel point's own arrival, e.g. fasttravel=Z1_OS_05_Vulgrim_Icon_01, is the region's Start, far from him):
//        goto=Z1_OS_RN_5B/-15637,-19585,12720   first world, Z1_OS_05 spot (Vulgrim at -15424,-19716,12683)
//        goto=Z1_OS_06/18694,764,13090          first world, Z1_OS_06 spot (Vulgrim at 18795,992,13084)
//        goto=Z2_OS_Cave/-18297,-7108,2950      second world (Vulgrim at -18452,-7304,2946)
//        goto=Z3_AO_01/2671,-42671,-700         third world (Vulgrim at 2710,-42424,-741)
//      Within 700 units of a spot the probe does what the interact key does every 3 s (at most 6 times) until the
//      conversation opens, then selects its merchant option itself (talk=0: you talk and pick Shop). Vulgrim is only
//      there once the story has brought him to that spot. The interact reaches only ~70 units: at the ~250 of these
//      goto= spots it logs "interact did nothing" (sessions 2026-12-06 / 10, Vulgrim was there); add
//      pos=-15490,-19700,12680 after the first one (68 units from him: the shop opens). Tri-Stone's trainer:
//      goto=Z1_Twn_Rm02/3130,-14944,14085 (Thane, ui_merchant/trainermenu).
//   2. Gives 100000 gilt and 30 Boatman coins (Player::addCurrency / addBoatmanCurrency).
//   3. Highlights the row whose name has `fixed` (default "artifact": the Legacy Artifact; Up / Down presses), buys
//      one (Space, and Space again for the "Buy?" confirmation): the result must count as fixed, its item popup must
//      be recognised and (with [Shop] SkipFixedPopup on) answered at once; SHOT shop_fixed.
//   4. Highlights the row with `rolled` (default "gilded": the Gilded Box) and buys one: the result must count as
//      rolled and its item popup stay open; SHOT shop_rolled; Space closes it.
//   "ShopTest: RESULT PASS|FAIL|SKIP ...". Flag file content (optional, one per line or separated by ';'):
//   "wait=<seconds>" (30-3600, default 600, counted from the first gameplay), "talk=0|1", "fixed=<text>",
//   "rolled=<text>" (matched in the row's item name, any case).
//   Other merchants: Tri-Stone's Alya, Muria and Thane (the trainer) and Ostegoth are in the spot table too; the
//   merchant, Vulgrim and trainer windows all use ui_merchant/MerchantMenu.swf.
//   "buy=0": open the shop, buy nothing and leave it to the session (do.py); after it closes the probe opens the next
//   merchant Death is put next to. "trace=1": log what the merchant movie and the game call on each other.
//   "keys=1" (the regression launch; implies buy=0): the shop keys (fixes/shop.cpp): Q / E / A / D presses, each
//   followed by what the movie shows (mode Buy / Sell, category index): Q -> Buy, E -> Sell (SHOT shop_keys_sell),
//   D, D -> two categories on (wrapping; SHOT shop_keys_category), A -> one back, D with the F2 switch off -> nothing,
//   E on Sell -> nothing, Q -> Buy (SHOT shop_keys_buy); then Esc leaves the shop. "prompts=1" (with keys=1 and the
//   virtual pad, DS2Fix_padtest): first the caps' letters against the game's own prompt mode, untouched / after LB /
//   after Q and a mouse move / after LB (SHOT shop_prompts_start / _pad / _key / _pad2). "go=1" (the fallback to the direct
//   open): travel to Vulgrim's first-world spot first (goto + pos, ~70 units from him: the interact reach) and talk. "delay=<s>": gameplay seconds
//   (wall time from the first gameplay frame) before anything. "names=1" (implies buy=0; after the key checks with
//   keys=1): the item names in the merchant fields (itemhelp's name fit): two passes over the Sell side's categories
//   and the Buy list (E, 8 Down per category and D, Q, 8 Down), [ItemPanel] RarityName + LevelMarker on, then both
//   off (in memory only); each field's text, textWidth, room and size read back. On: every name within its field's
//   room; off: every name at the game's size ("ShopTest: names on|off: ..." lines, then Esc leaves the shop).
#include <string>

namespace shoptest {
// After fixes::shop and fixes::gun. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
// Dev toolkit's shop=open: Vulgrim's shop as the probe opens it (without the probe). Game thread, in gameplay.
bool OpenShop(std::string& why);
}  // namespace shoptest
