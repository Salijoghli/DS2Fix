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
// GetTickCount64 of the last time the game drew the full map's icons with map data for the view (0 = never): a full
// map open without it shows no map (worldmap.cpp logs it). Any thread.
unsigned long long LastFullIconPass();
// The chosen colour: its index (changes when the setting does) and the tint multiplied onto the gold quest marker.
int TintIndex();
void TintRgb(float rgb[3]);

// ---- Map icons for other modules (collectibles.cpp), drawn by the game's own map icon code like the waypoint.
// Called on the full map (not the minimap) right after the game drew its icons, with the map object (DSMapManager),
// the floor shown and the frame time. Draw with DrawIcon from there.
using IconPassListener = void (*)(void* map, int level, float dt);
void AddIconPassListener(IconPassListener fn);
// A MapTileIcon showing `texture` from texture package `package` (e.g. "ui_icons_small", "ui_hudicon_gem"), `size`
// pixels square; one reference is kept for the session. Null if it couldn't be created. IconLoaded: its texture
// loaded (a quad needs it).
void* CreateIcon(const char* package, const char* texture, float size);
bool IconLoaded(void* icon);
// Draws `icon` at world (x, y) on floor `level`, colour rgba (multiplies the texture), `size` in the game's map icon
// units (the quest markers are 48; the quad drawer scales them to the screen like the game's own markers; 0 keeps
// the size it was created with). Only from a listener.
bool DrawIcon(void* icon, void* map, float x, float y, int level, const float rgba[4], float dt, float size = 0);
// The game's quest marker size in map icon units (MapTileIcon default).
constexpr float kMarkerSize = 48.0f;
}  // namespace fixes::waypoint
