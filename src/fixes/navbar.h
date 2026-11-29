#pragma once
#include <string>

namespace fixes::navbar {
// Mouse clicks on the menus' bottom navigation-bar prompts ("Space Accept", "Esc Back", ...) send that prompt's key.
// gameDir: for the test flag file (DS2Fix_navbartest). After keybinds (reads its input map).
void Install(const std::wstring& gameDir);
// The pointer is on a clickable prompt (as of the last bar draw), or the left button went down on one and is still
// held. Any thread. The world map leaves such presses to the prompt (no pan / glide / select / waypoint).
bool PointerOnPrompt();
}  // namespace fixes::navbar
