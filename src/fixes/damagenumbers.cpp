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
// overflowed value as 2147483647. Reproduced and verified in game with forced 10-digit values.
//
// Many hits at once (Necromancer summons, crowds): the same heap also ran out with ordinary short numbers. There is
// one HudDamageIndicator for the whole HUD, so the 5-number limit is already global; what nothing limits is how fast
// numbers are created and thrown away. Every new number past the fifth evicts the oldest, the game allows 5 new ones
// per frame, and each is several clips (the number, its holder and one per digit). Removed clips don't give their
// memory back right away, so summons hitting many enemies churn through the heap faster than it recovers. New
// numbers therefore also draw from a clip budget that refills at a steady rate (well above what Death's own attacks
// produce); while it is empty, new numbers are skipped.
//
// Always on: every part only acts when the game was about to crash.
//
// Test (developer only): an empty file DS2Fix_dmgtest in the game folder makes every damage event spawn as many
// numbers as the game allows per frame, each showing 5 digits (uimemory logs the HUD heap). If the file contains
// "nofix", the spawn budget and the UI memory extension are off, to reproduce the crash. "vanilla": nothing of this file
// and no UI memory extension, the numbers as the game makes them (a real fight without the fix).

#include "fixes/damagenumbers.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <fstream>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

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

// Redirects to the game's cleanup path for this step.
void Block(Guard& g, safetyhook::Context& ctx) {
    Report(g, ctx.rip);
    ctx.rip = g.skipTo;
}

void OnAddResult(safetyhook::Context& ctx) {
    // al = Invoke() succeeded; result GFx::Value at [rbp-0x10]: +0 object interface, +8 type (mask 0x8F).
    bool ok = (ctx.rax & 0xFF) != 0 && (Read32(ctx.rbp - 8) & 0x8F) == 0x0A && Read64(ctx.rbp - 0x10) != 0;
    if (!ok) Block(g_guards[0], ctx);
}

void OnAttachDigit(safetyhook::Context& ctx) {
    if (Read64(ctx.rsp + 0x78) == 0) {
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

int RecordDigits(int64_t mag) {
    int d = 1;
    while (mag >= 10) mag /= 10, ++d;
    g_recentDigits[g_recentPos.fetch_add(1) % kGameMaxLive] = d;
    return d;
}

int MaxLive() {
    int digits = 1;
    for (auto& d : g_recentDigits) digits = (std::max)(digits, d.load());
    return std::clamp(kDigitBudget / digits, 1, kGameMaxLive);
}

// After the spawn's evict-oldest step (r14 = HudDamageIndicator, [r14+0x200] = live count). If more numbers are
// alive than the digit budget allows, run the evict step again (bounded, in case it can't find one to remove).
void OnAfterEvict(safetyhook::Context& ctx) {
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

// Spawn budget, in clips: a number costs its digits plus 2 (the number clip and its holder). The burst allowance is
// a full screen of the game's own limit (5 numbers of 5 digits); the refill covers several hits a second from
// Death's attacks, so only many sources hitting at once run it dry. HUD thread only, like the spawn itself.
constexpr double kClipBurst = 5 * (5 + 2);
constexpr double kClipsPerSecond = 50;
double g_clips = kClipBurst;
std::chrono::steady_clock::time_point g_clipsTime{};
SafetyHookMid g_spawnCapHook;
uintptr_t g_spawnSkip = 0;
unsigned g_skipped = 0;
bool g_budgetOn = true;  // test "nofix" turns it off

// Test mode (DS2Fix_dmgtest): see the top of the file.
constexpr int kTestSpawnsPerEvent = 5;  // the game's per-frame cap; extra calls past it return at once
bool g_test = false;
bool g_vanilla = false;
SafetyHookInline g_spawnHook;

void OnSpawnCap(safetyhook::Context& ctx) {
    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - g_clipsTime).count();
    g_clipsTime = now;
    g_clips = (std::min)(kClipBurst, g_clips + dt * kClipsPerSecond);
    if (g_clips > 0 || !g_budgetOn) return;
    unsigned n = ++g_skipped;
    if (n <= 5 || (n & (n - 1)) == 0)
        logger::Info("DamageNumbers: many hits at once, skipping new numbers for a moment ({} skipped so far)", n);
    ctx.rip = g_spawnSkip;
}

void Charge(int digits) { g_clips -= digits + 2; }

void __fastcall TestSpawnDetour(void* indicator, void* rdx, void* event) {
    for (int i = 0; i < kTestSpawnsPerEvent; ++i) g_spawnHook.call<void>(indicator, rdx, event);
}

// Damage value about to be formatted (r15d = (int)round(event->damage)): feeds the live limit and the spawn
// budget, fixes the overflowed value, and logs huge numbers so a crash report can be tied to them.
SafetyHookMid g_valueHook;
std::atomic<unsigned> g_largeLogged{0};

void OnValue(safetyhook::Context& ctx) {
    if (g_test) ctx.r15 = 88888;  // 5 digits: the top of the game's normal range, where the live limit is unchanged
    int32_t v = static_cast<int32_t>(ctx.r15);
    if (v == INT32_MIN) {
        v = INT32_MAX;  // overflowed huge damage; otherwise drawn as "02147483648" (the '-' renders as a 0)
        ctx.r15 = static_cast<uint32_t>(v);  // r15d write zero-extends, as cvttss2si did
    }
    int64_t mag = v < 0 ? -static_cast<int64_t>(v) : v;
    Charge(RecordDigits(mag));
    if (mag >= 1000000 && g_largeLogged.fetch_add(1) < 20)
        logger::Info("DamageNumbers: large damage number {}", v);
}
}  // namespace

unsigned Skipped() { return g_skipped; }
bool TestNoFix() { return g_vanilla || (g_test && !g_budgetOn); }

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_dmgtest";
    if (GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::string text;
        std::getline(std::ifstream(flag), text);
        if (text.find("vanilla") != std::string::npos) {
            g_vanilla = true;
            logger::Write("DamageNumbers TEST MODE: vanilla, the damage number and UI memory fixes are OFF (expect a crash)");
            return;
        }
        g_test = true;
        g_budgetOn = text.find("nofix") == std::string::npos;
        if (uintptr_t at = memory::Resolve(patches::kDmgSpawn))
            hooks::Inline(g_spawnHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&TestSpawnDetour));
        logger::Info("DamageNumbers TEST MODE: {} numbers per damage event, all 5 digits, spawn budget {}{}",
                     kTestSpawnsPerEvent, g_budgetOn ? "ON" : "OFF (expect a crash)",
                     g_spawnHook ? "" : " - spawn hook FAILED");
    }
    if (uintptr_t at = memory::Resolve(patches::kDmgSpawnCap)) {
        g_spawnSkip = at + patches::kDmgSpawnCap.skipOffset;
        g_spawnCapHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnSpawnCap);
        if (g_spawnCapHook)
            logger::Info("DamageNumbers: spawn budget at {:#x} (skip -> {:#x})", at, g_spawnSkip);
        else
            logger::Info("DamageNumbers: failed to hook {} at {:#x}", patches::kDmgSpawnCap.name, at);
    }
    uintptr_t evictStep = memory::Resolve(patches::kDmgEvictStep);
    if (uintptr_t at = evictStep ? memory::Resolve(patches::kDmgAfterEvict) : 0) {
        g_evictPath = evictStep;
        g_afterEvictHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnAfterEvict);
        if (g_afterEvictHook)
            logger::Info("DamageNumbers: live limit at {:#x} (evict -> {:#x})", at, g_evictPath);
        else
            logger::Info("DamageNumbers: failed to hook {} at {:#x}", patches::kDmgAfterEvict.name, at);
    }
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
