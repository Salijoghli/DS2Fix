#pragma once
#include <string>

namespace fixes::navbar {
// Mouse clicks on the menus' bottom navigation-bar prompts ("Space Accept", "Esc Back", ...) send that prompt's key.
// gameDir: for the test flag file (DS2Fix_navbartest). After keybinds (reads its input map).
void Install(const std::wstring& gameDir);
}  // namespace fixes::navbar
