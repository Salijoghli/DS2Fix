#pragma once
// Smooth keyboard movement (always on; fixed turn speed smoothmove::kTurnDegPerSec). See keymove.cpp and smoothmove.h.

namespace fixes::keymove {
void Install();
void Reload();         // re-read settings (menu)
bool SmoothEnabled();  // on unless a probe switched it off

// Keyboard movement check only (movetest.cpp). One read of the player's keyboard movement stick, on the game
// thread: the game's value (keys) and what was sent on (eased or not), in the game's stick axes (x = right - left,
// y = back - forward), with the time (timing::Seconds) and whether easing was on for it.
struct Sample {
    double t;
    float keyX, keyY;
    float sentX, sentY;
    bool smoothing;
};
// Called for every read of the player's keyboard movement while set (nullptr: off). Game thread.
void SetRecorder(void (*fn)(const Sample&));
// Probes only: switches smoothing until the next Reload() (which turns it back on).
void SetSmoothForTest(bool on);
bool Hooked();      // the hook is in place
// The player's next `reads` keyboard move stick reads answer 0, 0 (no movement), whatever keys are down. The gear
// wheel uses it before a middle-click Soul Splitter split. Any thread. StillReadsLeft: reads not yet answered.
void HoldStill(int reads);
// A filter on the player's keyboard move stick (game axes: x = right - left, y = back - forward), run on every player
// read before smoothing (accessinput: auto-run). nullptr: none. Game thread.
void SetStickFilter(void (*fn)(float& x, float& y));
int StillReadsLeft();
}  // namespace fixes::keymove
