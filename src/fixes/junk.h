#pragma once
// Junk: in the inventory, J (left stick click) marks the highlighted item, K (right stick click) twice sells every marked
// one on the spot for 40 % of what a merchant pays. See junk.cpp.
#include <string>

namespace fixes::junk {
void Install(const std::wstring& gameDir);  // after itemhelp, rename, inventorygrid and cheats
void Reload();                              // [Shop] JunkPercent (0 = off)
}  // namespace fixes::junk
