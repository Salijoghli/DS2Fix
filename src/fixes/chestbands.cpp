// Chest loot bands (see chestbands.h). Research: docs/development.md, "How the game rolls loot".
//
// Chests call dropLoot(this.ItemGenerator, getPlayer().Level); the generator is looked up by ID (0x140599680, also
// how every ItemGeneratorLink finds its target) and rolled by the table code (0x14059B6AC): each entry counts when the
// level is inside its Min/MaxLevel (0x140599514); a Type 0 table rolls each counting entry on its own (Chance), a
// Type 1 table picks one by weight. Loot_ChestSmall / Medium / Large are Type 0 tables of six nested band tables
// (1-9, 10-16, 17-20, 21-25, 26-28, 29-30) plus the gilt and consumable links; the last three bands repeat the first
// three.
// The fix: on the game thread (tick listener, in gameplay) DS2Fix looks the three tables up by ID like the game does,
// reads their bands, and with chestbandslogic stretches the band ending at 20 to 30 and switches the copied bands off
// (int fields only, the old values kept). It looks again every few seconds and on the first gameplay frame after every
// load (each level load loads the tables anew), so a table loaded anew is changed too, and puts the old values back
// when the F2 switch is turned off. No game file or save is touched; the tables are the game's in-memory copies of
// media/scripts.obsp.
#include "fixes/chestbands.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "chestbandslogic.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::chestbands {
namespace {
namespace cb = chestbandslogic;

constexpr const char* kTables[] = {"Loot_ChestSmall", "Loot_ChestMedium", "Loot_ChestLarge"};
constexpr double kPeriod = 3.0;  // s between looks (a table loaded anew)
constexpr int kLevels = 32;      // levels 0..31 in the descriptions

// ItemGeneratorTable / entry fields (patches.h kItemGeneratorLookup).
constexpr int kMinLevel = 0x18, kMaxLevel = 0x1C, kRarity = 0x28, kChance = 0x50, kWhat = 0x58, kEntries = 0x60,
              kCount = 0x68;
constexpr int kMaxBands = 32, kMaxChildren = 16;

using Lookup_t = void**(__fastcall*)(void**, void*);
using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
Lookup_t g_lookup = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;

std::atomic<bool> g_enabled{true};
std::atomic<int> g_applied{0};
double g_next = 0;
bool g_lastWant = true;

struct RawChild {
    char* addr;
    int min, max, rarity, chance;
    uint64_t what;
};
struct RawBand {
    char* addr;
    bool table;
    int min, max, chance, n;
    RawChild c[kMaxChildren];
};
struct RawTable {
    int n;
    RawBand b[kMaxBands];
};

struct Table {
    const char* name = nullptr;
    void* ptr = nullptr;
    bool applied = false;
    std::string error;
    std::vector<std::pair<int*, std::pair<int, int>>> writes;  // address, (old, new)
    std::vector<std::string> vanilla;
    bool loggedChange = false, loggedError = false;
    bool reloaded = false;  // the last change was lost to a new load of the table (not the switch)
};
Table g_tables[3];

void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    if (_InterlockedDecrement(rc) == 0) {
        *rc = static_cast<long>(0xdeaddead);
        (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
    }
}

// The loaded generator with this ID (borrowed: the game's registry keeps it).
void* LookupRaw(const char* id) {
    void* name[2] = {};
    __try {
        g_nameCtor(name, id, false);
        void* handle = nullptr;
        g_lookup(&handle, name);
        g_nameDtor(name);
        Release(handle);
        return handle;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ReadRaw(char* t, RawTable* out) {
    __try {
        void* vtbl = *reinterpret_cast<void**>(t);
        int n = *reinterpret_cast<int*>(t + kCount);
        char** arr = *reinterpret_cast<char***>(t + kEntries);
        if (n <= 0 || n > kMaxBands || !arr) return false;
        out->n = n;
        for (int i = 0; i < n; ++i) {
            char* e = arr[i];
            if (!e) return false;
            RawBand& b = out->b[i];
            b.addr = e;
            b.table = *reinterpret_cast<void**>(e) == vtbl;
            b.min = *reinterpret_cast<int*>(e + kMinLevel);
            b.max = *reinterpret_cast<int*>(e + kMaxLevel);
            b.chance = *reinterpret_cast<int*>(e + kChance);
            b.n = 0;
            if (!b.table) continue;
            int cn = *reinterpret_cast<int*>(e + kCount);
            char** ca = *reinterpret_cast<char***>(e + kEntries);
            if (cn < 0 || cn > kMaxChildren || (cn && !ca)) return false;
            b.n = cn;
            for (int k = 0; k < cn; ++k) {
                char* c = ca[k];
                if (!c) return false;
                b.c[k] = {c, *reinterpret_cast<int*>(c + kMinLevel), *reinterpret_cast<int*>(c + kMaxLevel),
                          *reinterpret_cast<int*>(c + kRarity), *reinterpret_cast<int*>(c + kChance),
                          *reinterpret_cast<uint64_t*>(c + kWhat)};
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteInt(int* p, int v) {
    __try {
        *p = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int ReadInt(int* p, bool* ok) {
    __try {
        *ok = true;
        return *p;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *ok = false;
        return 0;
    }
}

std::vector<cb::Band> ToBands(const RawTable& r) {
    std::vector<cb::Band> v;
    for (int i = 0; i < r.n; ++i) {
        const RawBand& b = r.b[i];
        cb::Band band{b.table, {b.min, b.max}, b.chance, {}};
        for (int k = 0; k < b.n; ++k)
            band.children.push_back({{b.c[k].min, b.c[k].max}, b.c[k].rarity, b.c[k].chance, b.c[k].what});
        v.push_back(std::move(band));
    }
    return v;
}

std::vector<std::string> DescribeAll(const std::vector<cb::Band>& bands) {
    std::vector<std::string> v;
    for (int l = 0; l < kLevels; ++l) v.push_back(cb::Describe(bands, l, true));
    return v;
}

bool Read(void* t, RawTable& raw, std::vector<cb::Band>& bands) {
    if (!ReadRaw(static_cast<char*>(t), &raw)) return false;
    bands = ToBands(raw);
    return true;
}

void Apply(Table& t) {
    static RawTable raw;  // game thread only
    std::vector<cb::Band> bands;
    if (!Read(t.ptr, raw, bands)) {
        t.error = "its entries couldn't be read";
    } else {
        if (t.vanilla.empty()) t.vanilla = DescribeAll(bands);
        cb::Plan plan = cb::MakePlan(bands);
        if (!plan.Ok()) t.error = plan.error;
        if (plan.Ok()) {
            std::vector<cb::Write> ws = cb::Writes(bands, plan);
            t.writes.clear();
            for (const cb::Write& w : ws) {
                char* obj = w.child < 0 ? raw.b[w.band].addr : raw.b[w.band].c[w.child].addr;
                int* p = reinterpret_cast<int*>(obj + (w.max ? kMaxLevel : kMinLevel));
                int old = w.child < 0 ? (w.max ? raw.b[w.band].max : raw.b[w.band].min)
                                      : (w.max ? raw.b[w.band].c[w.child].max : raw.b[w.band].c[w.child].min);
                t.writes.push_back({p, {old, w.value}});
            }
            bool ok = true;
            for (auto& [p, v] : t.writes) ok = WriteInt(p, v.second) && ok;
            if (!ok) {
                for (auto& [p, v] : t.writes) WriteInt(p, v.first);
                t.error = "its entries couldn't be written";
            } else {
                t.applied = true;
                g_applied.fetch_add(1);
                if (!t.loggedChange) {
                    t.loggedChange = true;
                    cb::Range src = cb::Effective(bands[plan.source]);
                    std::string was;
                    for (int i : plan.targets) {
                        cb::Range r = cb::Effective(bands[i]);
                        if (!was.empty()) was += ", ";
                        was += std::to_string(r.min) + "-" + std::to_string(r.max) + " " + cb::Describe(bands, r.min);
                    }
                    logger::Info("ChestBands: {}: levels {}-{} now roll the {}-{} band {} (were {}); {} values changed",
                                 t.name, cb::kFirstCopied, plan.top, src.min, src.max,
                                 cb::Describe(bands, cb::kLastKept), was, t.writes.size());
                } else {
                    logger::Info("ChestBands: {}: from level 21 the 17-20 band again ({})", t.name,
                                 t.reloaded ? "the table was loaded anew" : "F2 Testing switch on");
                }
                t.reloaded = false;
            }
        }
    }
    if (!t.error.empty() && !t.loggedError) {
        t.loggedError = true;
        logger::Info("ChestBands: {}: left as it is ({})", t.name, t.error);
    }
}

void Restore(Table& t, const char* why) {
    for (auto& [p, v] : t.writes) WriteInt(p, v.first);
    t.writes.clear();
    t.applied = false;
    g_applied.fetch_sub(1);
    if (why) logger::Info("ChestBands: {}: the shipped bands put back ({})", t.name, why);
}

// Our values still there? (A table loaded anew at the same address starts with the shipped ones.)
bool StillApplied(const Table& t) {
    for (const auto& [p, v] : t.writes) {
        bool ok = false;
        if (ReadInt(p, &ok) != v.second || !ok) return false;
    }
    return true;
}

void Update(Table& t, bool want) {
    void* p = LookupRaw(t.name);
    if (p != t.ptr) {  // first look, or a table loaded anew: the old object's values are not ours to put back
        if (t.applied) g_applied.fetch_sub(1);
        const char* name = t.name;
        bool logged = t.loggedChange;
        bool was = t.ptr != nullptr;
        t = Table{};
        t.name = name;
        t.loggedChange = logged;
        t.reloaded = was;
        t.ptr = p;
    }
    if (!p) return;
    if (t.applied && !StillApplied(t)) {
        t.applied = false;
        t.reloaded = true;
        t.writes.clear();
        g_applied.fetch_sub(1);
    }
    if (want && !t.applied && t.error.empty()) Apply(t);
    else if (!want && t.applied) Restore(t, "F2 Testing switch off");
}

void OnTick() {
    static bool out = true;  // in a load / out of gameplay last time: look at once when gameplay comes back
    if (framelimiter::Loading() || !gamestate::InGameplay()) {
        out = true;
        return;
    }
    if (out) g_next = 0;  // every level load loads the tables anew (seen in game): change them before a chest opens
    out = false;
    bool want = g_enabled.load(std::memory_order_relaxed);
    double now = timing::Seconds();
    if (now < g_next && want == g_lastWant) return;
    g_next = now + kPeriod;
    g_lastWant = want;
    for (Table& t : g_tables) Update(t, want);
}

uintptr_t CallTarget(uintptr_t site) {
    return site && *reinterpret_cast<const uint8_t*>(site) == 0xE8 ? memory::RelTarget(site, 1, 5) : 0;
}
}  // namespace

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    if (g_enabled.exchange(on) != on)
        logger::Info("ChestBands: {} (F2 Testing)", on ? "on: from level 21 chests roll their 17-20 band"
                                                       : "off: the shipped chest bands");
}
int Applied() { return g_applied.load(); }

std::vector<TableState> Inspect() {
    std::vector<TableState> v;
    for (const Table& t : g_tables) {
        TableState s;
        s.name = t.name ? t.name : "";
        s.applied = t.applied;
        s.error = t.error;
        s.vanilla = t.vanilla;
        void* p = g_lookup ? LookupRaw(t.name) : nullptr;
        s.found = p != nullptr;
        static RawTable raw;
        std::vector<cb::Band> bands;
        if (p && Read(p, raw, bands)) s.now = DescribeAll(bands);
        v.push_back(std::move(s));
    }
    return v;
}

void Install() {
    for (int i = 0; i < 3; ++i) g_tables[i].name = kTables[i];
    g_lookup = reinterpret_cast<Lookup_t>(memory::Resolve(patches::kItemGeneratorLookup));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_nameCtor = reinterpret_cast<NameCtor_t>(CallTarget(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(CallTarget(site + 0xB9));
    }
    if (!g_lookup || !g_nameCtor || !g_nameDtor) {
        logger::Write("ChestBands: NOT installed (item generator lookup not found); chests keep the shipped bands");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    logger::Write("ChestBands: installed (from level 21 chests roll their 17-20 band)");
}
}  // namespace fixes::chestbands
