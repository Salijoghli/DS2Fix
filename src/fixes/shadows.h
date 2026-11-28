#pragma once
#include <cstdint>

namespace fixes::shadows {
// Idempotent; called from the hook thread and from the D3D9 CreateDevice hook (whichever runs first), so the hook
// is in place before the renderer creates its shadow maps.
void Install();
// For the graphics self-test: the configured size (0 = game), and what the renderer last computed and used.
struct TestState {
    bool hooked;
    int configured;
    int timesComputed;   // shadow map setups seen (renderer start, Shadow quality changes)
    int gameSize, usedSize, maxTexture;
};
TestState GetTestState();

// The sun as the renderer last set it up (graphics self-test): the two angles the game builds the sun's rotation from,
// and the rotation rows the sun shadow cascades were fitted with (world space). A sun fixed in the world keeps these
// constant while the camera orbits.
struct SunState {
    bool hooked;
    uint32_t setups, fits;  // counts (any thread reads)
    float angle1, angle2;   // sun data +0x1C, +0x20
    float rows[3][3];       // cascade light rows (x, y, z each)
};
SunState GetSunState();
}
