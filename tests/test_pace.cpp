#include <doctest/doctest.h>

#include <cstring>

#include "pacelogic.h"

using namespace pacelogic;

namespace {
constexpr int64_t kFreq = 10000000;  // QPC at 10 MHz (Windows 10+)
constexpr int64_t Ms(double ms) { return static_cast<int64_t>(ms * kFreq / 1000); }
constexpr int64_t kSpinOld = SpinTicks(Method::SleepSpin, kFreq, 0);
constexpr int64_t kMinTimer = MinTimerTicks(kFreq);
}  // namespace

TEST_CASE("Pace: the old wait sleeps in 1 ms steps until 2 ms before the slot, then spins") {
    CHECK(kSpinOld == Ms(2));
    CHECK(Next(0, Ms(10), Method::SleepSpin, kSpinOld, kMinTimer).kind == Kind::Sleep1);
    CHECK(Next(0, Ms(10), Method::SleepSpin, kSpinOld, kMinTimer).until == Ms(8));
    CHECK(Next(Ms(8.5), Ms(10), Method::SleepSpin, kSpinOld, kMinTimer).kind == Kind::Spin);
    CHECK(Next(Ms(10), Ms(10), Method::SleepSpin, kSpinOld, kMinTimer).kind == Kind::Done);
    CHECK(Next(Ms(11), Ms(10), Method::SleepSpin, kSpinOld, kMinTimer).kind == Kind::Done);
}

TEST_CASE("Pace: the timer wait is one wait for the slot, no spin unless asked") {
    int64_t spin = SpinTicks(Method::Timer, kFreq, 0);
    CHECK(spin == 0);
    Step s = Next(0, Ms(10), Method::Timer, spin, kMinTimer);
    CHECK(s.kind == Kind::Timer);
    CHECK(s.until == Ms(10));
    // Woken a little early: the rest is under the timer's minimum, spun.
    CHECK(Next(Ms(9.97), Ms(10), Method::Timer, spin, kMinTimer).kind == Kind::Spin);
    CHECK(Next(Ms(9.9), Ms(10), Method::Timer, spin, kMinTimer).kind == Kind::Timer);
    CHECK(Next(Ms(10), Ms(10), Method::Timer, spin, kMinTimer).kind == Kind::Done);
    // With a 200 us final spin: the timer is set 200 us early, then spin.
    int64_t spin200 = SpinTicks(Method::Timer, kFreq, 200);
    CHECK(spin200 == Ms(0.2));
    s = Next(0, Ms(10), Method::Timer, spin200, kMinTimer);
    CHECK(s.kind == Kind::Timer);
    CHECK(s.until == Ms(9.8));
    CHECK(Next(Ms(9.81), Ms(10), Method::Timer, spin200, kMinTimer).kind == Kind::Spin);
}

TEST_CASE("Pace: with polling wait work the timer wakes every poll, the work keeps the slot as its deadline") {
    // Off: one wait to the slot.
    CHECK(TimerWake(0, Ms(16.6), 0) == Ms(16.6));
    // 1 ms polls: woken after 1 ms, again and again, never past the slot.
    CHECK(TimerWake(0, Ms(16.6), Ms(1)) == Ms(1));
    CHECK(TimerWake(Ms(15), Ms(16.6), Ms(1)) == Ms(16));
    CHECK(TimerWake(Ms(16), Ms(16.6), Ms(1)) == Ms(16.6));
    CHECK(TimerWake(Ms(16.6), Ms(16.6), Ms(1)) == Ms(16.6));
    // The step's deadline (what the work is given) stays the slot.
    Step s = Next(Ms(5), Ms(16.6), Method::Timer, 0, kMinTimer);
    CHECK(s.until == Ms(16.6));
}

TEST_CASE("Pace: timer due times are relative, in 100 ns units, never 0") {
    CHECK(DueTime100ns(0, Ms(5), kFreq) == -50000);
    CHECK(DueTime100ns(0, 0, kFreq) == -1);
    CHECK(DueTime100ns(Ms(3), Ms(2), kFreq) == -1);
    CHECK(DueTime100ns(0, 3000, 3000000) == -10000);  // another QPC rate: 1 ms
}

TEST_CASE("Pace: slots stay a period apart; a late wake-up doesn't move the next slot") {
    Schedule s;
    int64_t p = Ms(1000.0 / 60);
    CHECK(s.Begin(Ms(100), p) == Ms(100));  // first frame: now
    s.End(p);
    // The frame took less than a period: wait for the slot.
    CHECK(s.Begin(Ms(110), p) == Ms(100) + p);
    s.End(p);  // woken 0.3 ms late: the next slot is still from the target
    CHECK(s.Begin(Ms(100) + p + Ms(10), p) == Ms(100) + 2 * p);
    s.End(p);
    // More than a period late (a hitch): restart at now, no catch-up burst.
    int64_t late = Ms(100) + 3 * p + p + Ms(1);
    CHECK(s.Begin(late, p) == late);
    s.Off();
    CHECK(s.Begin(Ms(5000), p) == Ms(5000));
}

TEST_CASE("Pace stats: fps intervals, spread, lateness, long frames left out of the spread") {
    Stats st;
    int64_t p = Ms(16.0);
    int64_t t = 0;
    for (int i = 0; i < 10; ++i) {
        t += p + (i % 2 ? Ms(0.1) : -Ms(0.1));
        st.Add(t, t - Ms(0.05), p, Ms(4), 1000);
    }
    CHECK(st.frames == 10);
    CHECK(st.intervals == 9);
    CHECK(st.longIntervals == 0);
    CHECK(st.Mean() == doctest::Approx(static_cast<double>(p)).epsilon(0.01));
    CHECK(st.Sd() == doctest::Approx(static_cast<double>(Ms(0.1))).epsilon(0.05));
    CHECK(st.lateMax == Ms(0.05));
    CHECK(st.cycles == 10000);
    st.Add(t + 3 * p, t + 3 * p, p, 0, 0);  // a hitch: counted, not in the spread
    CHECK(st.longIntervals == 1);
    CHECK(st.Mean() == doctest::Approx(static_cast<double>(p)).epsilon(0.01));
    st.Reset();
    CHECK(st.frames == 0);
    st.Add(t + 4 * p, t + 4 * p, p, 0, 0);  // the chain goes on across windows
    CHECK(st.intervals == 1);
}

TEST_CASE("Pace: CPU probe phase names") {
    Phase ph;
    auto parse = [&](const char* s) { return ParsePhase(s, std::strlen(s), ph); };
    CHECK(parse("sleep"));
    CHECK(ph.method == Method::SleepSpin);
    CHECK(parse("Timer"));
    CHECK(ph.method == Method::Timer);
    CHECK(ph.spinUs == 0);
    CHECK(parse("timer200"));
    CHECK(ph.spinUs == 200);
    CHECK_FALSE(parse("timer3000"));
    CHECK_FALSE(parse("timerx"));
    CHECK_FALSE(parse("spin"));
    CHECK_FALSE(parse(""));
}

TEST_CASE("Pause menu cap: 30 fps in the pause menu only, never above the player's own lower cap") {
    CHECK(PausedCap(60, true, true, false) == 30);
    CHECK(PausedCap(60, false, true, false) == 60);  // switch off
    CHECK(PausedCap(60, true, false, false) == 60);  // another paused screen (inventory, radial, photo mode)
    CHECK(PausedCap(60, true, true, true) == 60);    // F2 open on top
    CHECK(PausedCap(20, true, true, false) == 20);   // a lower player cap stays
    CHECK(PausedCap(0, true, true, false) == 30);    // no cap otherwise
}
