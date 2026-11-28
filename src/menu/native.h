#pragma once
// "Mod Settings" entry in the game's own pause menu (see docs/native-mod-menu.md).

#include <string>

namespace menu::native {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_pausetest
}
