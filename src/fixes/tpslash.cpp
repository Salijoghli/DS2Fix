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
// Without lock-on nothing changes. F2 Dev > Testing "Teleport Slash: lock-on target first", off until checked.

#include "fixes/tpslash.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <mutex>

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
std::atomic<bool> g_on{false};
std::atomic<int> g_logs{0};

// Test only (dev toolkit tpland): the last search's list as the script got it, with where each target stood and its
// health, to tell afterwards which one the dash went to. Written in the hook (game thread), read by the dev command.
constexpr int kSnapMax = 16, kGetPosSlot = 0x70, kStats = 0x3D0;
using GetPos_t = float*(__fastcall*)(void*, float*);
struct Snap {
    int count = 0, lockIdx = -1, serial = 0;
    bool on = false;
    void* target = nullptr;
    void* ptr[kSnapMax] = {};
    float pos[kSnapMax][3] = {}, hp[kSnapMax] = {}, death[3] = {};
};
std::mutex g_snapMutex;
Snap g_snap;
// Test only (dev tpcast / tpland): the lock-on target and its health when the cast key went down, and the search
// count then, to tell a direct dash (no search since) from a searched one.
struct Mark {
    int serial = -1;
    void* target = nullptr;
    float hp = -1.f;
};
Mark g_mark;
// The snapshot only once a dev tpcast ran: it reads every listed target's health at +0x3D0, and not every target the
// search lists has stats there (a player report, 2026-12-13: caught faults reading 0x2C60 in an arena fight).
std::atomic<bool> g_testArmed{false};

bool ObjPos(void* obj, float* out) {
    if (!obj) return false;
    alignas(16) float p[4] = {};
    __try {
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + kGetPosSlot);
        fn(obj, p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    out[0] = p[0], out[1] = p[1], out[2] = p[2];
    return true;
}

float Health(void* obj) {
    __try {
        float* stats = *reinterpret_cast<float**>(static_cast<char*>(obj) + kStats);
        return stats ? stats[0] : -1.f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.f;
    }
}

void* PlayerNow() {
    if (!g_getPlayer) return nullptr;
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Test only: notes the list (before any reorder) and the lock-on target's index in it.
void TakeSnap(void** list, int count, void* target, bool on) {
    std::lock_guard<std::mutex> lock(g_snapMutex);
    Snap s;
    s.serial = g_snap.serial + 1;
    s.on = on;
    s.target = target;
    s.count = count;
    ObjPos(PlayerNow(), s.death);
    for (int i = 0; i < count && i < kSnapMax; ++i) {
        s.ptr[i] = list[i];
        ObjPos(list[i], s.pos[i]);
        s.hp[i] = Health(list[i]);
        if (list[i] == target) s.lockIdx = i;
    }
    if (s.lockIdx < 0)
        for (int i = kSnapMax; i < count; ++i)
            if (list[i] == target) s.lockIdx = i;
    g_snap = s;
}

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
    const bool on = g_on.load(std::memory_order_relaxed);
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
        if (count > 0 && count <= 0x400) {
            if (g_testArmed.load(std::memory_order_relaxed)) TakeSnap(list, count, target, on);  // test only (dev tpland)
            if (on) moved = ::tpslash::MoveToFront(list, count, target);
            else {
                moved = -1;
                for (int i = 0; i < count; ++i)
                    if (list[i] == target) moved = i;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (g_logs.fetch_add(1) < kMaxLogs) {
        void* reticle = enemyinfo::LockedTarget();
        logger::Info("TpSlash: search found {} target(s); lock-on target {} {} (reticle target {})", count, target,
                     moved < 0 ? "not among them, the game's choice" :
                     moved == 0 ? "already first" : on ? "moved first" : "left in place (switch off)",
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

std::string TestMark() {
    g_testArmed.store(true, std::memory_order_relaxed);
    void* t = FocusTarget();
    Mark m;
    m.target = t;
    m.hp = t ? Health(t) : -1.f;
    float d[3] = {}, p[3] = {};
    bool ok = t && ObjPos(PlayerNow(), d) && ObjPos(t, p);
    {
        std::lock_guard<std::mutex> lock(g_snapMutex);
        m.serial = g_snap.serial;
        g_mark = m;
    }
    if (!t) return "no lock-on target";
    return ok ? std::format("lock-on target {} hp {:.0f} at dz {:+.0f} dist {:.0f}", t, m.hp, p[2] - d[2],
                            std::sqrt((p[0] - d[0]) * (p[0] - d[0]) + (p[1] - d[1]) * (p[1] - d[1]) +
                                      (p[2] - d[2]) * (p[2] - d[2])))
              : std::format("lock-on target {} hp {:.0f} (no position)", t, m.hp);
}

std::string TestLand() {
    Snap s;
    Mark m;
    {
        std::lock_guard<std::mutex> lock(g_snapMutex);
        s = g_snap;
        m = g_mark;
    }
    float d[3] = {};
    if (!ObjPos(PlayerNow(), d)) return "no player";
    std::string lockNow = "no lock-on target marked at the cast";
    if (m.target) {
        float p[3];
        bool ok = ObjPos(m.target, p);
        float hp = Health(m.target);
        float dist = ok ? std::sqrt((p[0] - d[0]) * (p[0] - d[0]) + (p[1] - d[1]) * (p[1] - d[1]) +
                                    (p[2] - d[2]) * (p[2] - d[2]))
                        : -1.f;
        lockNow = std::format("cast lock-on target now dist {:.0f}, hp {:.0f}->{:.0f}{}", dist, m.hp, hp,
                              hp >= 0 && hp < m.hp ? " (HIT)" : "");
    }
    if (m.serial >= 0 && s.serial == m.serial)
        return std::format("no search since the cast (direct path or no cast); {}; Death now ({:.0f}, {:.0f}, {:.0f})",
                           lockNow, d[0], d[1], d[2]);
    if (!s.serial) return "no Teleport Slash search seen yet; " + lockNow;
    int n = s.count < kSnapMax ? s.count : kSnapMax, nearest = -1, hit = -1;
    float best = 1e30f, bestDrop = 0.f;
    std::string list;
    for (int i = 0; i < n; ++i) {
        float p[3];
        bool ok = ObjPos(s.ptr[i], p);
        float hp = Health(s.ptr[i]);
        float dist = ok ? std::sqrt((p[0] - d[0]) * (p[0] - d[0]) + (p[1] - d[1]) * (p[1] - d[1]) +
                                    (p[2] - d[2]) * (p[2] - d[2]))
                        : -1.f;
        if (ok && dist < best) best = dist, nearest = i;
        float drop = s.hp[i] - hp;
        if (hp >= 0 && drop > bestDrop) bestDrop = drop, hit = i;
        list += std::format(" [{}{} dz {:+.0f} dist {:.0f} hp {:.0f}->{:.0f}]", i, i == s.lockIdx ? " LOCK" : "",
                            s.pos[i][2] - s.death[2], dist, s.hp[i], hp);
    }
    return std::format("search #{} (switch {}): {} target(s), lock-on target at index {}; Death now ({:.0f}, {:.0f}, "
                       "{:.0f}), was ({:.0f}, {:.0f}, {:.0f}); nearest index {}{}, hit (health drop) index {}{} -> {}{}",
                       s.serial, s.on ? "on" : "off", s.count, s.lockIdx, d[0], d[1], d[2], s.death[0], s.death[1],
                       s.death[2], nearest, nearest >= 0 && nearest == s.lockIdx ? " (LOCK)" : "", hit,
                       hit >= 0 && hit == s.lockIdx ? " (LOCK)" : "",
                       hit < 0 ? "NO HIT" : hit == s.lockIdx ? "LOCK TARGET" : "OTHER TARGET", list) +
           "; " + lockNow;
}

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    if (g_on.exchange(on) != on)
        logger::Info("TpSlash: lock-on target first {} (F2 Dev > Testing)", on ? "on" : "off (the game's choice)");
}
}  // namespace fixes::tpslash
