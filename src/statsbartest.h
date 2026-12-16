#pragma once
// Probe for the health block on the character menu's Character Stats panel on screens that aren't 16:9
// (menuhealthlogic.h, fixes/hud.cpp). Inactive unless the flag file DS2Fix_statsbartest is in the game folder at launch
// (with DS2Fix_padtest: the menu is opened with the virtual pad): then it deletes the flag file and, "delay=<s>" of
// gameplay later (default 5), at the start size and at each "sizes=<w>x<h>,..." size (default 2560x1080,3840x1080,1920x1200;
// a size larger than the monitor becomes the largest of its shape that fits), changed live and never saved:
//   Back opens the character menu on the page it was left on (Character or Inventory), RB / LB goes to the other, B
//   closes it. On both pages the health
//   block's bars and medallion and the panel (m_Stats) are read back from the two movies and compared in the menu's stage
//   units: the block must sit where it sits at the start size (16:9) within 2 units, and its bars inside the panel.
// Each page logs the game's own place too (how far off it would be) and "StatsBarTest: SHOT statsbar_<w>x<h>_<page>";
// "StatsBarTest: RESULT PASS|FAIL|SKIP ...". Then the start size is back. ~13 s per size.
#include <string>

namespace statsbartest {
// After fixes::hud, fixes::resolution. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace statsbartest
