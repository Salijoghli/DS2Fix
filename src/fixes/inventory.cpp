// Inventory size (see inventory.h).
//
// Where the cap lives (Darksiders2.exe v1.0 Steam):
//   Container: +0x10 Name, +0x18 NumSlots (int; the constructor sets 1000), +0x30 Item** items, +0x38 count.
//   Death's script (scripts.obsp) does getInventory().getContainer("PrimaryWeapon").NumSlots = 21, and the same
//   for SecondaryWeapon, Shoulder, BodyArmor, Gauntlet, Boot and Talisman. No other script or native code reads it.
//   Container::canAddItem (0x1405FF770) - used by Container::addItem (0x1405FFA9C, behind Inventory::addItem
//   0x140600B10) and by the pickup test (0x14060098C, failure fires the item's onPickupFailed and Death's
//   "inventory full" emote) - first calls item vtable slot 0x460, canAddTo(item, container):
//     Item::canAddTo 0x1405C2600 (every non-stacking item): count < NumSlots
//     stackable items 0x140667478: an existing stack checks its quantity, otherwise count < NumSlots.
//   Both are hooked (patches::kItemCanAddTo, kStackCanAddTo) and allow NumSlots + 21 (3 more grid rows of 7: 42
//   visible items; the armor containers' NumSlots 22 counts their hidden base item) via inventorylogic::HasRoom.
//   Containers the script doesn't size (NumSlots 1000) are left alone.
//
// The inventory screen needs nothing else: its list builder (updateInventoryItems, 0x1401A2548) lists every item of
// the category's containers, with no NumSlots cap, leaving out only items whose description hides them (+0x279 clear)
// and, in categories flagged so (+0x45), every item of the container's base class (Death's description +0x258 maps
// container name -> class: the armor categories' hidden base item). The item actions (doItemAction 0x1401A2F84:
// equip, drop, ...; getItemDetails) and the merchant's list (0x14024D6FC) take items by container index through
// Container::getItemAt (0x1406004F4), which checks the index against the item count only.
//
// Save format (writer 0x1402C56B0, reader 0x1402C5A6C): per container its name, u32 NumSlots, u32 item count and the
// items. The reader builds each container from the saved NumSlots and appends all saved items (it reserves `count`
// entries; no slot check, no fixed-size array). So a save with more items loads in the unmodified game too.

#include "fixes/inventory.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "inventorylogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::inventory {
namespace {
constexpr int kNumSlots = 0x18;  // Container::NumSlots
constexpr int kCount = 0x38;     // Container: item count

SafetyHookMid g_itemHook, g_stackHook;
uintptr_t g_itemRet = 0, g_stackAfter = 0;
std::atomic<unsigned> g_raised{0};
std::atomic<bool> g_loggedRaise{false};

// The game's count < NumSlots, with DS2Fix's 3 extra rows. SEH only: the container comes from the game's own call.
bool Fits(uintptr_t container) {
    __try {
        int numSlots = *reinterpret_cast<const int*>(container + kNumSlots);
        int count = *reinterpret_cast<const int*>(container + kCount);
        bool fits = inventorylogic::HasRoom(count, numSlots);
        if (fits && count >= numSlots) {
            g_raised.fetch_add(1, std::memory_order_relaxed);
            if (!g_loggedRaise.exchange(true))
                logger::Info("Inventory: first item beyond the game's size: container has {} items, NumSlots {}, "
                             "DS2Fix allows {}",
                             count, numSlots, inventorylogic::EffectiveSlots(numSlots));
        }
        return fits;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnItemCanAddTo(SafetyHookContext& ctx) {  // entry of Item::canAddTo; rdx = container
    ctx.rax = (ctx.rax & ~uintptr_t{0xFF}) | (Fits(ctx.rdx) ? 1 : 0);
    ctx.rip = g_itemRet;
}

void OnStackCanAddTo(SafetyHookContext& ctx) {  // no stack yet; rdi = container, result in dil
    ctx.rdi = (ctx.rdi & ~uintptr_t{0xFF}) | (Fits(ctx.rdi) ? 1 : 0);
    ctx.rip = g_stackAfter;
}

bool Hook(SafetyHookMid& hook, const PatchSpec& spec, safetyhook::MidHookFn fn, uintptr_t& skip) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) return false;
    skip = at + spec.skipOffset;
    hook = safetyhook::create_mid(reinterpret_cast<void*>(at), fn);
    if (!hook) logger::Info("Inventory: failed to hook {} at {:#x}", spec.name, at);
    return static_cast<bool>(hook);
}
}  // namespace

void Reload() {}  // the size is fixed; kept only while the old settings row still calls it

void Install() {
    bool item = Hook(g_itemHook, patches::kItemCanAddTo, &OnItemCanAddTo, g_itemRet);
    bool stack = Hook(g_stackHook, patches::kStackCanAddTo, &OnStackCanAddTo, g_stackAfter);
    if (item && stack)
        logger::Info("Inventory: installed, {} slots per gear category (game: {})", inventorylogic::kSlots,
                     inventorylogic::kGameSlots);
    else if (item || stack)
        logger::Info("Inventory: only partly installed (item check {}, stackable check {}); some items keep the game's "
                     "size", item ? "ok" : "missing", stack ? "ok" : "missing");
    else
        logger::Write("Inventory: not installed, the game's 21 slots per category stay");
}

int Slots() { return inventorylogic::kSlots; }
int EffectiveSlots(int numSlots) { return inventorylogic::EffectiveSlots(numSlots); }
bool Installed() { return g_itemHook && g_stackHook; }
unsigned RaisedCount() { return g_raised.load(std::memory_order_relaxed); }
}  // namespace fixes::inventory
