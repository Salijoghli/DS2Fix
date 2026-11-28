#pragma once
#include <cstdint>

namespace fixes::lightfade {
void Install();
void Reload();  // re-read settings (menu)
// For the graphics self-test: whether the fix is on, and cumulative counts of light submissions seen and of those the
// game itself faded (before the fix kept them at full brightness).
struct TestState {
    bool hooked, enabled;
    uint32_t submissions, faded;
};
TestState GetTestState();
}
