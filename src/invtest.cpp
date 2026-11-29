// Inventory size test probe (see invtest.h).
//
// Game functions, all found through existing patch specs (no new addresses): getPlayer (kGetPlayer),
// getInventory (kInventoryFind +7), class->createInstance (class vtable +0x30) and castToItem (kItemCreate +64),
// Inventory::addItem (kInventoryAdd +30), Container::removeItem (kContainerRemove +0xA7), Name -> C string
// (kItemListEntry + kItemListEntryCStrCall). Inventory: +0x18 Container**, +0x20 count. Container: see
// fixes/inventory.cpp. An object's class: vtable +8.

#include "invtest.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/inventory.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace invtest {
namespace {
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using CastItem_t = void**(__fastcall*)(void**, void**);
using CreateInstance_t = void**(__fastcall*)(void*, void**, void*);
using GetClass_t = void*(__fastcall*)(void*);
using ItemOp_t = void(__fastcall*)(void*, void**);  // (inventory or container, Handle* item), reference consumed
using CStr_t = const char*(__fastcall*)(const void*);

GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
CastItem_t g_castItem = nullptr;
ItemOp_t g_invAdd = nullptr, g_containerRemove = nullptr;
CStr_t g_cstr = nullptr;
bool g_logOnly = false;

constexpr int kInvContainers = 0x18, kInvCount = 0x20;
constexpr int kName = 0x10, kNumSlots = 0x18, kItems = 0x30, kCount = 0x38;
constexpr int kMaxContainers = 64, kMaxAdd = 16;

struct Info {
    void* container;
    char name[48];
    int numSlots, count;
    void* first;  // first item, the class the test copies
};

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

// ---- SEH-only helpers (no C++ objects with destructors in here)
void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void* Inventory() {
    __try {
        void* player = g_getPlayer(nullptr);
        if (!player) return nullptr;
        void* inv = nullptr;
        g_getInventory(player, &inv);
        return inv;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ReadContainers(void* inventory, Info* out) {
    int n = 0;
    __try {
        auto* inv = static_cast<char*>(inventory);
        int total = *reinterpret_cast<int*>(inv + kInvCount);
        void** list = total > 0 ? *reinterpret_cast<void***>(inv + kInvContainers) : nullptr;
        for (int i = 0; i < total && n < kMaxContainers; ++i) {
            auto* c = static_cast<char*>(list[i]);
            if (!c) continue;
            Info& x = out[n++];
            x.container = c;
            const char* name = g_cstr ? g_cstr(c + kName) : nullptr;
            strncpy_s(x.name, name ? name : "?", _TRUNCATE);
            x.numSlots = *reinterpret_cast<int*>(c + kNumSlots);
            x.count = *reinterpret_cast<int*>(c + kCount);
            void** items = *reinterpret_cast<void***>(c + kItems);
            x.first = x.count > 0 && items ? items[0] : nullptr;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

int Count(void* container) {
    __try {
        return *reinterpret_cast<int*>(static_cast<char*>(container) + kCount);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// A fresh instance of `item`'s class, with one reference held by the caller (nullptr on failure).
void* CreateLike(void* item) {
    __try {
        void* cls = VFunc<GetClass_t>(item, 8)(item);
        if (!cls) return nullptr;
        void* created = nullptr;
        VFunc<CreateInstance_t>(cls, 0x30)(cls, &created, nullptr);
        void* out = nullptr;
        g_castItem(&out, &created);
        Release(created);
        return out;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool Apply(ItemOp_t fn, void* target, void* item) {
    __try {
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));  // consumed
        void* arg = item;
        fn(target, &arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Takes `item` out of whichever container holds it (the safety net when an add didn't land where expected).
// Returns the number of containers it was removed from.
int RemoveEverywhere(void* inventory, void* item) {
    int removed = 0;
    __try {
        auto* inv = static_cast<char*>(inventory);
        int total = *reinterpret_cast<int*>(inv + kInvCount);
        void** list = total > 0 ? *reinterpret_cast<void***>(inv + kInvContainers) : nullptr;
        for (int i = 0; i < total && i < kMaxContainers; ++i) {
            auto* c = static_cast<char*>(list[i]);
            if (!c) continue;
            int count = *reinterpret_cast<int*>(c + kCount);
            void** items = *reinterpret_cast<void***>(c + kItems);
            for (int k = 0; k < count && items; ++k)
                if (items[k] == item) {
                    if (Apply(g_containerRemove, c, item)) ++removed;
                    break;
                }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return removed;
}

// ---- the check (game thread, start of a frame)
bool g_done = false;
timing::Sustain g_steady;

void Finish(const char* verdict, const char* why) {
    logger::Info("InvTest: RESULT {} {}", verdict, why);
    g_done = true;
}

void Run() {
    void* inv = Inventory();
    if (!inv) return Finish("FAIL", "no inventory found");
    static Info info[kMaxContainers];
    int n = ReadContainers(inv, info);
    if (n < 0) {
        Release(inv);
        return Finish("FAIL", "inventory unreadable");
    }
    int setting = fixes::inventory::Setting();
    logger::Info("InvTest: setting {} slots per gear category, hooks {}, {} containers", setting,
                 fixes::inventory::Installed() ? "in" : "MISSING", n);
    int pick = -1;
    for (int i = 0; i < n; ++i) {
        const Info& x = info[i];
        int eff = fixes::inventory::EffectiveSlots(x.numSlots);
        bool bag = x.numSlots > 0 && x.numSlots < 1000;
        logger::Info("InvTest:   {:<16} NumSlots {:>4}  items {:>3}{}", x.name, x.numSlots, x.count,
                     bag ? std::format("  -> DS2Fix allows {}", eff) : std::string());
        if (bag && x.first && (pick < 0 || x.count > info[pick].count)) pick = i;
    }
    if (!fixes::inventory::Installed()) {
        Release(inv);
        return Finish("FAIL", "inventory hooks not installed");
    }
    if (g_logOnly) {
        Release(inv);
        return Finish("PASS", "log only (flag file says logonly); nothing added");
    }
    if (pick < 0) {
        Release(inv);
        return Finish("SKIP", "no gear category with an item to copy");
    }
    Info& t = info[pick];
    int eff = fixes::inventory::EffectiveSlots(t.numSlots);
    int target = (t.count > t.numSlots ? t.count : t.numSlots) + 2;
    if (eff < target) {
        Release(inv);
        char why[160];
        std::snprintf(why, sizeof why, "setting %d leaves no room past the game's %d in %s (%d items)", setting,
                      t.numSlots, t.name, t.count);
        return Finish("SKIP", why);
    }
    unsigned raisedBefore = fixes::inventory::RaisedCount();
    int start = t.count;
    void* added[kMaxAdd] = {};
    int nAdded = 0, refused = 0;
    bool failed = false;
    while (Count(t.container) < target && nAdded < kMaxAdd) {
        int before = Count(t.container);
        void* item = CreateLike(t.first);
        if (!item) {
            failed = true;
            break;
        }
        if (!Apply(g_invAdd, inv, item)) {
            Release(item);
            failed = true;
            break;
        }
        if (Count(t.container) != before + 1) {  // refused, or landed in another container: take it out again
            ++refused;
            if (int k = RemoveEverywhere(inv, item)) logger::Info("InvTest: an added copy went to another container; removed it ({})", k);
            Release(item);
            break;
        }
        added[nAdded++] = item;
    }
    int peak = Count(t.container);
    int removed = 0;
    for (int i = nAdded - 1; i >= 0; --i) {
        if (Apply(g_containerRemove, t.container, added[i])) ++removed;
        Release(added[i]);
    }
    int end = Count(t.container);
    unsigned raised = fixes::inventory::RaisedCount() - raisedBefore;
    Release(inv);
    logger::Info("InvTest: {}: {} items (game NumSlots {}), added {} copies -> {} (DS2Fix accepted {} past the game's "
                 "size), {} refused, removed {} -> {}",
                 t.name, start, t.numSlots, nAdded, peak, raised, refused, removed, end);
    bool pastGame = peak >= t.numSlots + 2;
    char why[200];
    std::snprintf(why, sizeof why, "%s: %d -> %d -> %d items, game size %d, setting %d%s", t.name, start, peak, end,
                  t.numSlots, setting, failed ? ", creating / adding an item failed" : "");
    Finish(!failed && pastGame && refused == 0 && end == start && raised > 0 ? "PASS" : "FAIL", why);
}

void OnTick() {
    if (g_done) return;
    if (!g_steady.Update(fixes::gamestate::InGameplay(), timing::Seconds(), 30, 2.0)) return;
    Run();
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_invtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_logOnly = std::strstr(buf, "logonly") != nullptr;
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t s = memory::Resolve(patches::kInventoryFind)) g_getInventory = reinterpret_cast<HandleOut_t>(call(s + 7));
    if (uintptr_t s = memory::Resolve(patches::kItemCreate)) g_castItem = reinterpret_cast<CastItem_t>(call(s + 64));
    if (uintptr_t s = memory::Resolve(patches::kInventoryAdd)) g_invAdd = reinterpret_cast<ItemOp_t>(call(s + 30));
    if (uintptr_t s = memory::Resolve(patches::kContainerRemove)) g_containerRemove = reinterpret_cast<ItemOp_t>(call(s + 0xA7));
    if (uintptr_t s = memory::Resolve(patches::kItemListEntry))
        g_cstr = reinterpret_cast<CStr_t>(call(s + patches::kItemListEntryCStrCall));
    if (!g_getPlayer || !g_getInventory || (!g_logOnly && (!g_castItem || !g_invAdd || !g_containerRemove))) {
        logger::Info("InvTest: game functions missing (player {}, inventory {}, cast {}, add {}, remove {}); not run",
                     g_getPlayer != nullptr, g_getInventory != nullptr, g_castItem != nullptr, g_invAdd != nullptr,
                     g_containerRemove != nullptr);
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("InvTest: probe on{}", g_logOnly ? " (log only)" : "");
}
}  // namespace invtest
