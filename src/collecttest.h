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
//      none; a row showing the fallback quest circle is logged as a note), the collectibles not drawn (other floor /
//      room not revealed / room not on the map) with the map's rooms read, and the icon sources used on the map,
//      in the legend (with their texture sizes) and the panel;
//   2b. once: centres the nearest drawn collectible, then at zoom 1, 0.5, 0.25 and 2 logs "CollectTest: zoom Z: map
//      badge B units = R x the game's quest marker (48), icon I units; ...; legend / panel badge 22 stage units"
//      (FAIL if B is outside 0.75 .. 1.45 markers) and "CollectTest: SHOT zoom_<100*Z>" (1.5 s for the session
//      script's screenshot); restores the zoom; logs "CollectTest: texture <pkg/texture> W x H" (or NOT LOADED)
//      for every icon source;
//   3. with no dungeon group on this map (in a dungeon) presses Space (the game's overworld map toggle) and logs again;
//   4. glides the view to the first dungeon group and logs the panel text the selection shows there, its rows with
//      an icon (FAIL when one has none), "CollectTest: SHOT dungeon_panel", and checks the legend icons again;
//   5. closes the map (Esc; Space back first if it toggled) and logs "CollectTest: RESULT PASS|FAIL ...".
// Zero cost without the flag file.
#include <string>

namespace collecttest {
void Install(const std::wstring& gameDir);  // after fixes::collectibles and worldmap
}  // namespace collecttest
