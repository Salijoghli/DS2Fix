#pragma once
// Still picture behind the pause menu (fixes/pausestill.cpp; unit tested in tests/test_pausestill.cpp).
//
// The pause menu draws the whole frozen world every frame (renderer vfunc 0x98, the view render: scene, lights, post
// chain). With the switch on, once the pause menu has been open for kSettleMs (and at least kSettleFrames frames) the
// next view render's picture is copied (Capture), and from then on the view render is skipped and the copy drawn into the same target instead
// (Show), until the pause menu closes, a sub-screen or another window opens, the F2 menu opens, the back buffer
// changes size or the device is reset (then live frames again, and a new copy after the settle time).
#include <cstdint>

namespace pausestill {

enum class Action { Live, Capture, Show };

// The menu's own darkening / any fade of the world picture runs while the menu opens: the copy is taken only after the
// pause menu has been in front this long, and this many frames.
constexpr int64_t kSettleMs = 600;
constexpr int kSettleFrames = 6;

struct State {
    int settle = 0;      // live frames seen in the pause menu since it (re)opened or the copy was dropped
    int64_t since = 0;   // when those started (ms)
    bool have = false;   // a copy matching the current target exists
    uint32_t w = 0, h = 0;  // the copy's size

    // Decides the frame's action. `want`: switch on and the pause menu itself in front (no sub-screen, no F2, no load);
    // bw / bh: the back buffer size now; nowMs: a millisecond clock.
    Action Frame(bool want, uint32_t bw, uint32_t bh, int64_t nowMs) {
        if (!want) {
            Drop();
            return Action::Live;
        }
        if (have && (bw != w || bh != h)) Drop();
        if (have) return Action::Show;
        if (settle++ == 0) since = nowMs;
        if (settle > kSettleFrames && nowMs - since >= kSettleMs) return Action::Capture;
        return Action::Live;
    }
    // After a Capture: whether the copy worked, and the size it was taken at.
    void Captured(bool ok, uint32_t bw, uint32_t bh) {
        if (ok) {
            have = true;
            w = bw, h = bh;
        } else {
            settle = 0;  // try again after another settle period
        }
    }
    // Device reset, the target changed, a Show that failed, or the pause menu closed.
    void Drop() {
        have = false;
        settle = 0;
        w = h = 0;
    }
};

}  // namespace pausestill
