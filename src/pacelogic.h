#pragma once
// Frame limiter pacing (fixes/framelimiter.cpp; unit tested in tests/test_pace.cpp).
//
// Frame slots are absolute (QPC time of the next slot, one period apart), so a wake-up that comes a little late doesn't
// lower the average: the next slot is still one period after this one's target, not after the late wake-up.
//
// How the wait is done:
//   SleepSpin  Sleep(1) steps (the game sets timeBeginPeriod(1)) until 2 ms before the slot, then a busy spin. The
//              spin burns up to 2 ms of one core every frame (the 2026-12 heat report).
//   Timer      one wait on a high-resolution waitable timer (CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, Windows 10 1803+)
//              set for the slot (minus `spin`, if any), then a spin only for what is left (or when less than kMinTimer
//              is left: a timer wait that short would only wake late).
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace pacelogic {

enum class Method { SleepSpin, Timer };
enum class Kind { Done, Sleep1, Timer, Spin };
struct Step {
    Kind kind;
    int64_t until;  // Sleep1 / Timer: the time the wait is meant to end by (the wait-work callback's deadline)
};

// Ticks (QPC frequency `freq`) of the final spin for each method; `timerSpinUs` = the timer method's spin.
constexpr int64_t SpinTicks(Method m, int64_t freq, int64_t timerSpinUs) {
    return m == Method::SleepSpin ? freq * 2 / 1000 : freq * timerSpinUs / 1000000;
}
// Below this a timer wait isn't worth it (wake-up latency): spin.
constexpr int64_t MinTimerTicks(int64_t freq) { return freq * 50 / 1000000; }

// The next step of the wait for the slot `target`.
constexpr Step Next(int64_t now, int64_t target, Method m, int64_t spin, int64_t minTimer) {
    if (now >= target) return {Kind::Done, target};
    int64_t left = target - now;
    if (left <= spin) return {Kind::Spin, target};
    if (m == Method::SleepSpin) return {Kind::Sleep1, target - spin};
    if (left - spin < minTimer) return {Kind::Spin, target};
    return {Kind::Timer, target - spin};
}

// Timer method with wait work that polls (loading screens: a loader thread's request to the main thread waits until
// the main thread looks again): the timer wakes every `pollTicks` (0 = once, at `until`) so the work runs again.
constexpr int64_t TimerWake(int64_t now, int64_t until, int64_t pollTicks) {
    return pollTicks > 0 && now + pollTicks < until ? now + pollTicks : until;
}

// Relative due time for SetWaitableTimer (100 ns units, negative = relative), at least 1.
constexpr int64_t DueTime100ns(int64_t now, int64_t until, int64_t freq) {
    int64_t t = (until - now) * 10000000 / freq;
    return -(t > 0 ? t : 1);
}

// The frame slot schedule.
struct Schedule {
    int64_t next = 0;  // QPC time the next frame may start, 0 = none
    // Start of a frame's wait: the slot to wait for. First frame, cap just turned on, or a frame that ran more than a
    // period late (hitch, alt-tab, a slow frame): the schedule restarts now instead of running uncapped frames to catch
    // up. Up to one period late is still caught up, so small jitter doesn't lower the average.
    int64_t Begin(int64_t now, int64_t period) {
        if (next == 0 || now - next > period) next = now;
        return next;
    }
    void End(int64_t period) { next += period; }
    void Off() { next = 0; }
};

// Measurements of the wait (the CPU probe, cputest): per frame the time the wait ended, how late that was against the
// slot, the wait's wall time and the thread's CPU cycles in it.
struct Stats {
    uint64_t frames = 0;
    int64_t waitTicks = 0;
    uint64_t cycles = 0;
    int64_t lateSum = 0, lateMax = 0;
    // Intervals between consecutive wait ends (the frame pacing the player sees, as far as the limiter decides it).
    int64_t lastEnd = 0;
    uint64_t intervals = 0, longIntervals = 0;  // long: over 1.5 periods (the game itself was slower than the cap)
    double sum = 0, sumSq = 0;                  // of the intervals that weren't long, in ticks

    void Add(int64_t end, int64_t target, int64_t period, int64_t wait, uint64_t cyc) {
        ++frames;
        waitTicks += wait;
        cycles += cyc;
        int64_t late = end > target ? end - target : 0;
        lateSum += late;
        if (late > lateMax) lateMax = late;
        if (lastEnd) {
            int64_t d = end - lastEnd;
            ++intervals;
            if (period > 0 && d * 2 > period * 3) {
                ++longIntervals;
            } else {
                sum += static_cast<double>(d);
                sumSq += static_cast<double>(d) * static_cast<double>(d);
            }
        }
        lastEnd = end;
    }
    // Mean and standard deviation of the regular intervals, in ticks.
    double Mean() const {
        uint64_t n = intervals - longIntervals;
        return n ? sum / static_cast<double>(n) : 0;
    }
    double Sd() const {
        uint64_t n = intervals - longIntervals;
        if (n < 2) return 0;
        double m = Mean(), v = sumSq / static_cast<double>(n) - m * m;
        return v > 0 ? std::sqrt(v) : 0;
    }
    // A new window: counts back to 0, the interval chain kept.
    void Reset() {
        int64_t keep = lastEnd;
        *this = Stats{};
        lastEnd = keep;
    }
};

// Pause menu cap (always on; cputest's pauseab switches it for comparisons). In the pause menu the game still renders the whole
// (frozen) world every frame: the 2026-12-09 CPU probe measured the render thread at 45 % and the driver's thread at 48 %
// of a core there at 60 fps, as much as in gameplay. With the cap, the pause menu window (ui_core/pausemenu, not
// its sub-screens, not the radial menu, photo mode or the camera editor's freeze) is paced at kPauseMenuFps, unless the
// DS2Fix overlay (F2) is open on top. `cap` = the paused cap otherwise in use (0 = none).
constexpr double kPauseMenuFps = 30.0;
constexpr double PausedCap(double cap, bool on, bool pauseMenu, bool overlay) {
    if (!on || !pauseMenu || overlay) return cap;
    return cap > 0 && cap < kPauseMenuFps ? cap : kPauseMenuFps;
}

// A limiter phase of the CPU probe: "sleep" (Sleep(1) + 2 ms spin), "timer" (no spin) or "timer<N>" (an N us final
// spin, 0-2000). False for anything else.
struct Phase {
    Method method = Method::Timer;
    int spinUs = 0;
};
constexpr bool ParsePhase(const char* s, size_t n, Phase& out) {
    auto is = [&](const char* w, size_t len) {
        if (n < len) return false;
        for (size_t i = 0; i < len; ++i)
            if ((s[i] | 0x20) != w[i]) return false;
        return true;
    };
    if (n == 5 && is("sleep", 5)) return out = {Method::SleepSpin, 0}, true;
    if (!is("timer", 5)) return false;
    int us = 0;
    for (size_t i = 5; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9' || us > 2000) return false;
        us = us * 10 + (s[i] - '0');
    }
    if (us > 2000) return false;
    out = {Method::Timer, us};
    return true;
}

}  // namespace pacelogic
