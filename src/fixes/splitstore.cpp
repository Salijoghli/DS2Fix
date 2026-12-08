// Soul Splitter split: a shorter split frame.
//
// Each split is one long frame (40-45 ms of game work). How the game splits (splitApart, 0x1404EFA08): it looks up the
// soul class's template and builds the two souls with 0x1404EF868. Per soul: the template is instantiated (cheap),
// the soul gets Death's player data and is bound to the world (vtable +0x1B0: Death's world setup, 0x1406D5C6C), then
// Death's Inventory is deep-copied onto it (0x1404EF630: the clone 0x1400BD9E0 walks the whole item tree, every item
// and its parts allocated anew) and added to it. Rejoining frees the souls (under 1 ms); every split builds them again.
//
// Part of binding a body to the world (0x14049D5D8) is its "store player data" (vtable slot 0x748): a split soul
// forwards it to Death (0x1406DA8E4, body +0xE24 bit 0), and Death's store (0x1406DA90C -> 0x1404A19E4) deep-copies
// his Inventory, QuestComponent and GiftComponent into the game app's player record (the data carried across map
// loads; its getter 0x1404A22E0 stores again before every read). So every split copied the same Death into the record
// twice, back to back: ~5 ms of the split frame for a copy that the next one replaces with the same content.
//
// Fix: hooks on splitApart (patches::kSplitApart) and the store (patches::kStorePlayerData). Inside one split the first
// store runs as in the game; a second store of the same body is skipped (smallfix::SplitStoreOnce, unit tested).
// Outside a split nothing changes. F2 Dev > Testing "Soul Splitter: Death's data stored once per split".

#include "fixes/splitstore.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smallfixlogic.h"

namespace fixes::splitstore {
namespace {
constexpr int kPlayerData = 0xE18;  // body: the player data the split bodies share (the store returns it in rax)

SafetyHookInline g_splitHook;
SafetyHookInline g_storeHook;
std::atomic<bool> g_enabled{true};
thread_local smallfix::SplitStoreOnce t_once;
std::atomic<int> g_skipped{0};

uintptr_t __fastcall SplitApartDetour(void* splitter, void* where) {
    t_once.Enter();
    uintptr_t r = g_splitHook.call<uintptr_t>(splitter, where);
    t_once.Leave();
    return r;
}

uintptr_t __fastcall StoreDetour(void* body) {
    if (!t_once.Skip(body, g_enabled.load(std::memory_order_relaxed))) return g_storeHook.call<uintptr_t>(body);
    int n = g_skipped.fetch_add(1) + 1;
    if (n <= 3 || n % 100 == 0)
        logger::Info("SplitStore: Soul Splitter split: Death's data already stored for this split, the second copy "
                     "skipped ({}x)", n);
    // The store returns the body's player data pointer in rax (its last load); keep that for the caller.
    uintptr_t pd = 0;
    __try {
        pd = *reinterpret_cast<uintptr_t*>(static_cast<uint8_t*>(body) + kPlayerData);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        pd = 0;
    }
    return pd;
}
}  // namespace

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    g_enabled.store(on, std::memory_order_relaxed);
    logger::Info("SplitStore: Death's data stored once per split {}", on ? "on" : "off (the game's: once per soul)");
}

void Install() {
    uintptr_t split = memory::Resolve(patches::kSplitApart);
    uintptr_t store = memory::Resolve(patches::kStorePlayerData);
    if (!split || !store) {
        logger::Info("SplitStore: NOT installed ({} not found)",
                     !split ? patches::kSplitApart.name : patches::kStorePlayerData.name);
        return;
    }
    g_storeHook = safetyhook::create_inline(reinterpret_cast<void*>(store), reinterpret_cast<void*>(&StoreDetour));
    g_splitHook = safetyhook::create_inline(reinterpret_cast<void*>(split), reinterpret_cast<void*>(&SplitApartDetour));
    if (g_storeHook && g_splitHook)
        logger::Info("SplitStore: installed (Soul Splitter: Death's data copied once per split, not once per soul)");
    else {
        g_splitHook = {};
        g_storeHook = {};
        logger::Info("SplitStore: NOT installed (hook failed)");
    }
}
}  // namespace fixes::splitstore
