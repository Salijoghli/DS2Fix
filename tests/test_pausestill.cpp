#include <doctest/doctest.h>

#include "pausestilllogic.h"

using namespace pausestill;

namespace {
// Runs `n` frames `step` ms apart from `t` with the same inputs; returns the last action.
Action Run(State& s, int n, int64_t& t, bool want = true, uint32_t w = 2560, uint32_t h = 1440, int64_t step = 33) {
    Action a = Action::Live;
    for (int i = 0; i < n; ++i, t += step) a = s.Frame(want, w, h, t);
    return a;
}
}  // namespace

TEST_CASE("pause still: live until the menu has settled, then one copy, then the copy") {
    State s;
    int64_t t = 1000;
    CHECK(s.Frame(true, 2560, 1440, t) == Action::Live);  // the menu just opened
    t += 33;
    // 600 ms at 30 fps: live all along (the darkening fades in)
    CHECK(Run(s, 17, t) == Action::Live);
    Action a = Run(s, 3, t);
    CHECK(a == Action::Capture);
    s.Captured(true, 2560, 1440);
    CHECK(Run(s, 100, t) == Action::Show);
}

TEST_CASE("pause still: the settle needs both the time and the frames") {
    State s;
    int64_t t = 0;
    // one slow frame of 2 s: time is over but too few frames
    CHECK(s.Frame(true, 1920, 1080, t) == Action::Live);
    t += 2000;
    CHECK(s.Frame(true, 1920, 1080, t) == Action::Live);
    for (int i = 0; i < kSettleFrames - 2; ++i) CHECK(s.Frame(true, 1920, 1080, t += 1) == Action::Live);
    CHECK(s.Frame(true, 1920, 1080, t += 1) == Action::Capture);
    // fast frames: enough frames, not enough time
    State f;
    int64_t u = 0;
    for (int i = 0; i < 30; ++i) CHECK(f.Frame(true, 1920, 1080, u += 5) == Action::Live);
}

TEST_CASE("pause still: anything else in front goes live at once and drops the copy") {
    State s;
    int64_t t = 0;
    Run(s, 40, t);
    s.Captured(true, 2560, 1440);
    CHECK(s.Frame(true, 2560, 1440, t += 33) == Action::Show);
    // Options (or F2, photo mode, a load): live, and back in the pause menu a new settle and a new copy
    CHECK(s.Frame(false, 2560, 1440, t += 33) == Action::Live);
    CHECK_FALSE(s.have);
    CHECK(s.Frame(true, 2560, 1440, t += 33) == Action::Live);
    CHECK(Run(s, 40, t) == Action::Capture);
}

TEST_CASE("pause still: a new back buffer size (resolution change) takes a new copy") {
    State s;
    int64_t t = 0;
    Run(s, 40, t);
    s.Captured(true, 2560, 1440);
    CHECK(s.Frame(true, 2560, 1440, t += 33) == Action::Show);
    CHECK(s.Frame(true, 1920, 1080, t += 33) == Action::Live);
    CHECK(Run(s, 40, t, true, 1920, 1080) == Action::Capture);
    s.Captured(true, 1920, 1080);
    CHECK(s.Frame(true, 1920, 1080, t += 33) == Action::Show);
}

TEST_CASE("pause still: a failed copy waits another settle period; a drop (device reset) too") {
    State s;
    int64_t t = 0;
    CHECK(Run(s, 40, t) == Action::Capture);
    s.Captured(false, 2560, 1440);
    CHECK(s.Frame(true, 2560, 1440, t += 33) == Action::Live);
    CHECK(Run(s, 40, t) == Action::Capture);
    s.Captured(true, 2560, 1440);
    CHECK(s.Frame(true, 2560, 1440, t += 33) == Action::Show);
    s.Drop();
    CHECK(s.Frame(true, 2560, 1440, t += 33) == Action::Live);
}
