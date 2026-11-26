#pragma once

// Map waypoint: one red marker the player places on the world map (see worldmap.cpp for the right click). It is
// drawn by the game's own map icon code on the full map and on the minimap (clamped to the minimap's edge when
// it's out of range, so it points the way).
namespace fixes::waypoint {
void Install();
void Reload();  // re-read [Waypoint] Color (menu)
// The waypoint belongs to one map object (the game's DSMapManager, shared by full map and minimap); a different
// map object (new area) clears it. Game thread.
void Set(void* map, float x, float y);
void Clear();
bool Get(void*& map, float& x, float& y);
}  // namespace fixes::waypoint
