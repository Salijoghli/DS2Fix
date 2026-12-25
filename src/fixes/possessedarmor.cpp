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
//     rarity (EquippableItem::getName), which armor doesn't have: the name was empty. It gets its generated name with
//     "Possessed" in front, as the game's own ("Possessed Mace"); the inventory turns that into the red "... (Possessed)" as for weapons.

#include "fixes/possessedarmor.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/appearance.h"
#include "fixes/cutweapons.h"
#include "fixes/itemhelp.h"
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
SafetyHookMid g_rollHook, g_nameHook, g_nameEndHook;
using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
thread_local void* t_naming = nullptr;  // possessed armor whose name is being made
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
    if ((ctx.rax & 0xFF) && pa::IsArmor(appearance::SlotOf(reinterpret_cast<void*>(ctx.rdi)))) {
        ctx.rax &= ~uintptr_t{0xFF};
        t_naming = reinterpret_cast<void*>(ctx.rdi);
    }
}

void SwapName(uint64_t* name, const char* text) {
    __try {
        uint64_t made = 0;
        g_nameCtor(&made, text, false);
        std::swap(*name, made);
        g_nameDtor(&made);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void OnNameEnd(safetyhook::Context& ctx) {  // rbx -> the finished Name, rdi = the item
    if (!t_naming) return;
    bool ours = std::exchange(t_naming, nullptr) == reinterpret_cast<void*>(ctx.rdi);
    const char* text = ours && ctx.rbx ? itemhelp::NameString(reinterpret_cast<void*>(ctx.rbx)) : nullptr;
    if (!text) return;
    // The generator makes a text key per combination ("$Item.Armor.Pre3Rank4.FeetType3.Suf0"): its text in the game's language.
    std::string made = *text == '$' ? cutweapons::Localize(text) : text;
    if (std::string name = pa::Name(made); !name.empty()) SwapName(reinterpret_cast<uint64_t*>(ctx.rbx), name.c_str());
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
    g_nameCtor = reinterpret_cast<NameCtor_t>(memory::Resolve(patches::kNameCtor));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind))
        if (*reinterpret_cast<const uint8_t*>(site + 0xB9) == 0xE8) g_nameDtor = reinterpret_cast<NameDtor_t>(memory::RelTarget(site + 0xB9, 1, 5));
    if (auto* end = reinterpret_cast<uint8_t*>(name + patches::kPossessedNameEnd);
        g_nameHook && g_nameCtor && g_nameDtor && end[0] == 0x48 && end[1] == 0x8B && end[2] == 0xC3)
        g_nameEndHook = safetyhook::create_mid(end, &OnNameEnd);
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
                 g_nameEndHook ? "on" : g_nameHook ? "without \"Possessed\"" : "NOT hooked");
}
}  // namespace fixes::possessedarmor
