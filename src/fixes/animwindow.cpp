// Move windows at low frame rates (docs/development.md "Deathgrip swing points at low frame rates", eighth pass;
// decision in src/animwindowlogic.h, unit tested).
//
// The game (Steam v1.0 exe): a state's transitions are conditionals; a transition can carry an input window (its
// CharTransitionDesc InputWindowID -> transition frame +0x20, start +0x24, end +0x2C, fire +0x30, in 30 fps frames).
// The conditional update (0x14035F864; rbx = one conditional, r8 = its window or null, xmm6 = the state animation's
// time in seconds) evaluates the condition until it is true inside [start, end] (+0x11 = seen, at 0x14035F97C..9B3);
// once seen it skips the evaluation and counts as true while the time is at most the fire frame (0x14035F93B..95C), and
// the transition is taken (0x14035FB70) in a frame whose time is at least the transition frame. A seen transition so
// fires only in a frame whose time falls in [transition, fire]; past the fire frame the update evaluates again, the
// window check fails and the transition is gone. The Deathgrip ceiling hook (`Traversal BeamNub Grab Ceiling`)
// releases Death into the swing jump this way in [13, 15] (0.433-0.5 s); one frame over 0.067 s across it (a steady
// 12 fps, any spike of 100 ms or more: the engine clamps dt to 0.1 s) leaves him hanging for the 2.3 s animation,
// then `Pushoff FaceAway` turns him round and he falls.
//
// DS2Fix, two mid hooks in the conditional update: at the window check (patches::kAnimWindowSample) each windowed
// conditional's animation time is noted; at the fire check of a seen conditional (patches::kAnimWindowFire) a frame
// whose time stepped from before the transition frame to past the fire frame (animwindowlogic::Cache) is shown the
// fire frame's time, so the game keeps the transition and takes it in this frame. F2 Dev > Testing "Moves: windows
// crossed in one frame count", on by default; log lines `AnimWindow: ...` (first 40).
#include "fixes/animwindow.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "animwindowlogic.h"
#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::animwindow {
namespace {
constexpr int kWinTrans = 0x20, kWinStart = 0x24, kWinEnd = 0x2C, kWinFire = 0x30;  // window: 30 fps frames (int)
constexpr float kFrames = 30.0f;

SafetyHookMid g_sampleHook, g_fireHook;
std::atomic<bool> g_on{true};
std::atomic<unsigned> g_crossed{0}, g_applied{0};
::animwindow::Cache g_cache;  // game thread only
std::atomic<int> g_testHitchMs{0};       // test only (winhitch)
std::atomic<unsigned> g_testHitches{0};
uint64_t g_testHitchTick = 0;            // game thread: when the last one was (GetTickCount64)

template <class T>
bool Read(uintptr_t a, T& out) {
    __try {
        out = *reinterpret_cast<const T*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint64_t FrameNow() { return fixes::framelimiter::Frame() + 1; }  // >= 1

// The window check (a conditional not seen yet, or past its fire frame): note its time.
void OnSample(safetyhook::Context& ctx) {
    if (ctx.rbx && ctx.r8) g_cache.Step(reinterpret_cast<const void*>(ctx.rbx), ctx.xmm6.f32[0], FrameNow(), 0, 0, false);
}

// The fire check of a seen conditional (rbx), window r8, time xmm6.
void OnFire(safetyhook::Context& ctx) {
    const uintptr_t cond = ctx.rbx, win = ctx.r8;
    if (!cond || !win) return;
    int32_t tr = 0, s = 0, e = 0, f = 0;
    if (!Read(win + kWinTrans, tr) || !Read(win + kWinStart, s) || !Read(win + kWinEnd, e) || !Read(win + kWinFire, f))
        return;
    const float t = ctx.xmm6.f32[0], lo = tr / kFrames, hi = f / kFrames;
    if (int ms = g_testHitchMs.load(std::memory_order_relaxed); ms > 0 && tr == 13 && f == 15 && s == 0 && e == 15 &&
        t > 0.4005f && t < lo) {  // test only: the next frame (dt 0.1) lands past the fire frame
        if (GetTickCount64() - g_testHitchTick > 300) {
            unsigned n = ++g_testHitches;
            if (n <= 40) logger::Info("AnimWindow: test hitch #{} of {} ms at time {:.3f} (transition frames 13..15)", n, ms, t);
            Sleep(static_cast<DWORD>(ms));
            g_testHitchTick = GetTickCount64();
        }
    }
    if (!g_cache.Step(reinterpret_cast<const void*>(cond), t, FrameNow(), lo, hi, true)) return;
    unsigned n = ++g_crossed;
    const bool on = g_on.load(std::memory_order_relaxed);
    if (on) {
        ctx.xmm6.f32[0] = hi;
        ++g_applied;
    }
    if (n <= 40)
        logger::Info("AnimWindow: transition frames {}..{} (window {}..{}) of {:#x} stepped over in one frame (time "
                     "{:.3f}, dt {:.3f}): {}",
                     tr, f, s, e, cond, t, ctx.xmm7.f32[0], on ? "taken" : "lost (switch off)");
}
}  // namespace

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    if (g_on.exchange(on) != on)
        logger::Info("AnimWindow: transitions stepped over in one frame {} (F2 Dev)", on ? "are taken (fix)" : "are lost (as in the game)");
}
unsigned Crossed() { return g_crossed.load(); }
unsigned Applied() { return g_applied.load(); }
void SetTestHitch(int ms) { g_testHitchMs = ms; }
unsigned TestHitches() { return g_testHitches.load(); }

void Install() {
    uintptr_t a = memory::Resolve(patches::kAnimWindowSample), b = memory::Resolve(patches::kAnimWindowFire);
    if (a && b) {
        g_sampleHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnSample);
        if (g_sampleHook) g_fireHook = safetyhook::create_mid(reinterpret_cast<void*>(b), &OnFire);
    }
    if (g_sampleHook && g_fireHook)
        logger::Write("AnimWindow: move transitions stepped over in one frame are taken (low frame rates)");
    else
        logger::Info("AnimWindow: NOT installed (window check {}, fire check {})", static_cast<bool>(g_sampleHook),
                     static_cast<bool>(g_fireHook));
}
}  // namespace fixes::animwindow
