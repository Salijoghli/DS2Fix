#pragma once
#include <cstdint>

namespace fixes::drawdistance {
void Install();
void Reload();  // re-read settings (menu)
// For the graphics self-test: the multiplier, the fade modifier value the engine reads now (through its own pointer)
// and the game's own value, and cumulative hook counts.
struct TestState {
    float scale;
    bool fadeHooked;
    float fadeSeen, fadeBase;  // fadeSeen = what the engine's FadeDistanceModifier pointer points at
    bool cullHooked, lodHooked;
    uint32_t cullHits, lodHits;
};
TestState GetTestState();
}
