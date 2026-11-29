#pragma once
// Smooth keyboard movement ([Movement] SmoothKeyboard, TurnSpeed). See keymove.cpp and smoothmove.h.

namespace fixes::keymove {
void Install();
void Reload();         // re-read settings (menu)
bool SmoothEnabled();  // [Movement] SmoothKeyboard (the menu greys out the turn speed while off)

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
// Overrides [Movement] SmoothKeyboard until the next Reload() (which reads the ini again). The turn speed stays.
void SetSmoothForTest(bool on);
float TurnSpeed();  // degrees per second
bool Hooked();      // the hook is in place
}  // namespace fixes::keymove
