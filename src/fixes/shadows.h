#pragma once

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
}
