#pragma once
#include <cstdint>
#include <string>

namespace fixes::lightfade {
void Install();
void Reload();  // re-read settings (menu)
// For the graphics self-test: whether the fix is on, and cumulative counts of light submissions seen and of those the
// game itself faded (before the fix kept them at full brightness).
struct TestState {
    bool hooked, enabled;
    uint32_t submissions, faded;
    float lowest;  // lowest factor the game faded a light to, since startup (1 = never faded)
};
TestState GetTestState();
// Graphics self-test only: with stable lights off, every light submission gets the factor 0, as if the game had
// faded all of them, so the test can see that the switch reaches the light colour in any scene (the fades the game
// itself does may hit nothing in view). With stable lights on, lights stay at full brightness as always.
void SetTestFadeAll(bool on);
// Test only (dev lightwatch): lights whose brightness factor jumped from one frame to the next since the last restart.
std::string TestWatch(bool restart);
}
