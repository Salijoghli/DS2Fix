// Possessed armor (see possessedarmor.h; rules in possessedarmorlogic.h).
//
// The game has all of it but the drop. Its item creation (0x14059A87C) ends with: can this item be possessed (0x14059F978:
// equippable, not usable, not legendary, container PrimaryWeapon or SecondaryWeapon)? Then it becomes possessed when Death
// wears the Demonheart talisman and the item is Common, or when a roll hits the loot table's PossessionChance; possessItem
// (0x14059FB48) gives it its level, its cap and stats that grow with it. The sacrifice screen, the level-ups, the red
// frame and the save work with any item that has them.
//   - The test (inline hook) also says yes to armor. So Demonheart counts for armor as it does for weapons.
//   - The chance (mid hook before the table's value is read): armor entries have none, they get the Weapons table's.
//   - The name (always on: such armor stays in the save when the setting is off): a possessed item gets the name for its
//     rarity (EquippableItem::getName), which armor doesn't have: the name was empty. It keeps its generated name.

#include "fixes/possessedarmor.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <format>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/appearance.h"
#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "possessedarmorlogic.h"

namespace fixes::possessedarmor {
namespace {
namespace pa = ::possessedarmor;
using Test_t = bool(__fastcall*)(void*);
using Rarity_t = int(__fastcall*)(void*);

SafetyHookInline g_testHook;
SafetyHookMid g_rollHook, g_nameHook;
Rarity_t g_rarity = nullptr;  // the item's own, else its description's (0x1405C389C)
std::atomic<bool> g_on{false}, g_ready{false};
std::atomic<int> g_testChance{-1};
std::atomic<unsigned> g_rolled{0}, g_withChance{0};

int RarityRaw(void* item) {
    __try {
        return g_rarity(item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool __fastcall TestDetour(void* item) {
    bool game = g_testHook.call<bool>(item);
    if (game || !item || !g_on.load(std::memory_order_relaxed)) return game;
    int slot = appearance::SlotOf(item);
    return pa::IsArmor(slot) && pa::CanPossess(false, true, slot, RarityRaw(item));
}

void* RolledItemRaw(uintptr_t r15) {
    __try {
        return *reinterpret_cast<void**>(r15);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void OnRoll(safetyhook::Context& ctx) {  // at `mov edx, [rbp+188h]` (the table's chance); r15 -> the new item
    if (!g_on.load(std::memory_order_relaxed)) return;
    void* item = RolledItemRaw(ctx.r15);
    int slot = item ? appearance::SlotOf(item) : -1;
    if (!pa::IsArmor(slot)) return;
    int& chance = *reinterpret_cast<int*>(ctx.rbp + patches::kPossessionRollChance);
    int table = chance;
    chance = pa::Chance(true, slot, table, g_testChance.load(std::memory_order_relaxed));
    ++g_rolled;
    if (chance > 0) ++g_withChance;
}

void OnName(safetyhook::Context& ctx) {  // at `test al, al` after "is it possessed"; rdi = the item
    if ((ctx.rax & 0xFF) && pa::IsArmor(appearance::SlotOf(reinterpret_cast<void*>(ctx.rdi)))) ctx.rax &= ~uintptr_t{0xFF};
}
}  // namespace

bool Enabled() { return g_on.load() && g_ready.load(); }

void Reload() {
    bool on = config::GetBool(L"Loot", L"PossessedArmor", false);
    if (g_on.exchange(on) != on) logger::Info("PossessedArmor: {}", on ? "on: armor can drop possessed" : "off");
}

void SetTestChance(int percent) { g_testChance = percent; }

std::string Counts() { return std::format("{} armor pieces rolled, {} with a chance", g_rolled.load(), g_withChance.load()); }

void Install() {
    uintptr_t possess = memory::Resolve(patches::kPossessItem), roll = memory::Resolve(patches::kPossessionRoll);
    uintptr_t name = memory::Resolve(patches::kPossessedName);
    if (name) g_nameHook = safetyhook::create_mid(reinterpret_cast<void*>(name), &OnName);
    uintptr_t test = 0;
    if (possess && *reinterpret_cast<const uint8_t*>(possess + patches::kPossessItemTestCall) == 0xE8)
        test = memory::RelTarget(possess + patches::kPossessItemTestCall, 1, 5);
    // In the test: `mov rcx, rbx; call rarity; cmp eax, 4` at +0xA3.
    if (test && *reinterpret_cast<const uint8_t*>(test + 0xA6) == 0xE8)
        g_rarity = reinterpret_cast<Rarity_t>(memory::RelTarget(test + 0xA6, 1, 5));
    if (test && roll && g_rarity && hooks::Inline(g_testHook, reinterpret_cast<void*>(test), &TestDetour)) {
        g_rollHook = safetyhook::create_mid(reinterpret_cast<void*>(roll), &OnRoll);
        g_ready = static_cast<bool>(g_rollHook);
    }
    Reload();
    logger::Info("PossessedArmor: {} ({}), names {}", g_ready ? "installed" : "NOT installed", g_on ? "on" : "off",
                 g_nameHook ? "on" : "NOT hooked");
}
}  // namespace fixes::possessedarmor
