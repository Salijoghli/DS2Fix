#pragma once
#include <string>

// Collectibles on the world map: Book of the Dead pages, Lost Relics, Stonebites, gnome statues, chests and Boatman
// coins (table generated from the levels by tools/collectibles.py, collectibles_list.h). On the map of the area they
// are in they show as icons at their place (the items' own inventory icons; chests the game's chest map icon);
// a dungeon's are grouped on its overworld map: with the selection on the dungeon (or the pointer over it) a panel
// under the location name lists them per type, found / total. Found ones are dimmed or hidden ([Collectibles]
// Collected), read live from the save values the pickups' own scripts set. Legend rows bottom left.
namespace fixes::collectibles {
void Install();  // after waypoint and worldmap
void Reload();   // re-read [Collectibles] (menu)

// ---- For the in-game check (collecttest.cpp). Game thread.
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
    int legendRows;          // legend rows shown
    int legendIcons;         // of those, rows whose icon has loaded (own or fallback)
    std::string legendNoIcon;    // shown rows without a loaded icon (type labels, "" none)
    std::string legendFallback;  // shown rows showing the fallback quest circle (their own icon didn't load)
};
Stats Read();
void Reset();
// The first dungeon group (with collectibles) on the shown map: its world position. False if none.
bool FirstGroup(float& x, float& y, std::string& name);
}  // namespace test
}  // namespace fixes::collectibles
