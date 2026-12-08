#pragma once
// Frame cost helpers that need no game (unit tested in tests/test_perf.cpp).
//
// Depth probe schedule (fixes/postfx.cpp, ambient occlusion): a 64x64 copy of the depth buffer is read back to decide
// its encoding (until known: every 0.5 s) and to refresh the sky cut / near depth (then every 10 s). The read-back used
// to be synchronous (GetRenderTargetData + LockRect in the same frame), which made the CPU wait for the GPU to finish
// everything queued: a 40-75 ms frame every 10 s while AO was on. Now the copy is queued with an event query behind it
// and read on a later frame, once the query says the GPU is done (or after kMaxWaitFrames, then it waits like before).
//
// Slowest listener: the DS2Fix listener (tick, HUD update, HUD draw) that took longest in a frame, named by where it was
// registered, for the long frame line.

#include <cstdint>
#include <string_view>

namespace perflogic {

struct ProbeSchedule {
    static constexpr double kUnknownRetrySec = 0.5;  // encoding not known yet: try again this often
    static constexpr double kRefreshSec = 10.0;      // known: refresh the sky cut and near depth this often
    static constexpr int kMaxWaitFrames = 8;         // a copy still not done after this many frames is read anyway

    enum class Step { None, Issue, Read };
    bool pending = false;  // a copy was queued and not read yet
    int waited = 0;        // frames since it was queued
    double nextAt = 0;     // time the next copy may be queued

    // What to do this frame: `known` = the encoding is decided, `ready` = the queued copy's event query is done.
    Step Next(double now, bool known, bool ready) {
        if (pending) {
            if (!ready && ++waited < kMaxWaitFrames) return Step::None;
            pending = false;
            return Step::Read;
        }
        if (now < nextAt) return Step::None;
        nextAt = now + (known ? kRefreshSec : kUnknownRetrySec);
        pending = true;
        waited = 0;
        return Step::Issue;
    }
    // The copy could not be queued (or was dropped: a new depth texture, a Reset): nothing pending.
    void Drop() { pending = false, waited = 0; }
    // A new depth texture: probe at once.
    void Restart() { Drop(), nextAt = 0; }
};

// "src\\fixes\\gearscroll.cpp" -> "gearscroll.cpp" (registration sites as names).
constexpr const char* BaseName(const char* path) {
    const char* b = path;
    for (const char* p = path; *p; ++p)
        if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}

// A listener's own time: its span minus the game work it started (GameCallScope), never below 0.
constexpr int64_t OwnTicks(int64_t span, int64_t gameCall) { return span > gameCall ? span - gameCall : 0; }

struct Slowest {
    const char* site = nullptr;  // registration site (file name), nullptr = none this frame
    int line = 0;
    int64_t ticks = 0;
    void Note(const char* s, int l, int64_t t) {
        if (t > ticks) site = s, line = l, ticks = t;
    }
};

}  // namespace perflogic
