// Actor omni lights released twice: a use after free in the game, seen as a crash on closing the game
// (0xC0000005 at Darksiders2.exe+0x524B1F, regression run 2026-12-08, Samael's level).
//
// An actor whose description has an OmniLight (OmniLightOffset, OmniLightFadeOutTime; script call
// Actor.enableOmniLight, e.g. Z4_LD's door locks and keys) keeps its light at [actor+0x258] with one reference.
// Taking the light away (0x140524AD4: enableOmniLight(false, now), the end of its fade-out, and the actor's removal
// from the world, which every actor goes through when a level unloads or the game closes) removes it from the scene
// and then releases it twice: `lock dec [light+8]` (destroyed at 0: the 0xDEADDEAD mark, deleting destructor), then
// once more on the same pointer, and only then clears [actor+0x258]. With one reference the first release frees the
// light and the second decrements a field of freed memory: measured in game (session 2026-12-08, exitcrash), the
// light's count was 1 before every release, and right after it the freed light's count word read 0xDEADDEAC
// (destroyed, then decremented again) at the exit, 0x12A (memory already reused, so the decrement hit someone else's
// data) at a level load. Mostly harmless by luck; when the freed light's memory is no longer mapped the second
// `lock dec` (0x140524B1F) faults, hence the rare crash on closing.
//
// Fix: a hook on the first release (patches::kActorLightRelease) skips it while the light's count is a live one
// (smallfix::SkipFirstLightRelease), so the game's second release, which also clears the pointer, is the only one:
// the light is destroyed once, at its last reference, and nothing touches it afterwards. Logged once.

#include "fixes/actorlight.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smallfixlogic.h"

namespace fixes::actorlight {
namespace {
constexpr int kLight = 0x258;  // Actor: the omni light (ref counted; count at +8)
constexpr int kRefs = 8;

SafetyHookMid g_hook;
uintptr_t g_skipTo = 0;
std::atomic<bool> g_logged{false};

void OnFirstRelease(SafetyHookContext& ctx) {
    bool have = false;
    int32_t refs = 0;
    __try {
        auto* light = *reinterpret_cast<uint8_t**>(ctx.rbx + kLight);
        if (light) {
            refs = *reinterpret_cast<volatile int32_t*>(light + kRefs);
            have = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        have = false;
    }
    if (!smallfix::SkipFirstLightRelease(have, refs)) return;
    ctx.rip = g_skipTo;
    if (!g_logged.exchange(true))
        logger::Info("ActorLight: an actor's light released once instead of twice (count was {}; its second "
                     "release would have written into the freed light)", refs);
}
}  // namespace

void Install() {
    uintptr_t at = memory::Resolve(patches::kActorLightRelease);
    if (!at) {
        logger::Info("ActorLight: NOT installed ({} not found)", patches::kActorLightRelease.name);
        return;
    }
    g_skipTo = at + patches::kActorLightRelease.skipOffset;
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnFirstRelease);
    if (g_hook)
        logger::Info("ActorLight: installed at {:#x} (an actor's light released once, not twice)", at);
    else
        logger::Info("ActorLight: NOT installed (hook at {:#x} failed)", at);
}
}  // namespace fixes::actorlight
