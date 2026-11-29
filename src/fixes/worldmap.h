#pragma once
#include <string>

namespace fixes::worldmap {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_mapquesttest
bool IsOpen();  // the full-screen world map is showing
// The full map's view center (world units), false if no full map was seen. Any thread (for tests).
bool ViewCenter(float& x, float& y);
// A click glide or a double-click fast travel is under way (for tests).
bool ClickMoving();
}
