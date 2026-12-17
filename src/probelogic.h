#pragma once
// Small decisions shared by the in-game probes (src/*test.cpp). Pure, unit tested (tests/test_probes.cpp).
#include <cstdlib>
#include <string>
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

// A probe's "delay=<s>" (its start in a session with several probes). One range for every probe: tools/regress.py reads
// kMaxDelay here and refuses a plan beyond it. Out of range or not a number is Bad, never a default: 2026-12-17 a
// planned delay=670 was over one probe's own limit of 600, so it ran at 3 s, on top of the others.
constexpr int kMaxDelay = 3600;
enum class DelayRead { None, Ok, Bad };
inline DelayRead ReadDelay(std::string_view text, double& delay) {
    constexpr std::string_view kKey = "delay=";
    for (size_t at = text.find(kKey); at != std::string_view::npos; at = text.find(kKey, at + 1)) {
        if (at > 0 && Lower(text[at - 1]) >= 'a' && Lower(text[at - 1]) <= 'z') continue;  // another option's tail
        const std::string value(text.substr(at + kKey.size(), 32));
        char* end = nullptr;
        const double v = std::strtod(value.c_str(), &end);
        if (end == value.c_str() || !(v >= 0 && v <= kMaxDelay)) return DelayRead::Bad;
        delay = v;
        return DelayRead::Ok;
    }
    return DelayRead::None;
}

}  // namespace probelogic
