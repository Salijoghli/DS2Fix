#pragma once
// Smooth keyboard movement ([Movement] SmoothKeyboard; fixed turn speed smoothmove::kTurnDegPerSec). See keymove.cpp and smoothmove.h.

namespace fixes::keymove {
void Install();
void Reload();         // re-read settings (menu)
bool SmoothEnabled();  // [Movement] SmoothKeyboard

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
// Overrides [Movement] SmoothKeyboard until the next Reload() (which reads the ini again).
void SetSmoothForTest(bool on);
bool Hooked();      // the hook is in place
// The player's next `reads` keyboard move stick reads answer 0, 0 (no movement), whatever keys are down. The gear
// wheel uses it before a middle-click Soul Splitter split. Any thread. StillReadsLeft: reads not yet answered.
void HoldStill(int reads);
int StillReadsLeft();
}  // namespace fixes::keymove
