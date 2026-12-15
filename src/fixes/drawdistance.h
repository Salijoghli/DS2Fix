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
// The CPU probe's A/B: a multiplier used instead of the setting while > 0 (0 = the setting again). Any thread.
void SetTestScale(float scale);
float TestScale();

// Photo mode: characters (SkinMeshVisual) don't fade out near the camera while on (their NearFadeStartDistance is
// read as 0; the far fade stays). Any thread.
void SetCharacterNearFadeOff(bool off);
struct NearFadeState {
    bool hooked = false;
    uint32_t suppressed = 0;  // character draws whose near fade was skipped (counts up)
    float maxStart = 0;       // the largest NearFadeStartDistance skipped since SetCharacterNearFadeOff(true)
};
NearFadeState GetNearFadeState();
}
