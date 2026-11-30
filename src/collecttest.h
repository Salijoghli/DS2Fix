#pragma once
// Probe for the collectibles on the world map (one section of a combined test session). Inactive unless the flag file
// DS2Fix_collecttest is in the game folder at launch: then it deletes the flag file and, once Death is in gameplay
// (plus "delay=<s>" from the flag file, 0-1200), drives the check itself and logs "CollectTest:" lines:
//   1. opens the world map with the key bound to the Chronicle menu (skipped if the map is already open); when the
//      menu comes up on another page (it reopens on the last one used), clicks its map tab ("CollectTest: the menu
//      opened on ...: map tab N clicked"), so the probe order does not matter;
//   2. after 2.5 s logs the map region and floor shown, the icons drawn / in view / dimmed / hidden per type, the
//      dungeon groups on that map, the found / total counts per type from the save values, the icon textures
//      loaded and the save worlds read, and the legend rows with / without a loaded icon (FAIL when a shown row has
//      none; a row showing the fallback quest circle is logged as a note);
//   3. with no dungeon group on this map (in a dungeon) presses Space (the game's overworld map toggle) and logs again;
//   4. glides the view to the first dungeon group and logs the panel text the selection shows there, and checks the
//      legend icons again;
//   5. closes the map (Esc; Space back first if it toggled) and logs "CollectTest: RESULT PASS|FAIL ...".
// Zero cost without the flag file.
#include <string>

namespace collecttest {
void Install(const std::wstring& gameDir);  // after fixes::collectibles and worldmap
}  // namespace collecttest
