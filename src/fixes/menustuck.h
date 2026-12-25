#pragma once
// Invisible menu holding the input (vanilla #18, "can't move after opening two menus at once"). See menustuck.cpp.
#include <cstddef>

namespace fixes::menustuck {
void Install();  // after gamestate and hud (window names, draw listener)


struct Info {
    unsigned closes = 0;   // hidden menus closed so far (onExit or popWindow)
    const char* lastWay = "";  // how the last one was closed: "onExit" (its own exit) or "popWindow"
    bool hidden = false;   // the active window is a menu that draws nothing while the HUD shows (as of the last frame)
    double hiddenFor = 0;  // ... for this long
    bool simulated = false;
    int movies = 0;         // the active menu window's movie controls (0 = none or no menu active)
    bool drawn = false;     // one of them drew in the last 0.3 s (real draws, not the probe's simulation)
    bool hudShown = false;  // the gameplay HUD's movie drew in the last 0.3 s
};
Info Now();  // game thread
// Game thread: one line with the window state (active, under it, overlay, paused, the active window's movies and when
// each drew last, the HUD) for probes and the log.
void Describe(char* out, size_t cap);
// Probe only (game thread): the active menu window counts as drawing nothing and the HUD as shown, so the fix can be
// seen closing it (the real case needs the two-menu race).
void TestSimulateHidden(bool on);
void SetTestEnabled(bool on);  // dev sw=menustuck: off = a hidden menu stays (the game's way)
}  // namespace fixes::menustuck
