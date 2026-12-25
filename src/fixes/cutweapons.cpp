// Cut weapons in chests (see cutweapons.h). Research: docs/development.md, "Cut content" and "How the game rolls loot".
//
// How a chest rolls: its script calls dropLoot(this.ItemGenerator, getPlayer().Level, ...), which looks the generator
// up by ID and calls its generate (ItemGeneratorTable 0x14059B6AC, vtable +0x68); links and nested tables call the
// same function on the tables they reach (Gear -> Weapons -> Weapon_Axe ...). Weapon_<kind> is a Type 1 table: one
// ItemGeneratorItem is picked among those whose level band holds the drop level, and its generate (0x14059A300)
// creates the item class its +0x60 Name names (findClass with load), then rolls the item with the entry's
// ModifierTable, the rarity passed down and the possession chance.
// DS2Fix: an inline hook on the table generate counts how deep the current roll is inside one of the chest
// generators (their loaded objects, looked up by ID like chestbands does, every few seconds and after each load); a
// mid hook in the item generate, right where the class Name is passed to findClass, swaps the Name for the cut
// weapon's (cutweaponslogic::Replace: an equal share of the band) when the picked entry is one of its band's siblings,
// the option is on and the roll is a chest's. Only this call sees the other Name: the loaded tables are not changed.
#include "fixes/cutweapons.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <random>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::cutweapons {
namespace {
namespace cw = cutweaponslogic;

constexpr double kPeriod = 3.0;  // s between looks for the chest tables (a level load loads them anew)
constexpr int kEntryName = 0x60;  // ItemGeneratorItem: Name of the item class
constexpr int kRarity = 0x308;    // item: rarity
constexpr int kEquipExclusive = 0x538;  // item vtable: equipExclusive()
constexpr int kGetName = 0x4F0;         // EquippableItem vtable: getName(Name* out) -> out

using Lookup_t = void**(__fastcall*)(void**, void*);
using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
using CStr_t = const char*(__fastcall*)(const void*);
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using InvAdd_t = void(__fastcall*)(void*, void**);
using Localize_t = bool(__fastcall*)(const char*, void**);
using ArrayDtor_t = void(__fastcall*)(void*);
using Generate_t = void(__fastcall*)(void*, int, int, int, void*, void*, void*, void*);

Lookup_t g_lookup = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
CStr_t g_cstr = nullptr;
GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
InvAdd_t g_invAdd = nullptr;
Localize_t g_localize = nullptr;
ArrayDtor_t g_arrayDtor = nullptr;
void* g_attrRange = nullptr;  // the Name dropLoot passes as the attribute range

SafetyHookInline g_tableHook;
SafetyHookMid g_entryHook;
bool g_installed = false;

std::atomic<bool> g_enabled{false};
bool g_force = false, g_anyRoll = false;
void* g_chest[cw::kChestCount] = {};
thread_local int t_chestDepth = 0;
uint64_t g_cutName[cw::kCount][2] = {};  // the cut weapons' class Names (made once, kept)
bool g_namesMade = false;
Counts g_counts;
int g_logs = 0;
std::mt19937 g_rng{std::random_device{}()};
double g_next = 0;

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

void* LookupRaw(const char* id) {
    void* name[2] = {};
    __try {
        g_nameCtor(name, id, false);
        void* handle = nullptr;
        g_lookup(&handle, name);
        g_nameDtor(name);
        Release(handle);  // borrowed: the game's registry keeps it
        return handle;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool MakeNamesRaw() {
    __try {
        for (int i = 0; i < cw::kCount; ++i) g_nameCtor(g_cutName[i], cw::kCuts[i].cls, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* NameStrRaw(const void* name) {
    __try {
        return g_cstr(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool IsChest(void* table) {
    if (!table) return false;
    for (void* c : g_chest)
        if (c == table) return true;
    return false;
}

using TableGen_t = void(__fastcall*)(void*, int, int, int, void*, void*, void*, void*);
void __fastcall TableDetour(void* table, int level, int rarity, int possession, void* owner, void* player, void* range,
                            void* out) {
    bool chest = IsChest(table);
    if (chest) ++t_chestDepth;
    g_tableHook.call<void>(table, level, rarity, possession, owner, player, range, out);
    if (chest) --t_chestDepth;
}

void OnEntryClass(safetyhook::Context& ctx) {
    if (!cw::Active(g_enabled.load(std::memory_order_relaxed), t_chestDepth, g_anyRoll) || !g_namesMade) return;
    const char* cls = NameStrRaw(reinterpret_cast<const void*>(ctx.r14 + kEntryName));
    int cut = cw::CutFor(cls);
    if (cut < 0) return;
    ++g_counts.picked[cut];
    double r = std::uniform_real_distribution<double>(0.0, 1.0)(g_rng);
    if (!cw::Replace(cut, r, g_force)) return;
    ctx.rdx = reinterpret_cast<uintptr_t>(g_cutName[cut]);
    ++g_counts.replaced[cut];
    if (g_logs < 20) {
        ++g_logs;
        logger::Info("CutWeapons: {} instead of {} in a {} roll ({} of the band's base models)", cw::kCuts[cut].label,
                     cls, t_chestDepth > 0 ? "chest" : "test", cw::kCuts[cut].nSiblings + 1);
    }
}

void OnTick() {
    static bool out = true;
    if (framelimiter::Loading() || !gamestate::InGameplay()) {
        out = true;
        return;
    }
    if (out) g_next = 0;  // a load brings new table objects: look at once, before a chest can be opened
    out = false;
    double now = timing::Seconds();
    if (now < g_next) return;
    g_next = now + kPeriod;
    if (!g_namesMade) g_namesMade = MakeNamesRaw();
    for (int i = 0; i < cw::kChestCount; ++i) g_chest[i] = LookupRaw(cw::kChestTables[i]);
}

uintptr_t CallTarget(uintptr_t site) {
    return site && *reinterpret_cast<const uint8_t*>(site) == 0xE8 ? memory::RelTarget(site, 1, 5) : 0;
}

void* PlayerRaw() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

struct GameArray {
    void** data;
    int count;
    uint32_t capacity;
};

bool RollRaw(void* gen, int level, void* player, void** items, int max, int* n) {
    GameArray arr{nullptr, 0, 0x80000000u};
    *n = 0;
    __try {
        VFunc<Generate_t>(gen, 0x68)(gen, level, -1, -1, player, player, g_attrRange, &arr);
        for (int i = 0; i < arr.count && *n < max; ++i) {
            void* it = arr.data[i];
            if (!it) continue;
            _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(it) + 8));
            items[(*n)++] = it;
        }
        g_arrayDtor(&arr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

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

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }
void Reload() {
    bool on = config::GetBool(L"Loot", L"CutWeapons", false);
    if (g_enabled.exchange(on) != on)
        logger::Info("CutWeapons: {}", on ? "on: chests can give the five cut weapons" : "off");
}
void SetTestMode(bool force, bool anyRoll) {
    g_force = force;
    g_anyRoll = anyRoll;
}
void SetEnabledForTest(bool on) { g_enabled.store(on); }
Counts GetCounts() { return g_counts; }
bool Installed() { return g_installed; }

std::vector<void*> Roll(const char* table, int level) {
    std::vector<void*> v;
    if (!g_installed || !g_attrRange || !g_arrayDtor || !g_getPlayer) return v;
    if (!g_namesMade) g_namesMade = MakeNamesRaw();
    if (!g_chest[2])  // the tick looks them up every few seconds; first call before it
        for (int i = 0; i < cw::kChestCount; ++i) g_chest[i] = LookupRaw(cw::kChestTables[i]);
    void* gen = LookupRaw(table);
    void* player = PlayerRaw();
    if (!gen || !player) return v;
    void* items[64];
    int n = 0;
    if (RollRaw(gen, level, player, items, 64, &n)) v.assign(items, items + n);
    return v;
}

namespace {
const char* ClassRaw(void* item) {
    __try {
        void* cls = VFunc<void*(__fastcall*)(void*)>(item, 8)(item);
        const void* name = cls ? VFunc<const void*(__fastcall*)(void*)>(cls, 0x10)(cls) : nullptr;
        return name ? g_cstr(name) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* LocalizeRaw(const char* key) {
    __try {
        void* entry = nullptr;
        if (g_localize(key, &entry) && entry) return *reinterpret_cast<const char**>(static_cast<char*>(entry) + 8);
        return nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
}  // namespace

std::string ClassOf(void* item) {
    const char* s = item ? ClassRaw(item) : nullptr;
    return s ? s : "";
}

std::string Localize(const char* key) {
    const char* s = key && g_localize ? LocalizeRaw(key) : nullptr;
    return s ? s : "";
}

namespace {
bool NameRaw(void* item, char* buf, size_t size) {
    uint64_t name[2] = {};
    __try {
        VFunc<void*(__fastcall*)(void*, void*)>(item, kGetName)(item, name);
        const char* s = g_cstr(name);
        strncpy_s(buf, size, s ? s : "", _TRUNCATE);
        g_nameDtor(name);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

std::string NameOf(void* item) {
    char buf[256] = {};
    if (!item || !NameRaw(item, buf, sizeof buf)) return "";
    std::string s = buf;
    if (!s.empty() && s[0] == '$') {
        std::string t = Localize(s.c_str());
        if (!t.empty()) return t;
    }
    return s;
}

int RarityOf(void* item) {
    if (!item) return -1;
    __try {
        return *reinterpret_cast<int*>(static_cast<char*>(item) + kRarity);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool Give(void* item) {
    void* player = PlayerRaw();
    if (!item || !player || !g_getInventory || !g_invAdd) return false;
    __try {
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return false;
        void* arg = item;
        g_invAdd(inv, &arg);  // takes the reference
        Release(inv);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Equip(void* item) {
    if (!item) return false;
    __try {
        VFunc<void(__fastcall*)(void*)>(item, kEquipExclusive)(item);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Install() {
    Reload();
    g_lookup = reinterpret_cast<Lookup_t>(memory::Resolve(patches::kItemGeneratorLookup));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_getInventory = reinterpret_cast<HandleOut_t>(CallTarget(site + 7));
        g_nameCtor = reinterpret_cast<NameCtor_t>(CallTarget(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(CallTarget(site + 0xB9));
    }
    g_cstr = reinterpret_cast<CStr_t>(CallTarget(memory::Resolve(patches::kSacrificeCStrCall)));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryAdd)) g_invAdd = reinterpret_cast<InvAdd_t>(CallTarget(site + 30));
    g_localize = reinterpret_cast<Localize_t>(memory::Resolve(patches::kLocalize));
    if (uintptr_t site = memory::Resolve(patches::kLootDropRoll)) {
        g_attrRange = reinterpret_cast<void*>(memory::RelTarget(site, 3, 7));
        g_arrayDtor = reinterpret_cast<ArrayDtor_t>(CallTarget(site + patches::kLootDropRollDtorCall));
    }
    uintptr_t table = memory::Resolve(patches::kItemTableGenerate);
    uintptr_t entry = memory::Resolve(patches::kItemEntryClass);
    if (!g_lookup || !g_nameCtor || !g_nameDtor || !g_cstr || !table || !entry) {
        logger::Info("CutWeapons: NOT installed (lookup {}, names {}, table generate {}, entry class {})",
                     g_lookup != nullptr, g_nameCtor && g_nameDtor && g_cstr, table != 0, entry != 0);
        return;
    }
    if (!hooks::Inline(g_tableHook, reinterpret_cast<void*>(table), reinterpret_cast<void*>(&TableDetour))) {
        logger::Write("CutWeapons: NOT installed (table generate hook)");
        return;
    }
    g_entryHook = safetyhook::create_mid(reinterpret_cast<void*>(entry), &OnEntryClass);
    if (!g_entryHook) {
        g_tableHook = {};
        logger::Write("CutWeapons: NOT installed (item entry hook)");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    g_installed = true;
    logger::Info("CutWeapons: installed ({}): chests can give axe L01, claws L01 and the Noss hammer, polearm and tonfa",
                 Enabled() ? "on" : "off; Mod Settings > General > Shops and loot");
}
}  // namespace fixes::cutweapons
