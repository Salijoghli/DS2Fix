#pragma once
#include <cstdint>

namespace fixes::blackbars {
// [Camera] NoLockOnBars / NoCutsceneBars: keeps the game from drawing its black bars when locked on / in cutscenes.
void Install();
void Reload();  // re-read settings (menus)

// For the probe (src/barstest.cpp). Kind index: 0 cinematic (cutscenes), 1 lock-on.
namespace test {
struct Bars {
    bool on = false;                     // the camera's flag for this set
    float amount = 0, size = 0, height = 0;  // slid in 0..1, the set's size, bar height (px) the last draw kept
    uint32_t drawn = 0, hidden = 0;      // draw calls with the bars slid in: drawn by the game / kept from it
};
struct State {
    bool hooked = false;
    uintptr_t camera = 0;  // the camera the last bar draw ran for (0 = none seen)
    uint64_t draws = 0;    // overlay draws seen (both sets count as one)
    int w = 0, h = 0;      // its viewport
    Bars bars[2];
};
// Game thread (reads the camera under SEH). False when no draw was seen yet or the camera can't be read.
bool Get(State& out);
// -1 = the settings decide (default), 0 = the game draws both sets, 1 = both are hidden. Not saved.
void SetOverride(int mode);
// Sets / clears the camera's flag for a set, as the game's scenes and lock-on camera do (game thread). False without a
// camera.
bool SetFlag(int kind, bool on);
}  // namespace test
}  // namespace fixes::blackbars
