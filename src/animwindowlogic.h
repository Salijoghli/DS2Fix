#pragma once
// Move windows stepped over in one frame (fixes/animwindow.cpp; docs/development.md "Deathgrip swing points at low
// frame rates", eighth pass). Pure logic, unit tested (tests/test_animwindow.cpp).
//
// The game's state transitions can carry an input window (CharTransitionDesc InputWindowID): times in the state's
// animation, in 30 fps frames: the transition frame +0x20, the window start +0x24 / end +0x2C and the fire frame +0x30.
// The conditional update (0x14035F864) evaluates the condition until it is true inside [start, end] ("seen"); from then
// on it counts as true while the animation time is at most the fire frame, and the transition is taken (0x14035FB70)
// in a frame whose time is at least the transition frame. So a seen transition fires only in a frame whose time falls
// in [transition, fire]; the game samples it once per frame. The Deathgrip ceiling hook's release into the swing jump
// (`Traversal BeamNub Grab Ceiling` -> `CeilingJump`) is seen at once (window 0..15) and fires in [13, 15] =
// 0.433-0.5 s: a frame longer than 0.067 s that starts before 0.433 s and ends after 0.5 s steps over it (a steady 12
// fps, or any spike of 100 ms or more there; the engine clamps dt to 0.1 s), and Death hangs on the hook for the rest
// of the 2.3 s animation, then pushes off backwards and falls (measured 2026-12-11: 4 of 21 hook grabs at 20-40 fps
// with spikes, 0 of 33 at a steady 20-60, 2 of 3 at a steady 12).
//
// Step remembers each conditional's animation time from the previous frame. When the condition is true (seen), the
// previous frame's time was before the range [lo, hi] (transition frame .. fire frame) and this frame's is after it,
// the range was stepped over inside this frame: Step says so, and the caller lets the game see the time at `hi` (as a
// frame landing on the fire frame would have). Nothing changes when the previous sample is missing, older than one
// frame, or later than now (a new animation started), so a transition the game samples normally behaves as before.
#include <cstddef>
#include <cstdint>

namespace animwindow {

struct Entry {
    const void* key = nullptr;
    uint64_t curFrame = 0, prevFrame = 0;  // 0 = none
    float curT = 0, prevT = 0;
};

constexpr size_t kEntries = 32;

struct Cache {
    Entry e[kEntries];

    Entry& Find(const void* key) {
        Entry* oldest = &e[0];
        for (auto& x : e) {
            if (x.key == key) return x;
            if (x.curFrame < oldest->curFrame) oldest = &x;
        }
        *oldest = Entry{};
        oldest->key = key;
        return *oldest;
    }

    // One sample of a conditional (key) at animation time t in game frame `frame` (>= 1), with its firing range
    // [lo, hi] in seconds. check: the conditional is seen (else the sample is only recorded). True = the range was
    // stepped over inside this frame.
    bool Step(const void* key, float t, uint64_t frame, float lo, float hi, bool check) {
        Entry& x = Find(key);
        if (x.curFrame != frame) {
            x.prevFrame = x.curFrame;
            x.prevT = x.curT;
            x.curFrame = frame;
        }
        x.curT = t;
        if (!check || !(lo <= hi) || !x.prevFrame || x.prevFrame + 1 != frame) return false;
        return x.prevT < lo && t > hi && x.prevT <= t;
    }
};
}  // namespace animwindow
