// Damage numbers crash guard.
//
// Floating damage numbers ("DamageIndicators" option) are Scaleform clips created by HudDamageIndicator.
// The game calls into the HUD movie (_root.addDamageIndicator, AttachMovie, GetMember "_parent") and uses
// the returned GFx::Value without checking that the call succeeded. If the HUD movie can't service the call
// (loading, menus, cutscenes overlapping combat) the Value's object interface is null and the game
// dereferences it -> access violation. Turning the option off avoids all of this code, which is the known
// community workaround.
//
// Each guard below is a mid hook placed right before one of those unchecked dereferences. If the Value is
// invalid we redirect execution to the game's own cleanup path for that step, skipping just that number or
// digit. Locations live in patches.h.
//
// High damage: the HUD movie has a fixed-size Scaleform heap and every digit is its own animated clip. The game
// keeps up to 5 numbers alive, which is ~20 digit clips normally but 50+ with very high damage (anything above
// 2^31 overflows to -2147483648, 11 characters). That fills the heap within a few hits, and Scaleform crashes on
// the failed allocation (0x140BB5B64; its callers don't check either, so it can't be guarded there). Instead we
// lower the live limit while numbers are long, keeping the total digit count at normal levels, and show an
// overflowed value as 2147483647. Reproduced with [Test] ForceDamage = 2000000000 and the guard off.

// Always on: it only acts when the game was about to crash. [Test] DisableCrashGuard = 1 turns it off, to
// reproduce the crashes (developer only, not in the shipped ini).
//
// Test mode: [Test] FailDamageNumbers = N makes every Nth addDamageIndicator result "undefined", which is
// exactly the state the real crash needs. With the guard off the game should crash; with it on it must not.

#include "fixes/damagenumbers.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <climits>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::damagenumbers {
namespace {

struct Guard {
    const PatchSpec& spec;
    safetyhook::MidHookFn callback;
    SafetyHookMid hook;
    uintptr_t skipTo = 0;
    std::atomic<unsigned> hits{0};
};

bool g_guardOn = true;
unsigned g_failEvery = 0;  // test: fail every Nth addDamageIndicator result, 0 = off
std::atomic<unsigned> g_spawnCount{0};

uint64_t Read64(uintptr_t addr) { return *reinterpret_cast<const uint64_t*>(addr); }
uint32_t Read32(uintptr_t addr) { return *reinterpret_cast<const uint32_t*>(addr); }

void Report(Guard& g, uintptr_t rip) {
    unsigned n = ++g.hits;
    if (n <= 10 || (n & (n - 1)) == 0)  // first 10, then powers of two
        logger::Info("DamageNumbers: blocked invalid Scaleform value at {} ({:#x}), count {}", g.spec.name, rip, n);
}

void OnAddResult(safetyhook::Context& ctx);
void OnAttachDigit(safetyhook::Context& ctx);
void OnParent(safetyhook::Context& ctx);
void OnEvict(safetyhook::Context& ctx);

Guard g_guards[] = {
    {patches::kDmgAddResult, OnAddResult},
    {patches::kDmgAttachDigit, OnAttachDigit},
    {patches::kDmgParent, OnParent},
    {patches::kDmgEvict, OnEvict},
};

// Redirects to the cleanup path if the guard is enabled.
void Block(Guard& g, safetyhook::Context& ctx) {
    if (!g_guardOn) return;
    Report(g, ctx.rip);
    ctx.rip = g.skipTo;
}

void OnAddResult(safetyhook::Context& ctx) {
    // al = Invoke() succeeded; result GFx::Value at [rbp-0x10]: +0 object interface, +8 type (mask 0x8F).
    if (g_failEvery && ++g_spawnCount % g_failEvery == 0) {
        // Simulate the HUD movie failing the call: result becomes undefined with no object. The clip the HUD
        // did create is leaked (test mode only).
        *reinterpret_cast<uint64_t*>(ctx.rbp - 0x10) = 0;
        *reinterpret_cast<uint32_t*>(ctx.rbp - 8) = 0;
        logger::Info("DamageNumbers TEST: injected failed addDamageIndicator (spawn #{})", g_spawnCount.load());
    }
    bool ok = (ctx.rax & 0xFF) != 0 && (Read32(ctx.rbp - 8) & 0x8F) == 0x0A && Read64(ctx.rbp - 0x10) != 0;
    if (!ok) Block(g_guards[0], ctx);
}

void OnAttachDigit(safetyhook::Context& ctx) {
    if (Read64(ctx.rsp + 0x78) == 0 && g_guardOn) {
        ctx.rbx = 0;  // the skipped path stores ebx into [rbp-0x80] as "undefined"; later code relies on it being 0
        Block(g_guards[1], ctx);
    }
}

void OnParent(safetyhook::Context& ctx) {
    if (Read64(ctx.rbp - 0x68) == 0) Block(g_guards[2], ctx);
}

void OnEvict(safetyhook::Context& ctx) {
    if (Read64(ctx.rbp - 0x68) == 0) Block(g_guards[3], ctx);
}

// Live limit. Digit counts of the most recent numbers (the next number's value isn't known yet when the game
// decides what to evict, so the recent ones stand in for it).
constexpr int kDigitBudget = 25;  // 5 numbers of 5 digits: the game's own limit is unchanged up to 5-digit damage
constexpr int kGameMaxLive = 5;
std::atomic<int> g_recentDigits[kGameMaxLive];
std::atomic<unsigned> g_recentPos{0};
SafetyHookMid g_afterEvictHook;
uintptr_t g_evictPath = 0;
int g_evictLoops = 0;  // HUD thread only
std::atomic<unsigned> g_limitLogged{0};

void RecordDigits(int64_t mag) {
    int d = 1;
    while (mag >= 10) mag /= 10, ++d;
    g_recentDigits[g_recentPos.fetch_add(1) % kGameMaxLive] = d;
}

int MaxLive() {
    int digits = 1;
    for (auto& d : g_recentDigits) digits = (std::max)(digits, d.load());
    return std::clamp(kDigitBudget / digits, 1, kGameMaxLive);
}

// After the spawn's evict-oldest step (r14 = HudDamageIndicator, [r14+0x200] = live count). If more numbers are
// alive than the digit budget allows, run the evict step again (bounded, in case it can't find one to remove).
void OnAfterEvict(safetyhook::Context& ctx) {
    if (!g_guardOn) return;
    int live = *reinterpret_cast<const int32_t*>(ctx.r14 + 0x200);
    int max = MaxLive();
    if (live >= max && live > 0 && g_evictLoops < kGameMaxLive) {
        ++g_evictLoops;
        if (max < kGameMaxLive && g_limitLogged.fetch_add(1) < 5)
            logger::Info("DamageNumbers: long numbers, keeping at most {} on screen (was {})", max, live);
        ctx.rip = g_evictPath;
        return;
    }
    g_evictLoops = 0;
}

// Damage value about to be formatted (r15d = (int)round(event->damage)). Players report the crash happens
// when damage gets very high; log such values so a crash can be tied to the number, and let a test force one.
SafetyHookMid g_valueHook;
bool g_forceOn = false;
int32_t g_forceValue = 0;
std::atomic<unsigned> g_largeLogged{0};

void OnValue(safetyhook::Context& ctx) {
    int32_t v = static_cast<int32_t>(ctx.r15);
    if (g_forceOn) {
        v = g_forceValue;
        ctx.r15 = static_cast<uint32_t>(v);  // r15d write zero-extends, as cvttss2si did
    }
    if (v == INT32_MIN && g_guardOn) {
        v = INT32_MAX;  // overflowed huge damage; otherwise drawn as "02147483648" (the '-' renders as a 0)
        ctx.r15 = static_cast<uint32_t>(v);
    }
    int64_t mag = v < 0 ? -static_cast<int64_t>(v) : v;
    RecordDigits(mag);
    if (mag >= 1000000 && g_largeLogged.fetch_add(1) < 20)
        logger::Info("DamageNumbers: large damage number {}{}", v, g_forceOn ? " (forced by test)" : "");
}
}  // namespace

void Install() {
    g_guardOn = !config::GetBool(L"Test", L"DisableCrashGuard", false);
    uintptr_t evictStep = memory::Resolve(patches::kDmgEvictStep);
    if (uintptr_t at = evictStep ? memory::Resolve(patches::kDmgAfterEvict) : 0) {
        g_evictPath = evictStep;
        g_afterEvictHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnAfterEvict);
        if (g_afterEvictHook)
            logger::Info("DamageNumbers: live limit at {:#x} (evict -> {:#x})", at, g_evictPath);
        else
            logger::Info("DamageNumbers: failed to hook {} at {:#x}", patches::kDmgAfterEvict.name, at);
    }
    int failEvery = config::GetInt(L"Test", L"FailDamageNumbers", 0);
    g_failEvery = failEvery > 0 ? static_cast<unsigned>(failEvery) : 0;
    g_forceValue = config::GetInt(L"Test", L"ForceDamage", 0);
    g_forceOn = g_forceValue != 0;
    // Guards are always installed so the menu can switch them on and off; Enabled is checked at runtime.
    if (!g_guardOn) logger::Write("DamageNumbers TEST MODE: crash guard disabled");
    if (g_failEvery)
        logger::Info("DamageNumbers TEST MODE: failing every {} damage number(s), guard {}", g_failEvery,
                     g_guardOn ? "ON" : "OFF (expect a crash)");
    if (g_forceOn)
        logger::Info("DamageNumbers TEST MODE: every damage number shows {}, guard {}", g_forceValue,
                     g_guardOn ? "ON" : "OFF");

    if (uintptr_t at = memory::Resolve(patches::kDmgValue)) {
        g_valueHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnValue);
        if (!g_valueHook) logger::Info("DamageNumbers: failed to hook {} at {:#x}", patches::kDmgValue.name, at);
    }
    for (auto& g : g_guards) {
        uintptr_t at = memory::Resolve(g.spec);
        if (!at) {
            logger::Info("DamageNumbers: guard {} skipped", g.spec.name);
            continue;
        }
        g.skipTo = at + g.spec.skipOffset;
        g.hook = safetyhook::create_mid(reinterpret_cast<void*>(at), g.callback);
        if (g.hook)
            logger::Info("DamageNumbers: guard {} at {:#x} (skip -> {:#x})", g.spec.name, at, g.skipTo);
        else
            logger::Info("DamageNumbers: failed to hook {} at {:#x}", g.spec.name, at);
    }
}
}  // namespace fixes::damagenumbers
