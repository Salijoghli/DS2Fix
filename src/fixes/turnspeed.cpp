// Camera turn speed (see turnspeed.h, numbers in turnspeedlogic.h).
//
// The platform camera (0x14017C274) and the wall climb camera (0x1401E2389) read the look axes with 0x14014DB50 and turn them into
// a speed: a stick through 0x14014D4A4, used by these two only; the mouse as counts / 7. The game's one sensitivity option is for
// the aim camera. Stick: the step's own input is scaled. Mouse: the counts these two cameras get.
#include "fixes/turnspeed.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "config.h"
#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "turnspeedlogic.h"

namespace fixes::turnspeed {
namespace {
SafetyHookMid g_stickHook;
SafetyHookInline g_lookHook;
uintptr_t g_platformReturn = 0, g_climbReturn = 0;
void** g_input = nullptr;  // the game's input object; +0x3D: a controller is in use
std::atomic<float> g_speed{1.f};

// A mid hook, not an inline one: the climb camera goes on using rdx and r9 after the call, which the game's function leaves alone.
void OnStick(SafetyHookContext& ctx) {
    const float speed = g_speed.load(std::memory_order_relaxed);
    if (speed == 1.f) return;
    ctx.xmm1.f32[0] = ::turnspeed::Stick(ctx.xmm1.f32[0], speed);
    ctx.xmm2.f32[0] = ::turnspeed::Stick(ctx.xmm2.f32[0], speed);
    ctx.xmm3.f32[0] *= speed;
}

bool Mouse() {
    const auto* input = static_cast<const uint8_t*>(*g_input);
    return input && !input[0x3D];
}

void __fastcall LookDetour(void* self, float* x, float* y, bool raw) {
    const auto from = reinterpret_cast<uintptr_t>(_ReturnAddress());
    g_lookHook.call<void>(self, x, y, raw);
    const float speed = g_speed.load(std::memory_order_relaxed);
    if (speed == 1.f || (from != g_platformReturn && from != g_climbReturn) || !Mouse()) return;
    *x *= speed;
    *y *= speed;
}
}  // namespace

void Reload() {
    const float speed = ::turnspeed::Clamp(config::GetFloat(L"Camera", L"TurnSpeed", 1.0f));
    if (g_speed.exchange(speed) != speed) logger::Info("TurnSpeed: the camera turns {:.2f} times as fast as the game's", speed);
}

void Install() {
    Reload();
    const uintptr_t platform = memory::Resolve(patches::kLookPlatform), climb = memory::Resolve(patches::kLookClimb),
                    stick = memory::Resolve(patches::kStickTurn);
    if (stick) g_stickHook = safetyhook::create_mid(reinterpret_cast<void*>(stick), &OnStick);
    if (platform) {
        constexpr int kCall = 11;
        g_platformReturn = platform + kCall + 5;
        g_climbReturn = climb ? climb + kCall + 5 : 0;
        g_input = reinterpret_cast<void**>(memory::RelTarget(g_platformReturn, 3, 7));
        hooks::Inline(g_lookHook, reinterpret_cast<void*>(memory::RelTarget(platform + kCall, 1, 5)), &LookDetour);
    }
    logger::Info("TurnSpeed: installed (controller {}, mouse {}, climbing {})", static_cast<bool>(g_stickHook), static_cast<bool>(g_lookHook), climb != 0);
}
}  // namespace fixes::turnspeed
