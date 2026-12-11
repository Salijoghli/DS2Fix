// The game's own frame timing at high frame rates.
//
// What the exe does (all in Game::Tick 0x1409E5A5C and its update 0x1409E65AC):
//   - dt comes from QueryPerformanceCounter in double precision (game+0x44), clamped to at most 0.1 s
//     (vfunc 0x158 -> 0x140118380). No minimum, so very short frames are handled correctly.
//   - Havok physics (0x1409BF77C) steps with the frame dt and splits frames longer than 1/30 s into equal
//     substeps; no fixed 1/60 step that would run slow or fast at high fps.
//   - timeBeginPeriod(1) is only called by a subsystem set up with the UI (0x140A18CE8), and the game also uses
//     timeGetTime (1 ms only with that period) for the streaming deadline below.
//
// The one thing that doesn't scale is the streaming slice at the end of every tick: the streaming manager keeps
// finishing queued resource work until `now + max(5, 20 - ms spent in this tick)`, a budget sized for a 50 fps
// frame. At 60 fps it only uses the leftover of the frame, but at 144-240 fps every frame with pending work grows
// to ~20 ms, so the frame rate drops to ~50 while moving through the world (stutter on high-refresh screens).
//
// Fix (always on): the slice may use at most as much time as the rest of the frame (smoothed), never more than
// the game's own budget and never less than 2 ms. At 60 fps and below nothing changes (the game's budget is
// already smaller); at 240 fps a busy frame goes to ~120 fps instead of ~50. Streaming throughput per second
// stays about the same as at 60 fps, since there are more frames. The blocking load path (0x1409F173C,
// 1000 ms budget) is not touched.
//
// Frames while a load is under way (loading screen window or the map loader's request, fixes/loadtimes) don't feed
// the smoothed frame time, so gameplay starts again with its own value. (Keeping the game's whole budget during loads
// was measured: no faster; loadtimes' streaming in the frame limiter's wait is what speeds loading screens up.)
//
// Also logs frames that take far longer than usual (with how long the streaming slice took and where the rest went,
// diag/perf), so a periodic hitch can be traced from DS2Fix.log. The slice's time is added up for the load time
// lines (SliceSeconds).

#include "fixes/gametiming.h"

#include <windows.h>
#include <timeapi.h>
#include <atomic>

#include <safetyhook.hpp>

#include "diag/perf.h"
#include "diag/stall.h"
#include "fixes/framelimiter.h"
#include "fixes/loadtimes.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::gametiming {
namespace {
constexpr double kMinSliceMs = 2.0;
constexpr int kMaxHitchLines = 200;  // per session, so a bad run can't fill the log

SafetyHookMid g_sliceHook, g_sliceEndHook;
std::atomic<uint32_t> g_slices{0}, g_shortened{0};  // for GetTestState
std::atomic<int64_t> g_sliceTicks{0};                // all slices' time, QPC ticks (SliceSeconds)
LARGE_INTEGER g_freq;
uintptr_t g_mgrSlot = 0;  // the streaming manager singleton's global (0x141EEC2D0)
uintptr_t g_sliceFn = 0;  // the streaming slice (0x1409F10C8)

// Game thread only.
int64_t g_lastTick = 0;
int64_t g_sliceStart = 0;
double g_sliceMs = 0;     // streaming slice in the frame that just ended
double g_workEma = 0;     // smoothed frame time without the slice, ms (0 = not measured yet)
uint64_t g_frames = 0;
int64_t g_lastHitchLog = 0;
int g_hitchLines = 0, g_hitchSuppressed = 0;

int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Ms(int64_t ticks) { return static_cast<double>(ticks) * 1000.0 / static_cast<double>(g_freq.QuadPart); }

void OnTick() {
    int64_t now = Now();
    double sliceMs = g_sliceMs;
    g_sliceMs = 0;
    if (g_lastTick == 0) {
        g_lastTick = now;
        return;
    }
    double frameMs = Ms(now - g_lastTick);
    g_lastTick = now;
    ++g_frames;

    // Hitch report: well above the usual frame time and long enough to notice.
    double usual = g_workEma > 0 ? g_workEma : frameMs;
    if (g_frames > 60 && frameMs > 50.0 && frameMs > usual * 2.5) {
        if (g_hitchLines < kMaxHitchLines && (g_lastHitchLog == 0 || Ms(now - g_lastHitchLog) > 2000.0)) {
            ++g_hitchLines;
            g_lastHitchLog = now;
            std::string waited = diag::stall::LastFrameText();
            logger::Info("GameTiming: long frame {:.0f} ms (usual {:.1f} ms, streaming {:.1f} ms of it{}; {}{}){}",
                         frameMs, usual, sliceMs, framelimiter::Paused() ? ", paused" : "",
                         diag::perf::LastFrameText(), waited.empty() ? "" : "; " + waited,
                         g_hitchSuppressed ? std::format(", {} more since last line", g_hitchSuppressed)
                                           : std::string());
            g_hitchSuppressed = 0;
        } else {
            ++g_hitchSuppressed;
        }
    }

    // Smoothed frame time without the slice. Ignore outliers (alt-tab, loads) so one long frame doesn't open
    // the budget back up to the game's 20 ms target.
    double work = frameMs - sliceMs;
    if (work < 0) work = 0;
    if (work > 100.0 || loadtimes::Active()) return;
    g_workEma = g_workEma > 0 ? g_workEma + (work - g_workEma) * 0.1 : work;
}

// rdi = the game's budget in ms, max(5, 20 - ms spent in this tick).
void OnSlice(SafetyHookContext& ctx) {
    g_sliceStart = Now();
    g_slices.fetch_add(1, std::memory_order_relaxed);
    uint32_t orig = static_cast<uint32_t>(ctx.rdi);
    if (g_workEma <= 0 || orig == 0 || orig > 1000) return;  // not measured yet / unexpected value: leave it
    double cap = g_workEma > kMinSliceMs ? g_workEma : kMinSliceMs;
    uint32_t budget = static_cast<uint32_t>(cap + 0.5);
    if (budget < orig) {
        ctx.rdi = budget;
        g_shortened.fetch_add(1, std::memory_order_relaxed);
    }  // edi; the upper half of rdi is zero (32-bit mov/cmova)
}

void OnSliceEnd(SafetyHookContext&) {
    if (g_sliceStart) {
        int64_t ticks = Now() - g_sliceStart;
        g_sliceMs = Ms(ticks);
        g_sliceTicks.fetch_add(ticks, std::memory_order_relaxed);
        g_sliceStart = 0;
    }
}
}  // namespace

void* StreamManager() {
    if (!g_mgrSlot) return nullptr;
    __try {
        return *reinterpret_cast<void**>(g_mgrSlot);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
SliceFn SliceFunction() { return reinterpret_cast<SliceFn>(g_sliceFn); }
uint32_t SliceCount() { return g_slices.load(std::memory_order_relaxed); }

double SliceSeconds() {
    return g_freq.QuadPart ? static_cast<double>(g_sliceTicks.load(std::memory_order_relaxed)) / g_freq.QuadPart
                           : 0.0;
}

TestState GetTestState() {
    return {static_cast<bool>(g_sliceHook), g_slices.load(std::memory_order_relaxed),
            g_shortened.load(std::memory_order_relaxed), g_workEma};
}

void Install() {
    QueryPerformanceFrequency(&g_freq);

    // 1 ms timer resolution from the start, not only once the game's UI subsystem asks for it: the game's
    // timeGetTime deadlines (streaming slice) and Sleep calls overshoot by up to 15.6 ms otherwise.
    // Reference counted by Windows, so it doesn't interfere with the game's own call.
    timeBeginPeriod(1);

    uintptr_t at = memory::Resolve(patches::kStreamSlice);
    uintptr_t end = at ? memory::Resolve(patches::kStreamSliceEnd) : 0;
    if (at) {
        g_mgrSlot = memory::RelTarget(at - 7, 3, 7);  // mov rcx, [rip+X] right before the hooked mov edx, edi
        g_sliceFn = memory::RelTarget(at + 2, 1, 5);  // call 0x1409F10C8 right after it
    }
    if (!at || !end) {
        logger::Info("GameTiming: streaming slice NOT patched (timer resolution 1 ms)");
        return;
    }
    g_sliceEndHook = safetyhook::create_mid(reinterpret_cast<void*>(end), OnSliceEnd);
    g_sliceHook = g_sliceEndHook ? safetyhook::create_mid(reinterpret_cast<void*>(at), OnSlice) : SafetyHookMid{};
    if (!g_sliceHook) {
        g_sliceEndHook = {};
        logger::Info("GameTiming: failed to hook the streaming slice at {:#x}", at);
        return;
    }
    framelimiter::AddTickListener(OnTick);
    logger::Info("GameTiming: timer resolution 1 ms, streaming slice limited to the frame time at {:#x}", at);
}
}  // namespace fixes::gametiming
