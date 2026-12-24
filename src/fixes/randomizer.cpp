// Enemy randomizer. Off by default.
//
// How the game creates an enemy (patches.h kSpawnPointSpawn): every enemy comes from an AISpawnPoint (worlds.bin
// "spawnpoint" objects): encounter waves (a SpawnMonsterEventModule's spawn step calls its spawn points), enemies
// placed in the level (AutoSpawn / respawn from the spawn point's own update) and the script spawn module all call
// AISpawnPoint::spawn, which first creates an instance of the class its ClassToSpawn names (a Name, "package/class",
// at +0x140) through the class registry, then sets it up from the spawn point: level (LevelOverride or the area's),
// loot override (ItemGeneratorIDOverride) and XP scale, name (NPCName, or "<spawn point>_<n>"), emerge state, patrol /
// spawn paths, and puts it in the world. The encounter adds whatever comes back to its alive list (arena.cpp).
//
// The swap: a hook on AISpawnPoint::spawn puts another class Name into the spawn point's ClassToSpawn for the call and
// puts the original back right after, so the rest of the spawn (and the encounter) works as for the original type.
// The replacement (randomizerlogic::Pick):
//   - only listed regular enemy types, original and replacement (randomizerlogic.h kClasses: no bosses, no NPCs, no
//     quest / cinematic / stationary / no-XP / spawner variants);
//   - never a spawn point with an NPCName: the level's scripts know that enemy by name (story and scripted fights);
//   - same size group (small, humanoid, elite, large, flying), so a ground fight stays a ground fight and a big enemy
//     doesn't land where only a small one fits;
//   - a type the loaded area uses itself: the ClassToSpawn of a spawn point that updated in the last 3 s (spawn points
//     update while their part of the world is loaded) or of the same encounter, seen with the same SpawnEmergeState
//     (rise out of the ground, drop from the air, ...), so the new type knows that emerge;
//   - already in the game's class registry (looked up without loading), so nothing is loaded for it: no missing assets
//     and no hitch; or a type of the encounter that is spawning, which the game loads in that step anyway (else the
//     first spawns of a load, whose order changes, would keep their type on one load and swap on the next).
// The original type takes part in the draw, so some spawns keep it. "Same swaps every time" (default) draws from the
// seed and the spawn point's name: the same spawn point gets the same type on every load as long as the same types are
// around. Otherwise every spawn draws anew.
//
// Loot and XP are the new type's: its class decides the base XP and the loot table; the spawn point's level, XP scale
// and loot override (when it has one) still apply, so an enemy of the same group at the same level gives about the
// same. Every swap is logged ("Randomizer: ..."), and a kept spawn once per spawn point and reason.
#include "fixes/randomizer.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <format>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "fixes/arena.h"
#include "fixes/framelimiter.h"
#include "fixes/levelscaling.h"
#include "fixes/respackage.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "scriptvm.h"
#include "timing.h"

namespace fixes::randomizer {
namespace {
namespace rl = randomizerlogic;
using arenalogic::Vec3;

using Name = uint64_t;
using NameStr_t = const char*(__fastcall*)(const Name*);
using NameAssign_t = void(__fastcall*)(Name*, const Name*);
using FindClass_t = void*(__fastcall*)(void* registry, const Name* cls, bool load, void*, void*);
using GetNamePtr_t = const Name*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float*);

constexpr wchar_t kSection[] = L"Randomizer";
// AISpawnPoint
constexpr int kNpcName = 0x138;     // Name: NPCName (0 = none)
constexpr int kClassToSpawn = 0x140;
constexpr int kEmergeState = 0x168;  // Name: SpawnEmergeState (0 = the class's own)
constexpr int kGetNameSlot = 0x58;   // vtable: const Name* name()
constexpr int kGetPosSlot = 0x70;    // vtable: getPosition(this, float out[4]) -> out
// SpawnMonsterEventModule
constexpr int kModuleSpawnPoints = 0xB8;  // handles, count at +8
constexpr int kMaxModulePoints = 64;
// Creature
constexpr int kBossFlags = 0xCE4;  // bit 10: registerBoss
constexpr int kGetLevelSlot = 0x250;
constexpr double kStallMs = 50.0;  // a spawn this slow is logged (a type that had to be loaded)

constexpr double kFresh = 3.0;  // a spawn point that updated this recently is loaded
constexpr int kMaxSkipLines = 400;

SafetyHookInline g_spawnHook, g_tickHook;
NameStr_t g_nameStr = nullptr;
NameAssign_t g_nameAssign = nullptr;
FindClass_t g_findClass = nullptr;
void** g_registry = nullptr;

std::atomic<bool> g_enabled{false}, g_stable{true};
bool g_forTest = false;  // installed for the probe while not available
std::atomic<uint32_t> g_seed{1};
uint64_t g_nonce = 0, g_spawnCounter = 0;
std::atomic<int> g_swaps{0};
void (*g_testListener)(const Spawn&) = nullptr;
void (*g_spawnWatch)(const char*, void*) = nullptr;

// One reference per listed type, taken once from a spawn point's ClassToSpawn and never given back (a few dozen
// interned names), so a type stays usable after the spawn point it was seen on is unloaded.
std::deque<Name> g_ownedNames;
std::unordered_map<std::string, Name*> g_owned;  // lower-case class -> its owned Name

struct Seen {  // a listed type with an emerge state, as the loaded area uses it
    std::string cls, emerge;
    Name* name = nullptr;
    double lastSeen = -1e9;
};
std::unordered_map<std::string, Seen> g_pool;  // "class|emerge" (lower case); entries are never erased

struct PointCache {  // per spawn point: its ClassToSpawn and emerge state as last read, and its pool entry
    Name cls = 0, emerge = 0;
    Seen* seen = nullptr;  // null: not a listed type
    double lastSeen = 0;
};
std::unordered_map<void*, PointCache> g_points;
void* g_module = nullptr;  // the encounter whose spawn step is running
std::vector<std::string> g_moduleTypes;  // its spawn points' listed types (lower case), read before the step
std::unordered_set<std::string> g_skipLogged;
bool g_wasLoading = false;
double g_lastPrune = 0;
// Game::Tick's thread (framelimiter's tick listener). The pool is only touched there; a spawn or update on another
// thread is left alone (logged once).
std::atomic<DWORD> g_gameThread{0};
std::atomic<bool> g_otherThreadLogged{false};

bool OnGameThread() {
    DWORD t = g_gameThread.load(std::memory_order_relaxed);
    if (t && GetCurrentThreadId() == t) return true;
    if (t && !g_otherThreadLogged.exchange(true))
        logger::Info("Randomizer: a spawn point ran on thread {} (game thread {}); those are left alone",
                     GetCurrentThreadId(), t);
    return false;
}

// ---- guarded game access (no C++ objects in the __try functions)

bool ReadName(void* obj, int off, Name* out) {
    __try {
        *out = *reinterpret_cast<const Name*>(static_cast<char*>(obj) + off);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void WriteName(void* obj, int off, Name v) { *reinterpret_cast<Name*>(static_cast<char*>(obj) + off) = v; }

bool NameText(const Name* n, char* out, size_t cap) {
    out[0] = 0;
    __try {
        if (!*n) return true;
        const char* s = g_nameStr(n);
        if (s) strncpy_s(out, cap, s, _TRUNCATE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
        return false;
    }
}

bool PointName(void* sp, char* out, size_t cap) {
    out[0] = 0;
    __try {
        auto fn = *reinterpret_cast<GetNamePtr_t*>(*reinterpret_cast<char**>(sp) + kGetNameSlot);
        const Name* n = fn(sp);
        if (!n || !*n) return false;
        const char* s = g_nameStr(n);
        if (!s || !*s) return false;
        strncpy_s(out, cap, s, _TRUNCATE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
        return false;
    }
}

bool Pos(void* obj, Vec3* out) {
    alignas(16) float p[4] = {};
    __try {
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + kGetPosSlot);
        fn(obj, p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    *out = {p[0], p[1], p[2]};
    return true;
}

bool Assign(Name* dst, const Name* src) {
    __try {
        g_nameAssign(dst, src);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Resident(const Name* cls) {  // in the class registry, without loading anything
    __try {
        void* registry = *g_registry;
        return registry && g_findClass(registry, cls, false, nullptr, nullptr) != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* LoadClass(const Name* cls) {  // the game's own lookup, loading the class's package when it isn't there yet
    __try {
        void* registry = *g_registry;
        return registry ? g_findClass(registry, cls, true, nullptr, nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* HandleTarget(void** out) {
    __try {
        return out ? *out : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ReadLevel(void* creature) {  // Character getLevel (vtable slot 0x250)
    __try {
        auto fn = *reinterpret_cast<int(__fastcall**)(void*)>(*reinterpret_cast<char**>(creature) + kGetLevelSlot);
        return fn(creature);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool IsBoss(void* creature) {
    __try {
        return (*reinterpret_cast<uint32_t*>(static_cast<char*>(creature) + kBossFlags) & 0x400) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadHandles(void* obj, int off, void** out, int cap) {
    __try {
        auto* base = static_cast<char*>(obj) + off;
        void** data = *reinterpret_cast<void***>(base);
        int n = *reinterpret_cast<int*>(base + 8);
        if (n < 0 || n > 4096 || (n > 0 && !data)) return -1;
        if (n > cap) n = cap;
        for (int i = 0; i < n; ++i) out[i] = data[i];
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// ---- pool (game thread)

std::string Text(const Name* n) {
    char b[160];
    NameText(n, b, sizeof b);
    return b;
}

std::string Hex(const void* p) { return std::format("{:#x}", reinterpret_cast<uintptr_t>(p)); }

// Notes a spawn point's type (called from its update, its spawn and its encounter's spawn step). The object is alive
// for the call.
void Observe(void* sp, double now) {
    Name cls = 0, emerge = 0;
    if (!ReadName(sp, kClassToSpawn, &cls) || !ReadName(sp, kEmergeState, &emerge)) return;
    PointCache& pc = g_points[sp];
    pc.lastSeen = now;
    if (pc.cls != cls || pc.emerge != emerge) {
        pc.cls = cls;
        pc.emerge = emerge;
        pc.seen = nullptr;
        if (!cls) return;
        std::string c = rl::Lower(Text(&pc.cls));
        if (rl::GroupOf(c) == rl::Group::None) return;
        std::string e = rl::Lower(Text(&pc.emerge));
        Name*& owned = g_owned[c];
        if (!owned) {
            Name& slot = g_ownedNames.emplace_back(0);
            if (!Assign(&slot, &pc.cls) || !slot) {
                g_owned.erase(c);
                return;
            }
            owned = &slot;
        }
        Seen& s = g_pool[c + "|" + e];
        if (!s.name) s.cls = c, s.emerge = e, s.name = owned;
        pc.seen = &s;
    }
    if (pc.seen) pc.seen->lastSeen = now;
}

void ObserveModule(void* module, double now) {
    void* pts[kMaxModulePoints];
    int n = ReadHandles(module, kModuleSpawnPoints, pts, kMaxModulePoints);
    g_moduleTypes.clear();
    for (int i = 0; i < n; ++i) {
        if (!pts[i]) continue;
        Observe(pts[i], now);
        Name cls = 0;
        if (!ReadName(pts[i], kClassToSpawn, &cls) || !cls) continue;
        std::string c = rl::Lower(Text(&cls));
        bool listed = rl::GroupOf(c) != rl::Group::None;
        if (listed && std::find(g_moduleTypes.begin(), g_moduleTypes.end(), c) == g_moduleTypes.end())
            g_moduleTypes.push_back(c);
    }
}

void LogSkip(const std::string& point, const std::string& cls, rl::Outcome o) {
    if (g_skipLogged.size() >= kMaxSkipLines) return;
    if (!g_skipLogged.insert(point + "|" + cls + "|" + std::to_string(static_cast<int>(o))).second) return;
    logger::Info("Randomizer: {}: {} {}", point, cls, rl::OutcomeText(o));
}

// ---- the whole game's types (test only so far: dev rndwhole / rndforce / classload)

using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
NameCtor_t g_nameCtor = nullptr;
std::atomic<int> g_whole{0};  // test: 1: every listed type may stand in, 2: also for enemies the scripts know by name
std::atomic<bool> g_bosses{false};  // [Randomizer] Enemies = + Bosses (All areas, and now and then a boss)
std::atomic<bool> g_poolGame{true};  // [Randomizer] Enemies = All areas
void* g_packages = nullptr;  // the request for every listed type's package (game thread)
bool g_packagesAsked = false, g_packagesReady = false, g_packagesBosses = false;
double g_packagesAt = 0;
std::vector<std::string> g_force;  // game thread: these types in turn, whatever the size
size_t g_forceNext = 0;
std::unordered_map<std::string, Seen> g_all;  // every listed type, its Name made from the text

bool MakeName(Name* out, const char* text) {
    __try {
        g_nameCtor(out, text, false);
        return *out != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using CreateByName_t = void*(__fastcall*)(void** out, const Name* cls);
using Region_t = char*(__fastcall*)(void* sp);
using ClassDesc_t = char*(__fastcall*)(void* creature);
using RegionLevel_t = int(__fastcall*)(const Name* region, const Name* column);
CreateByName_t g_create = nullptr;
Region_t g_region = nullptr;
ClassDesc_t g_classDesc = nullptr;
RegionLevel_t g_regionLevel = nullptr;
constexpr int kLevelOverride = 0x148;
constexpr int kRegionName = 0x18, kDescColumn = 0x1F0;

struct Column {  // of a type: its column in the region level table, and whether New Game Plus raises its level
    Name name = 0;
    int ngp = -1;  // ScaleLevelInNewGamePlus: 1 / 0, -1 = unknown
};
constexpr int kFlags = 0xB8, kNgpBit = 17;  // Actor flags; the object's init scales the level when the bit is set and NG+ is on
std::unordered_map<std::string, Column> g_columns;

bool ReadColumn(void* creature, Name* out) {  // takes its own reference
    __try {
        char* desc = g_classDesc(creature);
        if (!desc) return false;
        g_nameAssign(out, reinterpret_cast<const Name*>(desc + kDescColumn));
        return *out != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadNgp(void* creature) {
    __try {
        return *reinterpret_cast<const uint32_t*>(static_cast<char*>(creature) + kFlags) >> kNgpBit & 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void WriteNgp(void* creature, bool on) {
    __try {
        auto& f = *reinterpret_cast<uint32_t*>(static_cast<char*>(creature) + kFlags);
        f = on ? f | 1u << kNgpBit : f & ~(1u << kNgpBit);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool CreateOne(const Name* cls, void** out) {  // an instance that never enters the world
    __try {
        g_create(out, cls);
        return *out != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The swap that is spawning (game thread): what the table is to answer for its new type.
struct Pending {
    void** out = nullptr;  // the spawn's handle: the new enemy, once it is created
    int level = -1, ngp = -1;
} g_pending;
SafetyHookInline g_levelHook;

// The level table's lookup, asked by the spawn between creating the enemy and initialising it (health, damage and the New
// Game Plus step follow from the level there; set later, only the number would change).
int __fastcall RegionLevelDetour(const Name* region, const Name* column) {
    if (g_pending.level > 0 && OnGameThread()) {
        if (void* m = HandleTarget(g_pending.out)) {
            if (g_pending.ngp >= 0) WriteNgp(m, g_pending.ngp == 1);
            // The DLC types' scripts raise them to Death's level + 1 on their own (ShouldMatchPlayerLevel): not here. The
            // "false" is another script member's (InsidePortal, always false on a new object).
            if (scriptvm::Ready() && scriptvm::MemberText(m, "ShouldMatchPlayerLevel") == "true")
                if (void* no = scriptvm::MemberValue(m, "InsidePortal")) scriptvm::SetMemberValue(m, "ShouldMatchPlayerLevel", no);
        }
        return g_pending.level;
    }
    return g_levelHook.call<int>(region, column);
}

int AreaLevel(void* sp, const Name* column) {
    __try {
        char* region = g_region(sp);
        return region ? g_levelHook.call<int>(reinterpret_cast<const Name*>(region + kRegionName), column) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The level this spawn point gives its own type: what the game would do, for the type before the swap. -1 = unknown.
int OwnLevel(void* sp, const std::string& cls, const Name* name) {
    if (!g_create || !g_region || !g_classDesc || !g_levelHook) return -1;
    auto [it, fresh] = g_columns.try_emplace(cls);
    if (fresh) {
        void* one = nullptr;
        if (CreateOne(name, &one)) {
            ReadColumn(one, &it->second.name);
            it->second.ngp = ReadNgp(one);
            levelscaling::test::Release(one);
        }
    }
    int level = it->second.name ? AreaLevel(sp, &it->second.name) : -1;
    if (level > 0) return level;
    Name raw = 0;
    int over = ReadName(sp, kLevelOverride, &raw) ? static_cast<int>(static_cast<uint32_t>(raw)) : -1;
    return over > 0 ? over : -1;
}

Seen* AnyType(std::string_view cls) {
    const rl::ClassEntry* e = rl::Find(cls);
    const char* listed = e ? e->cls : rl::FindBoss(cls);
    if (!listed) return nullptr;
    if (!g_nameCtor) g_nameCtor = reinterpret_cast<NameCtor_t>(memory::Resolve(patches::kNameCtor));
    if (!g_nameCtor) return nullptr;
    Seen& s = g_all[rl::Lower(listed)];
    if (!s.name) {
        Name& slot = g_ownedNames.emplace_back(0);
        if (!MakeName(&slot, listed)) return nullptr;
        s.cls = rl::Lower(listed);
        s.name = &slot;
    }
    return &s;
}

// The models and animations of every listed type, asked for once, as early as the title screen; about 1 GB of memory. They
// stay until the game closes. Until they are in, spawns keep their type.
void StepPackages(double now) {
    if (g_packagesAsked && g_bosses && !g_packagesBosses && (g_packagesReady || !g_packages)) g_packagesAsked = g_packagesReady = false;  // bosses switched on later
    if (g_packagesReady || !g_enabled || !g_poolGame) return;
    if (!g_packagesAsked) {
        if (!respackage::Available()) {
            g_packagesAsked = true;
            return;
        }
        std::vector<int> ids;
        std::string missing;
        auto want = [&](std::string_view cls) {
            const std::string pack(cls.substr(0, cls.find('/')));
            int id = respackage::Id(pack);
            if (id < 0) missing += " " + pack;
            else if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        };
        for (const rl::ClassEntry& e : rl::kClasses)
            if (!rl::IsTemplate(e.cls)) want(e.cls);
        if (g_bosses)
            for (const char* b : rl::kBosses) want(b);
        g_packagesBosses = g_bosses;
        if (ids.empty()) return;  // the game's package list isn't there yet
        g_packagesAsked = true;
        g_packagesAt = now;
        if (respackage::Load(ids)) g_packages = respackage::LastRequest();
        logger::Info("Randomizer: enemies from the whole game: loading {} packages{}{}", ids.size(),
                     missing.empty() ? "" : "; not found:" + missing, g_packages ? "" : " FAILED");
    } else if (respackage::Done(g_packages)) {
        g_packagesReady = true;
        logger::Info("Randomizer: enemies from the whole game: ready after {:.1f} s", now - g_packagesAt);
    }
}

// ---- hooks (game thread)

// extra: 0 = the spawn point's own enemy, 1.. = one more of it (another draw).
void* SpawnOne(void* sp, void** out, int extra) {
    if (!g_enabled || !sp || !OnGameThread()) return g_spawnHook.call<void*>(sp, out);
    double now = timing::Seconds();
    Observe(sp, now);
    Name cls = 0, npc = 0, emerge = 0;
    if (!ReadName(sp, kClassToSpawn, &cls) || !ReadName(sp, kNpcName, &npc) || !ReadName(sp, kEmergeState, &emerge) ||
        !cls)
        return g_spawnHook.call<void*>(sp, out);

    rl::Request req;
    req.cls = rl::Lower(Text(&cls));
    rl::Group group = rl::GroupOf(req.cls);
    if (group == rl::Group::None) return g_spawnHook.call<void*>(sp, out);  // NPCs, bosses, ...: not even logged
    req.emerge = rl::Lower(Text(&emerge));
    const int whole = g_whole.load(std::memory_order_relaxed) ? g_whole.load() : g_poolGame && g_packagesReady ? 2 : 0;
    if (g_poolGame && !whole) return g_spawnHook.call<void*>(sp, out);  // not loaded yet: the original
    req.named = npc != 0 && whole < 2;
    char pn[160];
    Vec3 at{};
    Pos(sp, &at);
    std::string point = PointName(sp, pn, sizeof pn) ? std::string(pn)
                                                     : std::format("spawn point at ({:.0f}, {:.0f}, {:.0f})", at.x, at.y, at.z);
    if (extra) point += "#" + std::to_string(extra);
    ++g_spawnCounter;
    req.key = g_stable ? rl::StableKey(g_seed, point) : rl::RandomKey(g_nonce, g_spawnCounter);

    std::vector<rl::Candidate> cands;
    std::vector<Seen*> from;
    if (!req.named && whole) {
        for (const rl::ClassEntry& e : rl::kClasses)
            if (Seen* s = rl::Compatible(e.cls, req.cls) && !rl::IsTemplate(e.cls) ? AnyType(e.cls) : nullptr) {
                cands.push_back({s->cls, req.emerge, true, false});
                from.push_back(s);
            }
    } else if (!req.named) {
        for (auto& [k, s] : g_pool) {
            if (now - s.lastSeen > kFresh || rl::GroupOf(s.cls) != group) continue;
            bool inEncounter =
                g_module && std::find(g_moduleTypes.begin(), g_moduleTypes.end(), s.cls) != g_moduleTypes.end();
            cands.push_back({s.cls, s.emerge, Resident(s.name), inEncounter});
            from.push_back(&s);
        }
    }
    rl::Decision d = rl::Pick(req, cands);
    if (whole && !g_force.empty() && !req.named)
        if (Seen* s = AnyType(g_force[g_forceNext++ % g_force.size()])) {
            from.push_back(s);
            d = {rl::Outcome::Swap, static_cast<int>(from.size()) - 1, 1};
        }

    if (whole && g_bosses && g_force.empty() && !npc)
        if (const char* boss = rl::PickBoss(group, point, extra, req.key))
            if (Seen* s = AnyType(boss)) {
                from.push_back(s);
                d = {rl::Outcome::Swap, static_cast<int>(from.size()) - 1, 1};
                logger::Info("Randomizer: {}: a boss, {}", point, boss);
            }

    Spawn info;
    info.spawnPoint = sp;
    info.module = g_module;
    info.spawnPointName = point;
    info.from = req.cls;
    info.to = req.cls;
    info.outcome = d.outcome;
    info.at = at;

    void* result;
    double t0 = timing::Seconds();
    if (d.outcome == rl::Outcome::Swap) {
        Seen* to = from[d.index];
        Name replacement = *to->name;
        // From another area: the special entrance (out of the ceiling, a wall, the ground) belongs to the original; a type
        // that isn't known to use it would wait in it for good, so it spawns with its own default instead.
        const bool foreign = whole && !g_pool.contains(to->cls + "|" + req.emerge);
        int level = foreign ? OwnLevel(sp, req.cls, &cls) : -1;
        WriteName(sp, kClassToSpawn, replacement);  // for this call only; the spawn point keeps its own reference
        if (foreign && emerge) WriteName(sp, kEmergeState, 0);
        if (level > 0) g_pending = {out, level, g_columns[req.cls].ngp};  // many DLC types aren't raised in New Game Plus
        result = g_spawnHook.call<void*>(sp, out);
        g_pending = {};
        WriteName(sp, kClassToSpawn, cls);
        if (foreign && emerge) WriteName(sp, kEmergeState, emerge);
        info.ms = (timing::Seconds() - t0) * 1000.0;
        void* monster = HandleTarget(out);
        if (!monster) {
            logger::Info("Randomizer: {}: {} -> {} created nothing; spawning the original type", point, req.cls,
                         to->cls);
            result = g_spawnHook.call<void*>(sp, out);
        } else {
            info.to = to->cls;
            ++g_swaps;
            bool monsterClass = arena::TestIsMonster(monster);
            info.level = ReadLevel(monster);
            logger::Info("Randomizer: {}: {} -> {} ({}, emerge {}, drawn from {} types{}), enemy {} level {}, spawned "
                         "in {:.1f} ms{}{}{}",
                         point, req.cls, to->cls, rl::GroupName(group), req.emerge.empty() ? "default" : "'" + req.emerge + "'",
                         d.eligible, g_module ? ", encounter " + Hex(g_module) : std::string(), Hex(monster), info.level,
                         info.ms, info.ms > kStallMs ? " (SLOW)" : "", monsterClass ? "" : " (NOT a Monster)",
                         IsBoss(monster) ? " (BOSS flag set)" : "");
        }
        info.monster = HandleTarget(out);
    } else {
        result = g_spawnHook.call<void*>(sp, out);
        info.ms = (timing::Seconds() - t0) * 1000.0;
        info.monster = HandleTarget(out);
        if (info.monster) info.level = ReadLevel(info.monster);
        LogSkip(point, req.cls, d.outcome);
    }
    if (g_testListener && !extra) g_testListener(info);
    return result;
}

std::atomic<double> g_amount{1};
std::atomic<int> g_extras{0};
constexpr int kXpScale = 0x158;  // AISpawnPoint: float, copied to the enemy

void ReleaseSpawned(void* h) { levelscaling::test::Release(h); }

// More enemies: the extra ones first, the spawn point's own one last, so that everything that follows its enemy (the fight that
// waits for it to die, the respawn, the scripts) follows the original. The extra ones carry no scripted name and half the XP.
void* __fastcall SpawnDetour(void* sp, void** out) {
    const double amount = g_amount.load(std::memory_order_relaxed);
    if (amount > 1 && sp && OnGameThread()) {
        Name cls = 0, npc = 0, xp = 0;
        if (ReadName(sp, kClassToSpawn, &cls) && cls && ReadName(sp, kNpcName, &npc) && ReadName(sp, kXpScale, &xp)) {
            const std::string c = rl::Lower(Text(&cls));
            char pn[160];
            const std::string point = PointName(sp, pn, sizeof pn) ? pn : "";
            const int n = rl::Extras(amount, rl::GroupOf(c), rl::StableKey(g_seed, "more " + point));
            for (int i = 1; i <= n; ++i) {
                float half = 0;
                std::memcpy(&half, &xp, sizeof half);
                half *= rl::kExtraXp;
                if (npc) WriteName(sp, kNpcName, 0);
                std::memcpy(static_cast<char*>(sp) + kXpScale, &half, sizeof half);
                void* one = nullptr;
                SpawnOne(sp, &one, i);
                std::memcpy(static_cast<char*>(sp) + kXpScale, &xp, sizeof half);
                if (npc) WriteName(sp, kNpcName, npc);
                if (one) {
                    ++g_extras;
                    if (g_extras <= 300) logger::Info("MoreEnemies: {} ({}): one more, {}", point, c, Hex(one));
                    ReleaseSpawned(one);
                }
            }
        }
    }
    void* r = SpawnOne(sp, out, 0);
    if (auto* watch = g_spawnWatch) {
        Name cls = 0;
        if (sp && OnGameThread() && ReadName(sp, kClassToSpawn, &cls) && cls) watch(rl::Lower(Text(&cls)).c_str(), HandleTarget(out));
    }
    return r;
}

void __fastcall TickDetour(void* sp, float dt) {
    g_tickHook.call<void>(sp, dt);
    if (g_enabled && sp && OnGameThread()) Observe(sp, timing::Seconds());
}

void OnStep(void* module, bool before) {
    if (!before) {
        g_module = nullptr;
        g_moduleTypes.clear();
        return;
    }
    g_module = module;
    if (g_enabled && module && OnGameThread()) ObserveModule(module, timing::Seconds());
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    bool loading = framelimiter::Loading();
    if (loading && !g_wasLoading) {  // the world goes: spawn point pointers may come back as other objects
        g_points.clear();
        for (auto& [k, s] : g_pool) s.lastSeen = -1e9;
    }
    g_wasLoading = loading;
    double now = timing::Seconds();
    StepPackages(now);
    if (now - g_lastPrune < 5.0) return;
    g_lastPrune = now;
    for (auto it = g_points.begin(); it != g_points.end();)
        it = now - it->second.lastSeen > 10.0 ? g_points.erase(it) : std::next(it);
}

uintptr_t CallTarget(uintptr_t insn) {
    return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
}
}  // namespace

void Reload() {
    const std::wstring from = config::GetString(kSection, L"Enemies");
    const bool bosses = _wcsicmp(from.c_str(), L"+ Bosses") == 0;  // All areas, and now and then a boss
    bool game = bosses || _wcsicmp(from.c_str(), L"All areas") == 0;
    if (g_bosses.exchange(bosses) != bosses) logger::Info("Randomizer: bosses {}", bosses ? "now and then" : "never");
    bool enabled = (kAvailable || g_forTest) && (game || _wcsicmp(from.c_str(), L"Same area") == 0);
    bool stable = config::GetBool(kSection, L"Stable", true);
    int seed = config::GetInt(kSection, L"Seed", 1);
    const std::wstring more = config::GetString(kSection, L"Amount");
    const double amount = kAvailable || g_forTest ? rl::AmountOf(std::string(more.begin(), more.end())) : 1;
    if (g_amount.exchange(amount) != amount) logger::Info("MoreEnemies: {}x", amount);
    if (seed < 0 || seed > 9999) seed = 1;
    bool was = g_enabled.exchange(enabled);
    bool wasStable = g_stable.exchange(stable);
    bool wasGame = g_poolGame.exchange(game);
    uint32_t wasSeed = g_seed.exchange(static_cast<uint32_t>(seed));
    if (was != enabled || wasStable != stable || wasGame != game || wasSeed != static_cast<uint32_t>(seed))
        logger::Info("Randomizer: {}{}{}", enabled ? "on" : "off",
                     !enabled ? "" : game ? ", enemies from the whole game" : ", enemies from the same area",
                     enabled ? (stable ? std::format(", same swaps every time (seed {})", seed) : std::string(", new draw every spawn"))
                             : std::string());
}

void SetTestListener(void (*fn)(const Spawn&)) { g_testListener = fn; }
void SetSpawnWatch(void (*fn)(const char*, void*)) { g_spawnWatch = fn; }
int Swaps() { return g_swaps; }

std::string SetTestWhole(int mode, const std::string& force) {
    if (!g_spawnHook) return "randomizer not installed (flag file DS2Fix_randomizertest at launch)";
    std::vector<std::string> types;
    for (size_t at = 0; at < force.size();) {
        size_t comma = std::min(force.find(',', at), force.size());
        types.push_back(force.substr(at, comma - at));
        if (!rl::Find(types.back()) && !rl::FindBoss(types.back())) return "not a listed type: " + types.back();
        at = comma + 1;
    }
    g_whole = mode;
    g_force = types;
    g_forceNext = 0;
    return std::format("whole game {}{}", mode, force.empty() ? "" : ", in turn " + force);
}

std::string TestLoadClass(const std::string& cls) {
    if (!g_registry || !g_findClass) return "randomizer not installed (flag file DS2Fix_randomizertest at launch)";
    Seen* s = AnyType(cls);
    if (!s) return "not a listed type: " + cls;
    bool there = Resident(s->name);
    double t0 = timing::Seconds();
    void* p = LoadClass(s->name);
    return std::format("{} {} in {:.1f} ms -> {}", s->cls, there ? "was there" : "loaded",
                       (timing::Seconds() - t0) * 1000.0, p ? "ok" : "NOTHING");
}

std::string TestTypes() {
    std::string out;
    for (const rl::ClassEntry& e : rl::kClasses) out += (out.empty() ? "" : " ") + std::string(e.cls);
    return out;
}
bool Enabled() { return g_enabled; }

void Install(const std::wstring& gameDir) {
    if (!kAvailable) {
        if (GetFileAttributesW((gameDir + L"DS2Fix_randomizertest").c_str()) == INVALID_FILE_ATTRIBUTES) {
            logger::Info("Randomizer: not installed: disabled ([Randomizer] in DS2Fix.ini is ignored)");
            return;
        }
        logger::Info("Randomizer: untested, installed only for the test probe (DS2Fix_randomizertest)");
        g_forTest = true;
    }
    LARGE_INTEGER qpc;
    QueryPerformanceCounter(&qpc);
    g_nonce = rl::Mix(static_cast<uint64_t>(qpc.QuadPart) ^ GetCurrentProcessId());

    if (uintptr_t site = memory::Resolve(patches::kItemListEntry))
        g_nameStr = reinterpret_cast<NameStr_t>(CallTarget(site + patches::kItemListEntryCStrCall));
    uintptr_t spawn = memory::Resolve(patches::kSpawnPointSpawn);
    uintptr_t tick = memory::Resolve(patches::kSpawnPointTick);
    uintptr_t create = spawn ? CallTarget(spawn + patches::kSpawnPointCreateCall) : 0;
    if (spawn) g_nameAssign = reinterpret_cast<NameAssign_t>(CallTarget(spawn + patches::kSpawnPointNameAssignCall));
    if (create) {
        auto* b = reinterpret_cast<const uint8_t*>(create + patches::kCreateRegistryLoad);
        if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D)
            g_registry = reinterpret_cast<void**>(memory::RelTarget(create + patches::kCreateRegistryLoad, 3, 7));
        g_findClass = reinterpret_cast<FindClass_t>(CallTarget(create + patches::kCreateFindCall));
    }
    if (spawn) {
        g_create = reinterpret_cast<CreateByName_t>(create);
        g_region = reinterpret_cast<Region_t>(CallTarget(spawn + patches::kSpawnPointRegionCall));
        g_classDesc = reinterpret_cast<ClassDesc_t>(CallTarget(spawn + patches::kSpawnPointDescCall));
        g_regionLevel = reinterpret_cast<RegionLevel_t>(CallTarget(spawn + patches::kSpawnPointLevelCall));
        if (!g_create || !g_region || !g_classDesc || !g_regionLevel)
            logger::Write("Randomizer: level lookup not found: types from other areas keep their own level");
    }
    Reload();
    if (!g_nameStr || !spawn || !tick || !g_nameAssign || !g_registry || !g_findClass) {
        logger::Info("Randomizer: NOT installed (name {}, spawn {}, update {}, name assign {}, registry {}, lookup {})",
                     g_nameStr != nullptr, spawn != 0, tick != 0, g_nameAssign != nullptr, g_registry != nullptr,
                     g_findClass != nullptr);
        return;
    }
    hooks::Inline(g_spawnHook, reinterpret_cast<void*>(spawn), reinterpret_cast<void*>(&SpawnDetour));
    hooks::Inline(g_tickHook, reinterpret_cast<void*>(tick), reinterpret_cast<void*>(&TickDetour));
    if (!g_spawnHook || !g_tickHook) {
        logger::Info("Randomizer: NOT installed (hook on the spawn {}, on the spawn point update {})",
                     g_spawnHook ? "ok" : "FAILED", g_tickHook ? "ok" : "FAILED");
        g_spawnHook = {};
        g_tickHook = {};
        return;
    }
    if (g_regionLevel)
        hooks::Inline(g_levelHook, reinterpret_cast<void*>(g_regionLevel), reinterpret_cast<void*>(&RegionLevelDetour));
    arena::SetSpawnStepListener(&OnStep);
    framelimiter::AddTickListener(&OnTick);
    logger::Write("Randomizer: installed");
}
}  // namespace fixes::randomizer
