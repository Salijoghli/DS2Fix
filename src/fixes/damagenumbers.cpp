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
// digit. Addresses in comments are for the v1.0 Steam exe; hooks are located by pattern.

#include "fixes/damagenumbers.h"

#include <windows.h>
#include <atomic>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"

namespace fixes::damagenumbers {
namespace {
constexpr const wchar_t* kSection = L"DamageNumbers";

struct Guard {
    const char* name;
    const char* pattern;
    ptrdiff_t hookOffset;  // from pattern start to the hooked instruction
    ptrdiff_t skipOffset;  // from the hooked instruction to the cleanup path we jump to when invalid
    safetyhook::MidHookFn callback;
    SafetyHookMid hook;
    uintptr_t skipTo = 0;
    std::atomic<unsigned> hits{0};
};

void Report(Guard& g, uintptr_t rip) {
    unsigned n = ++g.hits;
    if (n <= 10 || (n & (n - 1)) == 0)  // first 10, then powers of two
        logger::Info("DamageNumbers: blocked invalid Scaleform value at {} ({:#x}), count {}", g.name, rip, n);
}

uint64_t Read64(uintptr_t addr) { return *reinterpret_cast<const uint64_t*>(addr); }
uint32_t Read32(uintptr_t addr) { return *reinterpret_cast<const uint32_t*>(addr); }

void OnAddResult(safetyhook::Context& ctx);
void OnAttachDigit(safetyhook::Context& ctx);
void OnParent(safetyhook::Context& ctx);
void OnEvict(safetyhook::Context& ctx);

Guard g_guards[] = {
    // A: result of movie->Invoke("_root.addDamageIndicator") at 0x1402A1DFC, before arr.PushBack + Populate.
    //    Skip to 0x1402A1E22, which releases the result/args/movie.
    {"addDamageIndicator", "FF 90 60 01 00 00 49 8D 8E F8 01 00 00 48 8D 55 F0 E8", 6, 0x26, OnAddResult},
    // B: AttachMovie result for one digit at 0x1402A240E. Skip to 0x1402A2513 (free name string, next digit).
    {"AttachMovie", "48 8B 4C 24 78 48 8B 01 4C 8D 45 10 48 8B 55 88", 0, 0x105, OnAttachDigit},
    // C: result._parent at 0x1402A25CC. Skip to 0x1402A2616 (end of scaling, release Value).
    {"_parent", "66 89 9D 04 01 00 00 48 8B 4D 98 48 8B 01 4C 8D 45 30", 7, 0x4A, OnParent},
    // D: evicting the oldest number at 0x1402A1B61. Skip to 0x1402A1BD1 (release path).
    {"evict", "48 8B 4D 98 4C 8B 11 88 44 24 20 4C 8D 4D C0", 0, 0x70, OnEvict},
};

void OnAddResult(safetyhook::Context& ctx) {
    // al = Invoke() succeeded; result GFx::Value at [rbp-0x10]: +0 object interface, +8 type (mask 0x8F).
    bool ok = (ctx.rax & 0xFF) != 0 && (Read32(ctx.rbp - 8) & 0x8F) == 0x0A && Read64(ctx.rbp - 0x10) != 0;
    if (!ok) {
        Report(g_guards[0], ctx.rip);
        ctx.rip = g_guards[0].skipTo;
    }
}

void OnAttachDigit(safetyhook::Context& ctx) {
    if (Read64(ctx.rsp + 0x78) == 0) {
        Report(g_guards[1], ctx.rip);
        ctx.rbx = 0;  // the skipped path stores ebx into [rbp-0x80] as "undefined"; later code relies on it being 0
        ctx.rip = g_guards[1].skipTo;
    }
}

void OnParent(safetyhook::Context& ctx) {
    if (Read64(ctx.rbp - 0x68) == 0) {
        Report(g_guards[2], ctx.rip);
        ctx.rip = g_guards[2].skipTo;
    }
}

void OnEvict(safetyhook::Context& ctx) {
    if (Read64(ctx.rbp - 0x68) == 0) {
        Report(g_guards[3], ctx.rip);
        ctx.rip = g_guards[3].skipTo;
    }
}
}  // namespace

void Install() {
    if (!config::GetBool(kSection, L"CrashGuard", true)) {
        logger::Info("DamageNumbers: guard disabled in ini");
        return;
    }
    for (auto& g : g_guards) {
        uintptr_t p = memory::FindPattern(g.pattern);
        if (!p) {
            logger::Info("DamageNumbers: pattern for {} not found, guard skipped", g.name);
            continue;
        }
        uintptr_t at = p + g.hookOffset;
        g.skipTo = at + g.skipOffset;
        g.hook = safetyhook::create_mid(reinterpret_cast<void*>(at), g.callback);
        if (g.hook)
            logger::Info("DamageNumbers: guard {} at {:#x} (skip -> {:#x})", g.name, at, g.skipTo);
        else
            logger::Info("DamageNumbers: failed to hook {} at {:#x}", g.name, at);
    }
}
}  // namespace fixes::damagenumbers
