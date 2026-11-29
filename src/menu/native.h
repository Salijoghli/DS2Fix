#pragma once
// "Mod Settings" and "Restart from checkpoint" entries in the game's own pause menu, "Mod Settings" in the title menu
// (see docs/native-mod-menu.md).

#include <string>

namespace menu::native {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_pausetest
}
