#pragma once
#include <string>
#include <vector>

#include "navprompts.h"

namespace fixes::navbar {
// Mouse clicks on the menus' bottom navigation-bar prompts ("Space Accept", "Esc Back", ...) send that prompt's key.
// gameDir: for the test flag file (DS2Fix_navbartest). After keybinds (reads its input map).
void Install(const std::wstring& gameDir);
// The pointer is on a clickable prompt (as of the last bar draw), or the left button went down on one and is still
// held. Any thread. The world map leaves such presses to the prompt (no pan / glide / select / waypoint).
bool PointerOnPrompt();

// Prompts DS2Fix shows in place of the game's (the weapon name editor's Accept / Cancel). The bar's own prompt clips
// (same glyphs, font and layout); the game's prompts are hidden meanwhile and come back as the game last set them.
struct Prompt {
    std::string slot;             // the bar's prompt name (navprompts::kNames), e.g. "accept"
    std::string label;            // text or a $UI... localization key
    const char* glyph = nullptr;  // nullptr: the slot's own glyph; "": none; else the glyph of that prompt name
    int vk = 0;                   // the key a click on it sends (0: not clickable)
    // Not both empty: a picture of DS2Fix's own instead of `glyph`: the game's blank key with this text on it, with controller
    // prompts this picture of the game's pad packages (e.g. "ui_Button_R3"). The one for the device in use empty: none.
    std::string key;
    const char* pad = "";
    bool dim = false;             // a fainter label (a choice that isn't the one in use)
    bool Own() const { return !key.empty() || *pad; }
};
// Game thread. Every bar drawn from now on shows only these prompts (in the bar's left-to-right order).
void SetPrompts(const std::vector<Prompt>& prompts);
// Game thread. The game's own prompts come back at the bar's next draw.
void ClearPrompts();
bool ShowingPrompts();
// Game thread. One prompt of DS2Fix's beside the game's own, on the right: the right stick click's picture on a controller, a key
// picture with `key` on it otherwise; a click on it sends `vk`. An empty label takes it away. Bars of a popup are left alone.
void SetExtra(const std::string& label, const char* key, int vk);
// Takes that prompt away if it is the one with this label (another feature's stays).
void ClearExtra(const std::string& label);
// The prompts of the bar drawn last, as the "NavBar: prompts in" log line lists them; and the game's prompts of the
// first bar SetPrompts took (the same format), "" if none.
std::string PromptsShown();
std::string PromptsBefore();
// A shown prompt's stage rectangle and the pointer, as of the last bar draw (game thread; for probes).
bool PromptGeometry(const char* slot, navprompts::Rect& rect, double& px, double& py);
}  // namespace fixes::navbar
