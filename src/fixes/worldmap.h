#pragma once
#include <string>

namespace fixes::worldmap {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_mapquesttest
bool IsOpen();  // the full-screen world map is showing
}
