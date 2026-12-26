#pragma once
#include <string>

// Collectibles on the world map: Book of the Dead pages, Lost Relics, Stonebites, gnome statues, chests and Boatman
// coins (table generated from the levels by tools/collectibles.py, collectibles_list.h). On the map of the area they
// are in they show at their place as the item's art (on a dark halo, or a small dark disc where the art has a square
// background), only on the floor shown and in rooms that are revealed;
// a dungeon's are grouped on its overworld map: with the selection on the dungeon (or the pointer over it) a panel
// under the location name lists them per type, found / total (Lost Relics / Stonebites also how many were turned in,
// from their quest). A legend row says where the missing ones without an icon are (a dungeon's name, an unexplored area,
// another floor), never the exact spot, once "Toggle Hints" in the map's bar turned that on ([Collectibles] Hints). All shown or none ([Collectibles] Show). Found ones are hidden, dimmed or shown ([Collectibles]
// Collected), read live from the save values the pickups' own scripts set. Legend rows bottom left.
namespace fixes::collectibles {
void Install();  // after waypoint and worldmap
void Reload();   // re-read [Collectibles] (menu)

// ---- For the in-game check. Game thread.
namespace test {
struct Stats {
    bool mapSeen;            // the icon pass ran on the full map since the last Reset
    std::string map;         // map region shown ("" unknown)
    int level;               // floor shown
    int drawn[6];            // icons drawn last frame per type
    int visible[6];          // of those, inside the visible rect
    int dimmed[6];           // of those, drawn dimmed (found)
    int hidden[6];           // found ones not drawn ([Collectibles] Collected = Hide)
    int groups;              // dungeon groups on this map
    int groupSpots;          // collectibles in them
    int found[6], total[6];  // whole table: found per type (save values) / total
    int iconsLoaded, iconCount;  // icon textures loaded / icons
    bool saveRead;           // the player data's save values were readable
    std::string saveWorlds;  // the worlds the save values hold (names)
    std::string panel;       // the hover panel's text ("" hidden)
    std::string hints;       // the legend rows' hints, also while they are off ("<type>: <hint>", one per line; "" none)
    int missing[6], hinted[6];  // the shown map with its dungeons: not found yet / of those, covered by a hint
    int legendRows;          // legend rows shown
    int legendIcons;         // of those, rows whose icon has loaded (own or fallback)
    std::string legendNoIcon;    // shown rows without a loaded icon (type labels, "" none)
    std::string legendFallback;  // shown rows showing the fallback quest circle (their own icon didn't load)
    std::string legendSources;   // per type with a loaded legend icon: "<label> <pkg/texture> <w>x<h>"
    std::string legendNoText, panelNoText;  // shown rows whose text field read back without their text (labels)
    int panelRows, panelIcons;   // hover panel rows shown / of those with a loaded icon
    float zoom;                  // DS2Fix's map zoom (1 = the game's, < 1 zoomed in)
    float badge, marker;         // map badge size drawn last frame / the game's quest marker size (map icon units)
    float iconFill;              // icon size on the map (fraction of the marker size, art without a square)
    double uiBadge;              // legend / panel badge diameter (movie units)
    std::string mapSources;      // map icon textures loaded ("pkg/texture, ...")
    int skipFloor, skipHidden, skipNoRoom;  // not drawn: other floor / room not revealed / room not on the map
    int rooms, roomsRevealed;    // rooms of the shown map (-1 not readable) / revealed
};
Stats Read();
void Reset();
// Loads every icon source (and the fallback circle) into hidden clips of the map screen and reads their size;
// TextureReport gives "pkg/texture W x H" (or NOT LOADED) lines once done (a few seconds, map screen open).
void ProbeTextures();
bool TextureReport(std::string& out);
// The drawn collectible nearest the view centre (shown map and floor, revealed room). False if none.
bool NearestSpot(float& x, float& y);
// The first dungeon group (with collectibles) on the shown map: its world position. False if none.
bool FirstGroup(float& x, float& y, std::string& name);
}  // namespace test
}  // namespace fixes::collectibles
