#pragma once
// Menu-close transition handshake (known bugs #17 / #33, "freeze / white overlay after leaving a menu" at high FPS).
// See transition.cpp and transitionlogic.h. F2 Dev > Testing "Menus: hold the transition call" (off until checked).
#include <string>

namespace fixes::transition {
void Install(const std::wstring& gameDir);  // after gamestate and hud (needs gfx); flag file DS2Fix_transtest = trace
bool Enabled();
void SetEnabled(bool on);
// Counts this session: handshake calls seen, found the function missing (lost without the hold), held and given
// later, transition windows still up after 5 s.
struct Counts {
    int calls = 0, missing = 0, held = 0, stuck = 0;
};
Counts Stats();
}  // namespace fixes::transition
