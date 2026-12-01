// Climbing at high frame rates: frame-rate independent "stuck" checks. Always on.
//
// The bugs (docs/known-bugs.md #32, #33): on vine walls Death can only jump or shuffle (Land of the Dead; reported
// fixes VSync / 60 Hz), and above ~140 FPS climbing fails in general. The engine clamps dt to 0.1 s with no minimum,
// so every per-frame distance threshold shrinks in real terms as the frame rate rises.
//
// What the exe does (static analysis, Steam v1.0 exe):
//   PlayerClimb (vtable 0x141570B30) update, slot 0x90 (0x140609F84, (state, float dt); patches.h kClimbUpdate). At the
//   start it stores Death's position (+0x90) and clears the "blocked" byte +0x54. It works out this frame's move from
//   the climb speed (half float desc +0xB2, or the climb animation's root motion) times dt, tests the target spot
//   (hand / foot phantoms, wall raycast), and when +0x54 is clear it moves Death there (setPosition, vtable +0x68).
//   Then, while the stick is pushed (character +0xA14 > 0), the stuck check (0x14060B0DC, patches.h kClimbStuckCheck):
//       if |position now - position at the start|^2 < 1.5   ->  ++stuck (+0xF4)   else  --stuck (not below 0)
//   and earlier in the next update: when stuck > 10, the current move direction is stored (+0xE0) and every frame
//   that moves within ~25 degrees of it (dot > 0.9) sets +0x54: the move in that direction is refused (only another
//   direction or letting go of the stick resets it; stuck is capped at 20).
//   1.5 squared units = 1.22 units per frame: at 60 FPS that is 73 units/s, at 144 FPS 177 units/s, at 240 FPS
//   294 units/s. A climb slower than that is "stuck" every frame, so after 11 frames the direction locks: Death
//   shuffles a step and stops, which is the vine wall report (slow climb, so it already fails a little above 60 FPS)
//   and the >140 FPS report (normal climbing speed).
//   The generic move states (PlayerMove, PlayerFall, the ledge grab, Voidwalker idle, ...) run the same kind of check
//   in 0x14061A0A0 ((state, float dt), called from their updates; patches.h kMoveStuckCheck): distance^2 < 0.1
//   (0.32 units per frame) for 11 frames in a row sets the current state's +0x54; at 240 FPS that is any move slower
//   than 76 units/s.
//
// The fix: both thresholds are scaled with the frame's dt, so they mean the same speed at every frame rate:
//   threshold * min(1, (dt * 60)^2)   (squared distances, hence the square)
// i.e. exactly the vanilla value at 60 FPS and below, 1.22 units per 1/60 s = 73 units/s (climb) and 19 units/s
// (move) above. Mid hooks right after each threshold is loaded (xmm0). The climb update's dt comes from an inline hook
// on it (the stack slot holding dt is reused by then); the move check still has its dt in xmm6. Logged once: "Climb:".
// Not covered: #34 (Ivory Citadel statue), a different object.
#include "fixes/climb.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::climb {
namespace {
using Update_t = uintptr_t(__fastcall*)(void* state, float dt);

constexpr int kStateBlocked = 0x54;  // PlayerClimb: the move was refused this frame
constexpr float kClimbStuckSq = 1.5f;
constexpr float kMoveStuckSq = 0.1f;
constexpr float kRefFps = 60.f;

SafetyHookInline g_update;
SafetyHookMid g_climbCheck, g_moveCheck;
float g_climbDt = 1.f / kRefFps;  // the running climb update's dt (game thread)
std::atomic<bool> g_enabled{true};
void (*g_listener)(void*, float, bool) = nullptr;

float Scale(float dt) {
    if (!(dt > 0.f)) return 0.f;  // no time passed: nothing can look stuck
    float k = std::min(1.f, dt * kRefFps);
    return k * k;
}

uintptr_t __fastcall UpdateDetour(void* state, float dt) {
    g_climbDt = dt;
    uintptr_t r = g_update.call<uintptr_t>(state, dt);
    if (g_listener) {
        bool blocked = false;
        __try {
            blocked = *(static_cast<uint8_t*>(state) + kStateBlocked) != 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        g_listener(state, dt, blocked);
    }
    return r;
}

// xmm0 = 1.5 (just loaded), xmm2 = this frame's squared move.
void OnClimbCheck(safetyhook::Context& ctx) {
    if (g_enabled.load(std::memory_order_relaxed)) ctx.xmm0.f32[0] = kClimbStuckSq * Scale(g_climbDt);
}

// xmm0 = 0.1 (just loaded), xmm6 = the move state's dt.
void OnMoveCheck(safetyhook::Context& ctx) {
    if (g_enabled.load(std::memory_order_relaxed)) ctx.xmm0.f32[0] = kMoveStuckSq * Scale(ctx.xmm6.f32[0]);
}
}  // namespace

void SetUpdateListener(void (*fn)(void*, float, bool)) { g_listener = fn; }
void SetTestEnabled(bool on) { g_enabled.store(on); }
bool TestEnabled() { return g_enabled.load(); }

void Install() {
    uintptr_t upd = memory::Resolve(patches::kClimbUpdate);
    uintptr_t climb = memory::Resolve(patches::kClimbStuckCheck);
    uintptr_t move = memory::Resolve(patches::kMoveStuckCheck);
    if (upd && climb) {
        g_update = safetyhook::create_inline(reinterpret_cast<void*>(upd), reinterpret_cast<void*>(&UpdateDetour));
        if (g_update) g_climbCheck = safetyhook::create_mid(reinterpret_cast<void*>(climb), &OnClimbCheck);
    }
    if (move) g_moveCheck = safetyhook::create_mid(reinterpret_cast<void*>(move), &OnMoveCheck);
    if (g_climbCheck && g_moveCheck) {
        logger::Write("Climb: frame-rate independent stuck checks installed (climbing and moving above 60 FPS)");
    } else {
        logger::Info("Climb: stuck check fix NOT fully installed (climb update {}, climb check {}, move check {})",
                     static_cast<bool>(g_update), static_cast<bool>(g_climbCheck), static_cast<bool>(g_moveCheck));
    }
}
}  // namespace fixes::climb
