// Soul Splitter split: a shorter split frame.
//
// Each split is one long frame (~33 ms of game work). How the game splits (splitApart, 0x1404EFA08): it looks up the
// soul class's template and builds the two souls with 0x1404EF868. Per soul: the template is instantiated, the soul is
// added to the world (0x14095E7B4, which runs Death's world setup 0x1406D5C6C -> 0x14049D5D8), then Death's Inventory
// is deep-copied onto it (0x1404EF630) and added. Rejoining frees the souls (under 1 ms); every split builds them again.
//
// Part of the world setup is the body's "store player data" (vtable slot 0x748): a split soul forwards it to Death
// (0x1406DA8E4, body +0xE24 bit 0), and Death's store (0x1406DA90C -> 0x1404A19E4) deep-copies his Inventory,
// QuestComponent and GiftComponent into the player record (~8 ms). The game stores the same, unchanged Death once more
// right after the split, in the same frame (0x1404A19E4 through the record's vtable). Who reads the copies (a hardware
// read watch for a play session with splits, rejoins, the menu and two map loads, and the 101 call sites of the record
// accessor read statically): only the save writer (0x1403C7F90) and the map-load paths, which come after a store.
//
// Fix: hooks on splitApart (patches::kSplitApart), the store (patches::kStorePlayerData) and a mid hook in the store's
// body (patches::kStoreGiltAdd). smallfix::SplitStoreDefer (unit tested) decides:
//   F2 "Soul Splitter: Death's data stored after the split" (on): no store inside the split; if no store came by the
//     frame after, one catch-up store runs then.
//   F2 "Soul Splitter: Death's data stored once per split" (on, used when the first is off): the first store of the
//     split runs, a second store of the same body is skipped.
// The store's one effect that is not a copy: the gilt of pickups still flying to Death (MonsterFlySplineManager list,
// patches::kStoreFlyList) is added to the player's gilt. A skipped store's add is replayed at once (the same sum, read
// the same way), and the catch-up store's own add is held back, so gilt changes exactly as with the game's stores.
// Outside a split nothing changes.

#include "fixes/splitstore.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smallfixlogic.h"
#include "testinput.h"

namespace fixes::splitstore {
namespace {
constexpr int kPlayerData = 0xE18;  // body: the player data the split bodies share (the store returns it in rax)
constexpr int kGilt = 0x30;         // player data: gilt (cheats::PlayerDataObject)

SafetyHookInline g_splitHook;
SafetyHookInline g_storeHook;
SafetyHookMid g_addHook;
std::atomic<bool> g_once{true}, g_defer{true};
smallfix::SplitStoreDefer g_state;  // game thread only
bool g_holdAdd = false;             // the catch-up store's gilt add is held back
uintptr_t g_flyClass = 0, g_flyLookup = 0;
std::atomic<int> g_skipped{0}, g_catchUps{0}, g_replayed{0};
int g_splits = 0;
std::atomic<DWORD> g_gameThread{0};  // the thread splits run on (the game thread)

using LookupFn = uintptr_t*(__fastcall*)(uintptr_t list, uintptr_t* holder, uintptr_t cls);

// The gilt the store would add now for `body`: pickups in flight in its world, category 0 (as 0x1404A1A9D does).
int32_t FlyingGilt(uintptr_t body, int* pickups) {
    *pickups = -1;
    if (!g_flyClass || !g_flyLookup) return 0;
    constexpr int kMax = 64;
    int32_t cats[kMax];
    float vals[kMax];
    int n = 0;
    uintptr_t holder = 0;
    __try {
        uintptr_t world = *reinterpret_cast<uintptr_t*>(body + 0x58);
        if (!world) return 0;
        uintptr_t* h = reinterpret_cast<LookupFn>(g_flyLookup)(world + 0x170, &holder, g_flyClass);
        uintptr_t comp = h ? *h : 0;
        if (comp) {
            int cnt = *reinterpret_cast<int*>(comp + 0xD8);
            *pickups = cnt;
            auto* arr = *reinterpret_cast<uintptr_t**>(comp + 0xD0);
            int32_t sum = 0;
            for (int i = 0; i < cnt; ++i) {
                if (n == kMax) {  // more than fit: fold what we have
                    sum += smallfix::FlyingGilt(cats, vals, n);
                    n = 0;
                }
                cats[n] = *reinterpret_cast<int32_t*>(arr[i] + 0x108);
                vals[n] = *reinterpret_cast<float*>(arr[i] + 0x90);
                ++n;
            }
            sum += smallfix::FlyingGilt(cats, vals, n);
            n = sum;
        } else {
            n = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = 0;
    }
    if (holder && _InterlockedDecrement(reinterpret_cast<volatile long*>(holder + 8)) == 0) {
        *reinterpret_cast<uint32_t*>(holder + 8) = 0xdeaddead;
        auto vt = *reinterpret_cast<uintptr_t**>(holder);
        reinterpret_cast<void(__fastcall*)(uintptr_t, int)>(vt[0])(holder, 1);
    }
    return n;
}

// Returns the number of pickups in flight (-1: the list wasn't found).
int ReplayGilt(void* body) {
    int pickups = -1;
    int32_t gilt = FlyingGilt(reinterpret_cast<uintptr_t>(body), &pickups);
    if (!gilt) return pickups;
    auto* pd = static_cast<char*>(cheats::PlayerDataObject());
    if (!pd) return pickups;
    __try {
        *reinterpret_cast<int32_t*>(pd + kGilt) += gilt;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return pickups;
    }
    int n = g_replayed.fetch_add(1) + 1;
    if (n <= 10 || n % 100 == 0)
        logger::Info("SplitStore: {} gilt of pickups in flight credited as the skipped store would ({}x)", gilt, n);
    return pickups;
}

uintptr_t __fastcall SplitApartDetour(void* splitter, void* where) {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_state.Enter();
    LARGE_INTEGER q0, q1, fq;
    QueryPerformanceCounter(&q0);
    uintptr_t r = g_splitHook.call<uintptr_t>(splitter, where);
    QueryPerformanceCounter(&q1);
    g_state.Leave(framelimiter::Frame());
    if (g_state.depth == 0) {
        ++g_splits;
        if (g_splits <= 5 || g_splits % 50 == 0 || testinput::Active()) {  // every split in a test session
            QueryPerformanceFrequency(&fq);
            logger::Info("SplitStore: split #{} took {:.1f} ms (Death's data stored {})", g_splits,
                         1000.0 * (q1.QuadPart - q0.QuadPart) / fq.QuadPart,
                         g_defer.load() ? "after the split" : g_once.load() ? "once" : "per soul, as the game");
        }
    }
    return r;
}

uintptr_t __fastcall StoreDetour(void* body) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return g_storeHook.call<uintptr_t>(body);
    if (!g_state.Skip(body, g_defer.load(std::memory_order_relaxed), g_once.load(std::memory_order_relaxed)))
        return g_storeHook.call<uintptr_t>(body);
    int pickups = ReplayGilt(body);
    int n = g_skipped.fetch_add(1) + 1;
    if (n <= 3 || n % 100 == 0)
        logger::Info("SplitStore: Soul Splitter split: Death's data not copied inside the split ({}x; {} pickups in "
                     "flight)", n, pickups);
    // The store returns the body's player data pointer in rax (its last load); keep that for the caller.
    uintptr_t pd = 0;
    __try {
        pd = *reinterpret_cast<uintptr_t*>(static_cast<uint8_t*>(body) + kPlayerData);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        pd = 0;
    }
    return pd;
}

void OnGiltAdd(safetyhook::Context& ctx) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (g_holdAdd) ctx.r15 = 0;  // replayed when the stores were skipped
    g_state.StoreRan();
}

void OnTick() {
    const void* body = g_state.CatchUp(framelimiter::Frame());
    if (!body) return;
    if (framelimiter::Loading() || !memory::LooksLikeObject(body)) {
        logger::Info("SplitStore: catch-up store dropped (loading or the body is gone)");
        return;
    }
    g_holdAdd = true;
    g_storeHook.call<uintptr_t>(const_cast<void*>(body));
    g_holdAdd = false;
    int n = g_catchUps.fetch_add(1) + 1;
    if (n <= 3 || n % 100 == 0)
        logger::Info("SplitStore: no store of the game's after the split: Death's data stored a frame later ({}x)", n);
}
}  // namespace

bool Enabled() { return g_once.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    g_once.store(on, std::memory_order_relaxed);
    logger::Info("SplitStore: Death's data stored once per split {}", on ? "on" : "off (the game's: once per soul)");
}
bool DeferEnabled() { return g_defer.load(std::memory_order_relaxed); }
void SetDeferEnabled(bool on) {
    g_defer.store(on, std::memory_order_relaxed);
    logger::Info("SplitStore: Death's data stored after the split {}", on ? "on" : "off");
}

int Splits() { return g_splits; }

void Install() {
    uintptr_t split = memory::Resolve(patches::kSplitApart);
    uintptr_t store = memory::Resolve(patches::kStorePlayerData);
    uintptr_t add = memory::Resolve(patches::kStoreGiltAdd);
    uintptr_t fly = memory::Resolve(patches::kStoreFlyList);
    if (!split || !store || !add || !fly) {
        logger::Info("SplitStore: NOT installed ({} not found)",
                     !split ? patches::kSplitApart.name
                     : !store ? patches::kStorePlayerData.name
                     : !add   ? patches::kStoreGiltAdd.name
                              : patches::kStoreFlyList.name);
        return;
    }
    g_flyClass = memory::RelTarget(fly, 3, 7);        // lea r8, [rip + class]
    g_flyLookup = memory::RelTarget(fly + 11, 1, 5);  // call lookup
    g_addHook = safetyhook::create_mid(reinterpret_cast<void*>(add), &OnGiltAdd);
    hooks::Inline(g_storeHook, reinterpret_cast<void*>(store), reinterpret_cast<void*>(&StoreDetour));
    hooks::Inline(g_splitHook, reinterpret_cast<void*>(split), reinterpret_cast<void*>(&SplitApartDetour));
    if (g_storeHook && g_splitHook && g_addHook) {
        framelimiter::AddTickListener(OnTick);
        logger::Info("SplitStore: installed (Soul Splitter: Death's data copied after the split, not inside it)");
    } else {
        g_splitHook = {};
        g_storeHook = {};
        g_addHook = {};
        logger::Info("SplitStore: NOT installed (hook failed)");
    }
}
}  // namespace fixes::splitstore
