// Teleport Slash (Harbinger skill) lands on the lock-on target.
//
// How the skill picks its target (script death/skill_teleport_slash in scripts.obsp, read from its bytecode):
// onUse first takes getOwner().getCurrentTargetActor() and dashes to it at once if isValidTarget (a dash position is
// found: line of sight, a path; not dead), getTargetScore > 5 and the height difference to Death is under 50 units.
// getCurrentTargetActor (native 0x14043EC00 -> 0x1404A3B88) returns the lock-on target while locked on (Character
// +0xAAC set: +0xAB0, the same target the lock-on code hands to the focus reticle at 0x1401C69CE) and the auto target
// (+0xC30) otherwise. If that test fails (most often the height: an enemy a little above or below Death), the skill
// searches instead: mTargetEffect, an AOESelectorCEffect (Radius 1200, Height 60) whose EventCEffect sends
// 'onTeleportSlashFound' for every enemy found; the script appends each Monster to mFoundTargetArr, and doDelayedDash
// keeps the FIRST target with the best getTargetScore (1000 for an enemy not hit by a Teleport Slash in the last 3 s:
// enhancement_teleport_slash_marker, else the marker's Age; -1 for NoTargetTeleportSlash). Many enemies in reach all
// score 1000, so the first one in the search's list wins, and that order is just the order the world query returns
// them in: often not the locked-on enemy.
//
// Fix: a hook in the selector's apply (0x1403FFCB8) right after it built its list of targets, before it sends the
// event for each (patches::kAoeTargetsBuilt). For the Teleport Slash search only (tpslashlogic.h
// IsTeleportSlashSearch), while locked on, the lock-on target is moved to the front of that list. The script's own
// checks still decide: if the locked target is valid and scores as well as the best other one, it is picked; if it
// isn't valid, can't be teleport-slashed, or was just slashed (and another enemy wasn't), the game's choice stands.
// Without lock-on nothing changes. F2 Dev > Testing "Teleport Slash: lock-on target first", on.

#include "fixes/tpslash.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "fixes/camera.h"
#include "fixes/enemyinfo.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "tpslashlogic.h"

namespace fixes::tpslash {
namespace {
// AOESelectorCEffect (the hook's rsi): child effects array +0x10 / count +0x18, Radius +0x5C, Height +0x60.
constexpr int kChildCount = 0x18, kRadius = 0x5C, kHeight = 0x60;
// The apply's frame (rbp): its list of targets, pointer +0x100, count +0x108.
constexpr int kListPtr = 0x100, kListCount = 0x108;
// Character: lock-on flag +0xAAC, lock-on target +0xAB0 (first qword: the object).
constexpr int kFocused = 0xAAC, kFocusTarget = 0xAB0;
constexpr int kMaxLogs = 40;

using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;
SafetyHookMid g_hook;
std::atomic<bool> g_on{true};
std::atomic<int> g_logs{0};

void* FocusTarget() {
    if (!g_getPlayer) return nullptr;
    __try {
        auto* p = static_cast<uint8_t*>(g_getPlayer(nullptr));
        if (!p || !*(p + kFocused)) return nullptr;
        return *reinterpret_cast<void**>(p + kFocusTarget);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void OnTargetsBuilt(SafetyHookContext& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    int count = 0, moved = -1;
    void* target = nullptr;
    __try {
        auto* fx = reinterpret_cast<uint8_t*>(ctx.rsi);
        if (!::tpslash::IsTeleportSlashSearch(*reinterpret_cast<float*>(fx + kRadius),
                                              *reinterpret_cast<float*>(fx + kHeight),
                                              *reinterpret_cast<int*>(fx + kChildCount)))
            return;
        if (!camera::FocusCameraActive()) return;  // not locked on: the game's choice, untouched
        target = FocusTarget();
        if (!target) return;
        count = *reinterpret_cast<int*>(ctx.rbp + kListCount);
        auto** list = *reinterpret_cast<void***>(ctx.rbp + kListPtr);
        if (count > 0 && count <= 0x400) moved = ::tpslash::MoveToFront(list, count, target);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (g_logs.fetch_add(1) < kMaxLogs) {
        void* reticle = enemyinfo::LockedTarget();
        logger::Info("TpSlash: search found {} target(s); lock-on target {} {} (reticle target {})", count, target,
                     moved < 0 ? "not among them, the game's choice" :
                     moved == 0 ? "already first" : "moved first",
                     reticle == target ? "the same" : reticle ? "differs" : "none");
        if (moved > 0) logger::Info("TpSlash: lock-on target was at index {} of {}", moved, count);
    }
}
}  // namespace

void Install() {
    uintptr_t at = memory::Resolve(patches::kAoeTargetsBuilt);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (!at || !g_getPlayer) {
        logger::Info("TpSlash: NOT installed ({} {}, getPlayer {})", patches::kAoeTargetsBuilt.name, at != 0,
                     g_getPlayer != nullptr);
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnTargetsBuilt);
    if (g_hook)
        logger::Info("TpSlash: installed at {:#x} (Teleport Slash prefers the lock-on target)", at);
    else
        logger::Info("TpSlash: NOT installed (hook at {:#x} failed)", at);
}

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    if (g_on.exchange(on) != on)
        logger::Info("TpSlash: lock-on target first {} (F2 Dev > Testing)", on ? "on" : "off (the game's choice)");
}
}  // namespace fixes::tpslash
