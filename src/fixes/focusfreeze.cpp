// The final boss freeze: the picture stands still and the sound goes on, right after the scene at half health.
//
// Reproduced 2026-12-26 with every fix of DS2Fix off: 4 of 4 fights, within 4 s after that scene, while Death was locked on and
// shooting (docs/development.md). What happens, in one frame:
//  1. Death's move state turns him to his target: 0x1404A47E8 -> 0x1404A7CD8 takes the direction to a point on the target,
//     from the target handle ({actor, target component, ...}, 0x14069716C): the middle of the component's collision box. The boss
//     is in his new shape since the scene, and that box has no place yet: its x and y are NaN (his own position is fine).
//  2. The direction gives a NaN yaw, and Death takes it (creature vtbl 0x270, 0x14053A5F0; yaw +0x160, rotation +0x120).
//  3. Death's skeleton gets NaN places, and the lock-on camera (state update 0x1402184E8) reads one of its bones. It then looks for
//     a distance at which Death and the target fit on the screen: 50 units further until they do (0x140219A66, the test
//     0x140290710). With NaN they never do. At 2^30 adding 50 no longer changes the float: the loop has no end.
//
// The box can also give a point at the world's zero point for a while (0, 0, 2.3): Death then aims and shoots away from the boss.
//
// Fix, a hook per step: (1) a point that isn't a number or is far off the actor becomes the actor's own position (+0x110); (2) a yaw that isn't one is not
// taken; (3) the search gives up after 1000 steps (50000 units) and goes on with the distance it began with.

#include "fixes/focusfreeze.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>

#include <safetyhook.hpp>

#include "focusfreezelogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::focusfreeze {
namespace {
namespace ff = ::focusfreeze;
constexpr int kActorPos = 0x110;     // actor: position (3 floats)
constexpr int kCreatureYaw = 0x160;  // creature: yaw

SafetyHookMid g_point, g_yaw, g_search;
uintptr_t g_searchEnd = 0;
std::atomic<unsigned> g_points{0}, g_far{0}, g_yaws{0}, g_searches{0};

bool Read(uintptr_t from, void* out, size_t n) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(from), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool First(std::atomic<unsigned>& count) { return count.fetch_add(1) < 3; }

// The target's point is ready: rbx = the point, rdi = the target handle (its first member: the actor).
void OnPoint(SafetyHookContext& ctx) {
    auto* point = reinterpret_cast<float*>(ctx.rbx);
    uintptr_t actor = 0;
    float pos[3];
    if (!Read(ctx.rdi, &actor, sizeof actor) || !actor || !Read(actor + kActorPos, pos, sizeof pos) || !ff::Valid(pos, 3) || ff::OnTarget(point, pos)) return;
    const bool number = ff::Valid(point, 3);
    const float x = point[0], y = point[1], z = point[2];
    std::memcpy(point, pos, sizeof pos);
    if (number && First(g_far))
        logger::Info("FocusFreeze: the target's point is far off him ({:.0f}, {:.0f}, {:.0f}), his position is used ({:.0f}, {:.0f}, {:.0f})", x, y, z, pos[0], pos[1], pos[2]);
    if (!number && First(g_points))
        logger::Info("FocusFreeze: the target has no valid point to turn to yet, his position is used ({:.0f}, {:.0f}, {:.0f})", pos[0], pos[1], pos[2]);
}

// rcx = the creature, xmm1 = the yaw to take.
void OnYaw(SafetyHookContext& ctx) {
    float wanted = ctx.xmm1.f32[0];
    if (ff::Valid(&wanted, 1)) return;
    float now = 0;
    Read(ctx.rcx + kCreatureYaw, &now, sizeof now);
    ctx.xmm1.f32[0] = ff::SafeYaw(wanted, now);
    if (First(g_yaws)) logger::Info("FocusFreeze: a turn to an invalid direction left out (yaw stays {:.1f})", ctx.xmm1.f32[0]);
}

// One more step done: eax = steps, xmm8 = the distance, xmm9 = the direction (1 / -1), xmm15 = the step.
void OnSearch(SafetyHookContext& ctx) {
    int steps = static_cast<int>(ctx.rax & 0xFFFFFFFF);
    if (!ff::SearchLost(steps)) return;
    ctx.xmm8.f32[0] = ff::StartDistance(ctx.xmm8.f32[0], steps, ctx.xmm9.f32[0], ctx.xmm15.f32[0]);
    ctx.rip = g_searchEnd;
    if (First(g_searches))
        logger::Info("FocusFreeze: the lock-on camera found no distance that fits after {} steps, search ended (the game would hang here)", steps);
}
}  // namespace

void Install() {
    uintptr_t point = memory::Resolve(patches::kTargetPoint), yaw = memory::Resolve(patches::kCreatureSetYaw), search = memory::Resolve(patches::kFocusCameraSearch);
    if (point) g_point = safetyhook::create_mid(reinterpret_cast<void*>(point), OnPoint);
    if (yaw) g_yaw = safetyhook::create_mid(reinterpret_cast<void*>(yaw), OnYaw);
    if (search) {
        g_searchEnd = search + patches::kFocusCameraSearch.skipOffset;
        g_search = safetyhook::create_mid(reinterpret_cast<void*>(search), OnSearch);
    }
    auto ok = [](bool b) { return b ? "on" : "NOT available"; };
    logger::Info("FocusFreeze: installed (target point {}, invalid turns {}, lock-on camera search {})", ok(static_cast<bool>(g_point)),
                 ok(static_cast<bool>(g_yaw)), ok(static_cast<bool>(g_search)));
}
}  // namespace fixes::focusfreeze
