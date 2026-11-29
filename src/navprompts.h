#pragma once
// The bottom navigation bar of the menus (SH_NavigationBar movie): its prompt names, the clip each prompt lives in
// and the key a click on it sends. Pure, so it is unit tested (tests/test_navprompts.cpp) without a game.
//
// The bar (com.darksiders.components.NavigationBar, _root.m_NavBar) knows these prompt names, in the order it lays
// them out left to right (m_ButtonOrderArray). SetNavigationButton attaches one NavigationButton clip per prompt the
// menu turns on, named "m_" + the name with its first letter upper case and the rest lower case + "Button"
// (accept -> m_AcceptButton, dpad13 -> m_Dpad13Button), and hides the ones it turns off (_visible).
//
// The key glyph in front of a label is a picture the game swaps in per platform (PlatformButtonReplacement in
// scripts.obsp): accept = UI_ACCEPT, cancel = UI_CANCEL, context1 = UI_CONTEXT1, context2 = UI_CONTEXT2 (fixed menu
// keys on PC: Space, Esc, Enter, Tab), start = GAMEPLAY_CHRONICLEMENU, select = GAMEPLAY_CHARACTERMENU and l3 =
// GAMEPLAY_WATCHER (player-bindable: the key comes from the game's input map). The others (special1/2, the sticks,
// r3, dpad13) have no keyboard key on PC (dpad13 is hidden there); a click on them does nothing.

#include <windows.h>
#include <string>
#include <string_view>

namespace navprompts {

constexpr const char* kNames[] = {"accept",   "cancel",   "start",      "select",     "special1", "special2", "leftstick",
                                  "context1", "context2", "rightstick", "dpad13",     "l3",       "r3"};
constexpr int kCount = sizeof(kNames) / sizeof(kNames[0]);

// GameplayCommandId values (table at 0x1402685F8) of the bindable prompts.
constexpr int kCmdWatcher = 0x0F, kCmdChronicleMenu = 0x10, kCmdCharacterMenu = 0x11;

// "context2" -> "m_Context2Button" (NavigationBar.SetNavigationButton's naming).
inline std::string ClipName(std::string_view name) {
    std::string s = "m_";
    for (size_t i = 0; i < name.size(); ++i) {
        char c = name[i];
        if (c >= 'a' && c <= 'z' && i == 0) c = static_cast<char>(c - 'a' + 'A');
        else if (c >= 'A' && c <= 'Z' && i > 0) c = static_cast<char>(c - 'A' + 'a');
        s += c;
    }
    return s + "Button";
}

// Game command whose key a bindable prompt shows, 0 for the fixed menu keys and prompts without a key.
inline int PromptCommand(std::string_view name) {
    if (name == "start") return kCmdChronicleMenu;
    if (name == "select") return kCmdCharacterMenu;
    if (name == "l3") return kCmdWatcher;
    return 0;
}

inline bool IsMouseVk(int vk) {
    return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2;
}

// Virtual key a click on the prompt sends, 0 if none. boundKey = the key bound to PromptCommand(name) (0 if unknown);
// a mouse button there counts as none (a click can't be sent as a key press).
inline int PromptKey(std::string_view name, int boundKey) {
    if (name == "accept") return VK_SPACE;
    if (name == "cancel") return VK_ESCAPE;
    if (name == "context1") return VK_RETURN;
    if (name == "context2") return VK_TAB;
    if (PromptCommand(name) == 0 || boundKey <= 0 || boundKey > 0xFE || IsMouseVk(boundKey)) return 0;
    return boundKey;
}

// Index of a prompt name in kNames (case-insensitive), -1 if unknown.
inline int IndexOf(std::string_view name) {
    for (int i = 0; i < kCount; ++i) {
        std::string_view k = kNames[i];
        if (k.size() != name.size()) continue;
        bool same = true;
        for (size_t j = 0; j < k.size() && same; ++j) {
            char c = name[j];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            same = c == k[j];
        }
        if (same) return i;
    }
    return -1;
}

// A stage-coordinate rectangle (getBounds(_root)).
struct Rect {
    double xMin = 0, yMin = 0, xMax = 0, yMax = 0;
    bool Valid() const { return xMax > xMin && yMax > yMin && xMax - xMin < 4000 && yMax - yMin < 4000; }
    bool Contains(double x, double y, double margin) const {
        return Valid() && x >= xMin - margin && x <= xMax + margin && y >= yMin - margin && y <= yMax + margin;
    }
    double CenterX() const { return (xMin + xMax) / 2; }
    double CenterY() const { return (yMin + yMax) / 2; }
};

// The prompt under the pointer: the first visible prompt whose rectangle holds it, -1 if none. The prompts sit side
// by side, so the margin is split between neighbours: with margin m a point in the gap between two prompts goes to
// the nearer one.
inline int HitPrompt(const Rect* rects, const bool* visible, int count, double x, double y, double margin) {
    int best = -1;
    double bestDist = 1e9;
    for (int i = 0; i < count; ++i) {
        if (!visible[i] || !rects[i].Contains(x, y, margin)) continue;
        const Rect& r = rects[i];
        double dx = x < r.xMin ? r.xMin - x : x > r.xMax ? x - r.xMax : 0;
        double dy = y < r.yMin ? r.yMin - y : y > r.yMax ? y - r.yMax : 0;
        double d = dx + dy;
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

}  // namespace navprompts
