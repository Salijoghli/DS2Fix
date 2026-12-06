#pragma once
#include <string>

namespace fixes::worldmap {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_mapquesttest
bool IsOpen();  // the full-screen world map is showing
// The full map's view center (world units), false if no full map was seen. Any thread (for tests).
bool ViewCenter(float& x, float& y);
// A click glide or a double-click fast travel is under way (for tests).
bool ClickMoving();
// The map screen movie (ChronicleMenu_Quest root), null when none is open. Game thread.
void* MapMovie();
// The map object (DSMapManager, shared by the full map and the minimap) last seen rendering, null before any map
// was drawn. Any thread (read it under SEH).
void* MapObject();
// The full map's visible world rect last frame (min x, min y, max x, max y; y up on screen), false if none.
bool ViewRect(float out[4]);
// World units per map icon unit on the full map last frame (how big the game's quad drawer makes an icon there, see
// mapiconlogic.h), 0 if no full map was seen. Any thread.
float IconUnitWorld();
// The game's values for the full map last frame: MapParams ViewWidth (world units across at the map's own scale,
// without any zoom), IconScreenSizeScale and the viewport width in pixels. False if no full map was seen. Any thread.
bool GameIconParams(float& refViewWidth, float& iconScale, float& viewportW);
// Glides the view center to world (x, y) as a click on the map does (for tests).
void GlideTo(float x, float y);
// DS2Fix's zoom: the factor on the width of the world the full map shows (1 = the game's, below 1 zoomed in, 0.25 ..
// 6). Any thread. SetZoom (for tests) clamps to that range.
float Zoom();
void SetZoom(float scale);
}
