#pragma once
// Small decisions shared by the in-game probes (src/*test.cpp). Pure, unit tested (tests/test_probes.cpp).
#include <string_view>

namespace probelogic {

// World / level / object names as the probes compare them: without case. The game is not consistent about it:
// devtools::Where reports "world" where worlds.bin writes "World" (run35: shoptest never found Vulgrim), and the DLC's
// world is "DLC2_World" in the level data and "dlc2_world" in the save.
inline char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
inline bool SameName(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (Lower(a[i]) != Lower(b[i])) return false;
    return true;
}
inline bool HasName(std::string_view text, std::string_view part) {
    if (part.empty()) return true;
    for (size_t i = 0; i + part.size() <= text.size(); ++i)
        if (SameName(text.substr(i, part.size()), part)) return true;
    return false;
}

// The key that opens the game's menu with the character tabs (inventory, skills, map, ...): the key bound to the
// Chronicle menu command (0x10, "O" by default). Never the one of command 0x11: on PC that key ("I") opens the PAUSE
// menu (run35: menustucktest pressed I and left the game paused). `bound`: the input map's key (0 = unknown);
// mouse buttons don't count. kVkI / kVkO / kVkEscape are the Windows virtual keys.
constexpr int kVkI = 'I', kVkO = 'O', kVkEscape = 0x1B;
inline int MenuKey(int bound, bool boundIsMouse) {
    if (!bound || boundIsMouse || bound == kVkEscape) return kVkO;
    return bound;
}

// A push ball the ball probe may take: the one it was told (`want`: part of its name, any case; empty = any), not on
// one of its puzzle's plates (a solved puzzle: the fix never moves it, and moving it would undo the player's work),
// with the rule the probe checks (stuck rule asked: the ball must have one).
inline bool BallUsable(std::string_view name, std::string_view want, bool onPlate, bool wantStuck, int stuckRule) {
    if (!HasName(name, want)) return false;
    if (onPlate) return false;
    return !wantStuck || stuckRule != 0;
}

}  // namespace probelogic
