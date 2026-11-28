#pragma once
#include <string>

namespace fixes::menuscroll {
// Mouse wheel scrolls lists and scroll bars in the game's menus. gameDir: for the test flag file.
void Install(const std::wstring& gameDir);
}
