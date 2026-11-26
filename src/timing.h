#pragma once
// High-resolution time and small frame-rate independent timing helpers.
//
// GetTickCount64 only advances every ~15.6 ms, so above ~64 fps most frames see a 0 ms step and some a 16 ms one:
// anything moved by a dt from it stutters, and short timeouts are off by up to a tick. Per-frame code uses Seconds()
// (QueryPerformanceCounter) instead. Everything below Seconds() is pure and unit tested.

#include <windows.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>

namespace timing {

// Seconds since an arbitrary start, from QueryPerformanceCounter.
inline double Seconds() {
    static const double inv = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * inv;
}

// Milliseconds since an arbitrary start, from QueryPerformanceCounter (not comparable with GetTickCount64).
inline uint64_t Ms() { return static_cast<uint64_t>(Seconds() * 1000.0); }

// Time since the previous Step, clamped to [0, maxDt] (a hitch or a long pause doesn't make a huge jump). The first
// Step after construction or Reset returns 0.
struct DeltaTimer {
    double last = -1;
    float Step(double now, float maxDt = 0.1f) {
        float dt = last < 0 ? 0.0f : static_cast<float>(std::clamp(now - last, 0.0, static_cast<double>(maxDt)));
        last = now;
        return dt;
    }
    float Step() { return Step(Seconds()); }
    void Reset() { last = -1; }
};

// Exponential smoothing that behaves the same at any frame rate: x += (target - x) * SmoothFactor(rate, dt) covers
// the same share of the distance per second however that second is split into frames. rate is in 1/s (after 1/rate
// seconds about 63% of the distance is covered).
inline float SmoothFactor(float rate, float dt) {
    if (!(dt > 0) || !(rate > 0)) return 0.0f;
    return 1.0f - std::exp(-rate * dt);
}

// Whether a condition has held long enough: for at least minTicks consecutive Update calls (frames) AND at least
// minSeconds. Counting frames alone makes the wait shrink as the frame rate rises; time alone can be shorter than
// one frame at low frame rates. Update(false) starts over.
struct Sustain {
    int ticks = 0;
    double since = 0;
    bool Update(bool cond, double now, int minTicks, double minSeconds) {
        if (!cond) {
            ticks = 0;
            return false;
        }
        if (ticks == 0) since = now;
        if (ticks < INT_MAX) ++ticks;
        return ticks >= minTicks && now - since >= minSeconds;
    }
    void Reset() { ticks = 0; }
};

// Index of the fixed-length period `now` falls in, for things that should change at a fixed rate (hz) whatever the
// frame rate.
inline int64_t Period(double now, double hz) { return static_cast<int64_t>(std::floor(now * hz)); }

}  // namespace timing
