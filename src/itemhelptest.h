#pragma once
// Probe for the item help text (fixes/itemhelp.cpp: special ability explanations and the "Scales with Death's level"
// line, in the inventory and on the other item screens); one section of a combined test session. Inactive unless the
// flag file DS2Fix_itemhelptest is in the game folder at launch: then it deletes the flag file and logs "ItemHelpTest:"
// lines.
//   1. Once Death has been in gameplay for 2 s (plus `delay`): every item in Death's seven gear containers with its
//      script class, its level, Death's level, whether its class keeps it at Death's level (the generated list,
//      fixes/scalingitems_list.h) and the help DS2Fix adds for it. Checks, for every owned scaling item: its level is
//      Death's level (the item scripts set it on every save load, the Abyssal armor also at each level up: this is
//      what the list claims), and its help has the scaling line. Items that are not on the list must not get it.
//   2. With `wait=<seconds>`: waits that long for the help text to be shown under the property rows of another item
//      screen (open a merchant, Vulgrim, Blackroot, ... and highlight an item with a special ability or a scaling
//      item) and logs the window it was shown in. SKIP (not FAIL) when none is opened in time.
//   3. "ItemHelpTest: RESULT PASS|FAIL|SKIP owned: ...; other screens: ...".
// Nothing is changed or saved. Flag file content (optional, one per line or separated by ';'): "delay=<seconds>"
// (0-600), "wait=<seconds>" (0-900, default 0: part 2 off).
#include <string>

namespace itemhelptest {
// After fixes::itemhelp. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace itemhelptest
