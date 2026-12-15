#pragma once
// Live Fullscreen and VSync (Options > Video) - see displaymode.cpp.

namespace fixes::displaymode {
// InitHooks, after resolution::Install.
void Install();

// For the options screen's "restart required" note (resolution.cpp) and the probe.
struct State {
    bool fullscreenLive = false;  // Fullscreen changes apply live (hooks found, no failure this session)
    bool vsyncLive = false;       // VSync changes apply live
    int fullscreenApplied = 0;    // counts Fullscreen changes that took effect
    int vsyncApplied = 0;         // counts VSync changes that took effect (device reset with the new interval)
    int fullscreen = -1;          // the renderer's mode (1 fullscreen, 0 windowed, -1 unknown)
    int vsync = -1;               // the interval in effect: 1 v-sync (ONE), 0 none (IMMEDIATE), -1 unknown / other
    int vsyncWanted = -1;         // the renderer's VSync setting (what the next reset uses)
    bool busy = false;            // a change asked for and not applied yet
};
State GetState();

// While a probe's value is in effect, the options file keeps the value it had (-1 = nothing kept): the options
// writer (resolution.cpp) writes these instead.
void KeptToggles(int& fullscreen, int& vsync);

// Probe (game thread only): toggles like the options screen does - setDisplayFullscreen (the movie's call) and
// updateVSync (what its VSync toggle reaches), through DS2Fix's hooks. Never saved to the options file. False if
// the hook is missing or called off the game thread.
bool ProbeSetFullscreen(bool on);
bool ProbeSetVSync(bool on);

// Any thread: the game resets its device at the next game tick through its own lost-device path (as for a VSync
// change), at the size it has. For changes that need the screen targets made again ([Graphics] RenderScale). `why`
// goes into the log (a string literal).
void RequestDeviceReset(const char* why);
}  // namespace fixes::displaymode
