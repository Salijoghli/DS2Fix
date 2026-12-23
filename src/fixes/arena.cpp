// Stuck enemies in arena fights. Always on.
//
// How the game runs a locked fight (worlds.bin visual scripts, e.g. Z1_OS_08_01_VSM_GatedCombat, the Forge Lands
// construct fight behind the port gates, or Z2_MD1_RM12_Combat_VSM): a trigger region starts the script; it closes
// the gates (InvokeMethodModule turnOn on the gate objects), and one or more SpawnMonsterEventModules spawn the waves
// at their spawn points (AISpawnPoint objects named in the module's SpawnPoints, e.g. Z1_OS_08_01_SpnPnt_ConM_01 with
// ClassToSpawn construct_champion_medium). The module's outputs are "Per Kill", "Wave Dead", "Done Spawning" and
// "All Dead"; the script opens the gates, stops the combat music and sets its save flag (e.g. gatecombatdone) from
// "All Dead", directly or through an AccumulatorModule counting several modules' "All Dead".
//
// In the exe (patches.h kArenaSpawnStep): the module keeps the enemies it is waiting for in its alive list (+0xE8,
// handles, count +0xF0; the script variable NumAlive is that count). Its spawn step adds each new enemy there; its
// event handler takes one off on the enemy's onDead or onExitBroadphase (falling out of the world counts as dead) and
// fires "All Dead" when the list is empty. Nothing else removes an enemy, so one stuck alive where Death can't reach
// it keeps the gates shut for good.
//
// The fix: a hook on the spawn step notes every module that spawns (keeping a reference so the pointer stays valid).
// Once a second in gameplay, for each module with enemies on its alive list: the fight's area is the circle around
// its spawn points plus a margin, the floor the lowest spawn point (arenalogic.h). While Death is in that area, each
// enemy on the list is watched (arenalogic::Watch): outside the area or below its floor for 20 s, or far from Death
// for 30 s without getting closer while standing still or while the game's own path check (its nav agent's
// "target reachable", what fires the monster's onTargetUnreachable) says it can't get to him. Then it is moved
// with the game's Monster.warp onto the spawn point of the fight that is about 8 m from Death (at least 4 m, at his
// height if possible), and its AI carries on from there. At most twice per enemy; everything is logged
// ("Arena: ..."). Nothing is killed and nothing is saved.
//
// Fights built without a SpawnMonsterEventModule (enemies placed in the level and counted by their own onDead) are
// not covered.
//
// Spawn points seen (fix, 2026-12-02): the module empties its spawn point list right after its last spawn ("Done
// Spawning": the spawn step at 0x1406B47D1 clears +0xB8 after firing output 2; a log from play showed "7 spawn points"
// becoming "0 spawn points, area around (0, 0, 0)" as the last wave came). The area was worked out from that live list
// every second, so once spawning was over every fight had no area, Death was never "inside" and a stuck last enemy was
// never brought back: the gates (and the room's exits) stayed shut. Now the spawn step's hook reads the list before
// each step, and every spawn point seen stays in the fight's PointSet (arenalogic.h) for its area and the bring-back
// places. Logged once per fight ("... spawning done ...").
#include "fixes/arena.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>
#include <unordered_map>
#include <vector>

#include <safetyhook.hpp>

#include "buildcheck.h"
#include "inlinehook.h"

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "crashlog.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::arena {
namespace {
using arenalogic::Arena;
using arenalogic::Dist;
using arenalogic::Reason;
using arenalogic::Vec3;

using Name = uint64_t;
using NameStr_t = const char*(__fastcall*)(const Name*);
using GetPlayer_t = void*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float*);
using Warp_t = void(__fastcall*)(void*, const float*);
using GetClass_t = void*(__fastcall*)(void*);
using IsA_t = bool(__fastcall*)(void*, void*);
using VBool_t = bool(__fastcall*)(void*);

// SpawnMonsterEventModule
constexpr int kSpawnPoints = 0xB8;  // array of AISpawnPoint handles, count at +8
constexpr int kAlive = 0xE8;        // array of the spawned enemies still alive, count at +8
// Monster / WorldObject
constexpr int kGetPosSlot = 0x70;     // WorldObject vtable: getPosition(this, float out[4]) -> out
constexpr int kStats = 0x3D0;         // Character: float* stats (+0 health)
constexpr int kNavAgent = 0xC18;      // Monster: nav agent (pathing)
constexpr int kReachableSlot = 0x90;  // nav agent vtable: target reachable (path status <= 1 on the ground agent)
constexpr int kSpawnPointName = 0x988;  // Monster: Name of the spawn point it came from
constexpr int kMaxList = 64;
constexpr double kCheckAfter = 3.0;  // log where a brought-back enemy is this long afterwards
constexpr float kLift = 20.f;        // put it a little above the spawn point, like a spawn

SafetyHookInline g_spawnHook;
void** g_monsterClass = nullptr;
Warp_t g_warp = nullptr;
bool g_testOn = true;  // game thread; dev sw=arena
NameStr_t g_nameStr = nullptr;
GetPlayer_t g_getPlayer = nullptr;

struct Fight {
    void* module = nullptr;  // referenced while tracked
    bool logged = false;
    int alive = 0;
    Arena area;
    bool playerInside = false;
    arenalogic::PointSet seen;  // every spawn point seen while the fight ran (the game empties its list when done)
    bool loggedDone = false;    // "spawning done" logged
};
struct Enemy {
    arenalogic::Watch watch;
    bool seen = false;
    double checkAt = 0;  // > 0: log its position then (after a bring-back)
    Vec3 warpedTo;
};
std::vector<Fight> g_fights;
std::unordered_map<void*, Enemy> g_enemies;
bool g_wasLoading = false;
double g_lastPoll = 0;
double g_outsideSeconds = arenalogic::Watch::kOutsideSeconds, g_stuckSeconds = arenalogic::Watch::kStuckSeconds;
int g_rescues = 0;

// ---- guarded game access (no C++ objects in these: SEH)

void AddRef(void* p) { _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8)); }

bool Release(void* p) {  // the game's intrusive reference count (+8); the last one runs the deleting destructor
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

long RefCount(void* p) {
    __try {
        return *reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Copies a game array of handles ({T** data; int count; ...} at obj+off). Returns the count (up to cap), -1 if
// unreadable.
int ReadList(void* obj, int off, void** out, int cap) {
    __try {
        auto* base = static_cast<char*>(obj) + off;
        void** data = *reinterpret_cast<void***>(base);
        int n = *reinterpret_cast<int*>(base + 8);
        if (n < 0 || n > 4096) return -1;
        if (n > 0 && !data) return -1;
        if (n > cap) n = cap;
        for (int i = 0; i < n; ++i) out[i] = data[i];
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool PosGuarded(void* obj, Vec3* out) {
    if (!obj) return false;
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

float Health(void* monster) {  // -1 = unreadable
    __try {
        float* stats = *reinterpret_cast<float**>(static_cast<char*>(monster) + kStats);
        return stats ? stats[0] : -1.f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.f;
    }
}

int ReachableGuarded(void* monster) {  // 1 / 0 = the game's answer, -1 = no nav agent / unreadable
    __try {
        void* agent = *reinterpret_cast<void**>(static_cast<char*>(monster) + kNavAgent);
        if (!agent) return -1;
        auto fn = *reinterpret_cast<VBool_t*>(*reinterpret_cast<char**>(agent) + kReachableSlot);
        return fn(agent) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool IsMonster(void* obj) {
    __try {
        void* monsterClass = *g_monsterClass;
        if (!monsterClass) return false;
        void* cls = (*reinterpret_cast<GetClass_t**>(obj))[1](obj);
        return cls && (*reinterpret_cast<IsA_t**>(cls))[4](cls, monsterClass);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WarpGuarded(void* monster, const Vec3& to) {
    alignas(16) float p[4] = {to.x, to.y, to.z, 0.f};
    __try {
        g_warp(monster, p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game calls above with the crash logger told that a fault inside them is expected (their guard takes it): the
// arena path query faulted inside the game for one enemy in a player's log (2026-12-17, exe+0x57FE80) and the dump
// that followed cost 219 ms.
int Reachable(void* monster) {
    crashlog::ExpectedFault expected;
    return ReachableGuarded(monster);
}
bool Pos(void* obj, Vec3* out) {
    crashlog::ExpectedFault expected;
    return PosGuarded(obj, out);
}
bool Warp(void* monster, const Vec3& to) {
    crashlog::ExpectedFault expected;
    return WarpGuarded(monster, to);
}

void SpawnPointName(void* monster, char* out, size_t cap) {
    __try {
        const Name* n = reinterpret_cast<const Name*>(static_cast<char*>(monster) + kSpawnPointName);
        const char* s = *n ? g_nameStr(n) : "";
        strncpy_s(out, cap, s && *s ? s : "?", _TRUNCATE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        strncpy_s(out, cap, "?", _TRUNCATE);
    }
}

void* VTable(void* obj) {
    __try {
        return *reinterpret_cast<void**>(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* Player() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// ---- hook (game thread)

void (*g_stepListener)(void*, bool) = nullptr;
void (*g_spawnedListener)(void*) = nullptr;
void NoteSpawnPoints(void* module);  // below

// Tracks the module (from its first step on) and keeps its spawn points: read before the step, which may be the last
// one (the game empties the list after it), and after it.
void __fastcall SpawnStepDetour(void* module, void* a, void* b, void* c) {
    if (module) {
        bool known = false;
        for (const Fight& f : g_fights) known |= f.module == module;
        if (!known && g_fights.size() < 32) {
            AddRef(module);  // `this` of a running method: alive
            Fight f;
            f.module = module;
            g_fights.push_back(f);
        }
        NoteSpawnPoints(module);
    }
    if (g_stepListener) g_stepListener(module, true);
    void* before[kMaxList];
    int nBefore = g_spawnedListener && module ? ReadList(module, kAlive, before, kMaxList) : -1;
    g_spawnHook.call<void>(module, a, b, c);
    if (g_stepListener) g_stepListener(module, false);
    if (nBefore >= 0) {  // the step's new enemies, for the sound captions ("Enemies appearing")
        void* after[kMaxList];
        int n = ReadList(module, kAlive, after, kMaxList);
        for (int i = nBefore; i < n; ++i)
            if (after[i]) g_spawnedListener(after[i]);
    }
    if (module) NoteSpawnPoints(module);
}

// ---- game thread

uintptr_t Rva(void* p) { return p ? reinterpret_cast<uintptr_t>(p) - memory::ModuleBase() : 0; }

std::string Text(const Vec3& v) {
    char b[64];
    std::snprintf(b, sizeof b, "(%.0f, %.0f, %.0f)", v.x, v.y, v.z);
    return b;
}

std::string EnemyText(void* monster) {
    char sp[96];
    SpawnPointName(monster, sp, sizeof sp);
    char b[160];
    std::snprintf(b, sizeof b, "enemy from spawn point %s (vtable RVA %#llx)", sp,
                  static_cast<unsigned long long>(Rva(VTable(monster))));
    return b;
}

void DropFight(size_t i, const char* why) {
    Fight& f = g_fights[i];
    if (f.logged && why) logger::Info("Arena: encounter {:#x}: {}", reinterpret_cast<uintptr_t>(f.module), why);
    Release(f.module);
    g_fights.erase(g_fights.begin() + static_cast<std::ptrdiff_t>(i));
}

void DropAll() {
    while (!g_fights.empty()) DropFight(g_fights.size() - 1, nullptr);
    g_enemies.clear();
}

struct Points {
    Vec3 p[kMaxList];
    int n = 0;
};

Points SpawnPoints(void* module) {
    Points pts;
    void* sp[kMaxList];
    int n = ReadList(module, kSpawnPoints, sp, kMaxList);
    for (int i = 0; i < n; ++i)
        if (sp[i] && Pos(sp[i], &pts.p[pts.n])) ++pts.n;
    return pts;
}

Fight* FindFight(void* module) {
    for (Fight& f : g_fights)
        if (f.module == module) return &f;
    return nullptr;
}

// The module's live spawn points go into the fight's remembered set (game thread: spawn step and poll).
void NoteSpawnPoints(void* module) {
    Fight* f = FindFight(module);
    if (!f) return;
    Points live = SpawnPoints(module);
    f->seen.AddAll(live.p, live.n);
}

// The points the fight's area and the bring-back places come from: every one seen.
Points FightPoints(const Fight& f) {
    Points pts;
    for (int i = 0; i < f.seen.n && pts.n < kMaxList; ++i) pts.p[pts.n++] = f.seen.p[i];
    return pts;
}

void BringBack(void* monster, Enemy& e, Reason why, const Vec3& from, const Vec3& player, const Points& pts,
               const Arena& area, int reachable, double now) {
    const char* reach = reachable < 0 ? "unknown" : (reachable ? "yes" : "no");
    if (why == Reason::GaveUp) {
        logger::Info("Arena: {} at {} is stuck again after {} bring-backs; leaving it alone ({} from Death, path to "
                     "him: {})",
                     EnemyText(monster), Text(from), arenalogic::Watch::kMaxRescues, Dist(from, player), reach);
        return;
    }
    int idx = arenalogic::PickDestination(pts.p, pts.n, player, area);
    if (idx < 0) {
        logger::Info("Arena: {} at {} is stuck ({}) but the fight has no spawn point to put it on", EnemyText(monster),
                     Text(from), arenalogic::ReasonText(why));
        return;
    }
    Vec3 to = pts.p[idx];
    to.z += kLift;
    bool monsterClass = IsMonster(monster);
    bool ok = monsterClass && Warp(monster, to);
    Vec3 now3{};
    bool read = Pos(monster, &now3);
    logger::Info("Arena: {} stuck: {} (Death inside the fight's area, {:.0f} from him, path to him: {}, health {:.0f}); "
                 "{} from {} to spawn point {} of the fight at {} ({:.0f} from Death){}; bring-back {} of {}",
                 EnemyText(monster), arenalogic::ReasonText(why), Dist(from, player), reach, Health(monster),
                 ok ? "brought it back" : (monsterClass ? "Monster.warp FAILED" : "not a Monster, NOT moved"),
                 Text(from), idx, Text(to), arenalogic::DistXY(to, player),
                 read ? ", now at " + Text(now3) : std::string(), e.watch.Rescues(), arenalogic::Watch::kMaxRescues);
    if (ok) {
        ++g_rescues;
        e.checkAt = now + kCheckAfter;
        e.warpedTo = to;
    }
}

void OnTick() {
    bool loading = framelimiter::Loading();
    if (loading && !g_wasLoading && !g_fights.empty()) {
        logger::Info("Arena: level load, {} encounter(s) no longer watched", g_fights.size());
        DropAll();
    }
    g_wasLoading = loading;
    if (loading || !gamestate::InGameplay()) return;  // cutscenes, menus, pause: the waits are held
    double now = timing::Seconds();
    double dt = g_lastPoll > 0 ? now - g_lastPoll : 0;
    if (g_lastPoll > 0 && dt < 1.0) return;
    g_lastPoll = now;
    if (g_fights.empty()) {
        g_enemies.clear();
        return;
    }
    Vec3 player;
    if (!Pos(Player(), &player)) return;

    for (auto& [m, e] : g_enemies) e.seen = false;
    for (size_t i = g_fights.size(); i-- > 0;) {
        Fight& f = g_fights[i];
        long refs = RefCount(f.module);
        if (refs <= 1) {  // only DS2Fix still holds it: its script was unloaded
            DropFight(i, "unloaded");
            continue;
        }
        void* alive[kMaxList];
        int n = ReadList(f.module, kAlive, alive, kMaxList);
        if (n <= 0) {
            DropFight(i, n < 0 ? "alive list unreadable, no longer watched" : "no enemies left alive (fight over)");
            continue;
        }
        Points live = SpawnPoints(f.module);
        f.seen.AddAll(live.p, live.n);
        Points pts = FightPoints(f);
        f.area = arenalogic::MakeArena(pts.p, pts.n);
        f.playerInside = f.area.HasPlayer(player);
        if (!f.logged || n > f.alive) {
            logger::Info("Arena: encounter {:#x}: {} enemies alive, {} spawn points ({} seen), area around {} radius "
                         "{:.0f}, Death {} ({:.0f} from its centre)",
                         reinterpret_cast<uintptr_t>(f.module), n, live.n, f.seen.n, Text(f.area.center), f.area.radius,
                         f.playerInside ? "inside" : "outside", arenalogic::DistXY(player, f.area.center));
            f.logged = true;
        }
        if (live.n == 0 && f.seen.n > 0 && !f.loggedDone) {
            f.loggedDone = true;
            logger::Info("Arena: encounter {:#x}: spawning done (the game emptied its spawn point list); the area "
                         "stays the {} spawn points seen (radius {:.0f})",
                         reinterpret_cast<uintptr_t>(f.module), f.seen.n, f.area.radius);
        }
        f.alive = n;
        for (int k = 0; k < n; ++k) {
            void* monster = alive[k];
            if (!monster) continue;
            Enemy& e = g_enemies[monster];
            if (e.seen) continue;  // on two lists: once is enough
            e.seen = true;
            e.watch.outsideSeconds = g_outsideSeconds;
            e.watch.stuckSeconds = g_stuckSeconds;
            Vec3 pos;
            if (Health(monster) <= 0.f || !Pos(monster, &pos)) {
                e.watch.Reset();
                continue;
            }
            if (e.checkAt > 0 && now >= e.checkAt) {
                e.checkAt = 0;
                logger::Info("Arena: {} {:.0f} s after the bring-back: at {} ({:.0f} from where it was put, {:.0f} from "
                             "Death, {} the fight's area)",
                             EnemyText(monster), kCheckAfter, Text(pos), Dist(pos, e.warpedTo), Dist(pos, player),
                             f.area.Inside(pos) && !f.area.Below(pos) ? "inside" : "OUTSIDE");
            }
            if (!f.playerInside || !f.area.valid || !g_testOn) {
                e.watch.Reset();
                continue;
            }
            int reachable = Reachable(monster);
            arenalogic::Sample s{pos, player, reachable != 0};
            Reason why = e.watch.Step(s, f.area, dt);
            if (why != Reason::None) BringBack(monster, e, why, pos, player, pts, f.area, reachable, now);
        }
    }
    for (auto it = g_enemies.begin(); it != g_enemies.end();) it = it->second.seen ? std::next(it) : g_enemies.erase(it);
}

}  // namespace

bool TestPick(void** monster, Arena* area) {
    Vec3 player;
    if (!Pos(Player(), &player)) return false;
    float bestD = 1e30f;
    for (const Fight& f : g_fights) {
        Points pts = FightPoints(f);
        Arena a = arenalogic::MakeArena(pts.p, pts.n);
        if (!a.HasPlayer(player)) continue;
        void* alive[kMaxList];
        int n = ReadList(f.module, kAlive, alive, kMaxList);
        for (int k = 0; k < n; ++k) {
            Vec3 p;
            if (!alive[k] || Health(alive[k]) <= 0.f || !Pos(alive[k], &p) || !IsMonster(alive[k])) continue;
            float d = Dist(p, player);
            if (d < bestD) bestD = d, *monster = alive[k], *area = a;
        }
    }
    return bestD < 1e30f;
}

void SetSpawnStepListener(void (*fn)(void* module, bool before)) { g_stepListener = fn; }
void SetSpawnedListener(void (*fn)(void* enemy)) { g_spawnedListener = fn; }


bool TestSpawnPoints(void* monster, int* live, int* seen) {
    for (const Fight& f : g_fights) {
        void* alive[kMaxList];
        int n = ReadList(f.module, kAlive, alive, kMaxList);
        for (int k = 0; k < n; ++k)
            if (alive[k] == monster) {
                *live = SpawnPoints(f.module).n;
                *seen = f.seen.n;
                return true;
            }
    }
    return false;
}
float TestHealth(void* monster) { return monster ? Health(monster) : -1.f; }
bool TestIsMonster(void* obj) { return obj && g_monsterClass && IsMonster(obj); }

bool TestPosition(void* monster, Vec3* out) { return Pos(monster, out); }
bool TestPlayer(Vec3* out) { return Pos(Player(), out); }
bool TestWarp(void* monster, const Vec3& pos) { return g_warp && IsMonster(monster) && Warp(monster, pos); }
bool WarpMonster(void* obj, const Vec3& pos) { return obj && g_warp && g_monsterClass && IsMonster(obj) && Warp(obj, pos); }

bool TestInFight(void* monster) {
    for (const Fight& f : g_fights) {
        void* alive[kMaxList];
        int n = ReadList(f.module, kAlive, alive, kMaxList);
        for (int k = 0; k < n; ++k)
            if (alive[k] == monster) return true;
    }
    return false;
}

int Rescues(void* monster) {
    auto it = g_enemies.find(monster);
    return it == g_enemies.end() ? 0 : it->second.watch.Rescues();
}

void SetTestEnabled(bool on) { g_testOn = on; }

void SetTestTimes(double outsideSeconds, double stuckSeconds) {
    g_outsideSeconds = outsideSeconds;
    g_stuckSeconds = stuckSeconds;
    logger::Info("Arena: test waits: outside {:.0f} s, stuck {:.0f} s", outsideSeconds, stuckSeconds);
}

void Install() {
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (uintptr_t site = memory::Resolve(patches::kItemListEntry))
        g_nameStr = reinterpret_cast<NameStr_t>(call(site + patches::kItemListEntryCStrCall));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_warp = reinterpret_cast<Warp_t>(memory::Resolve(patches::kMonsterWarp));
    if (uintptr_t ref = memory::Resolve(patches::kArenaMonsterClassRef)) {
        auto* b = reinterpret_cast<const uint8_t*>(ref);
        if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x15) g_monsterClass = reinterpret_cast<void**>(memory::RelTarget(ref, 3, 7));
    }
    uintptr_t step = memory::Resolve(patches::kArenaSpawnStep);
    if (!g_nameStr || !g_getPlayer || !g_warp || !g_monsterClass || !step) {
        logger::Info("Arena: stuck-enemy fix NOT installed (name {}, player {}, warp {}, Monster class {}, spawn step {})",
                     g_nameStr != nullptr, g_getPlayer != nullptr, g_warp != nullptr, g_monsterClass != nullptr,
                     step != 0);
        buildcheck::MarkOff(buildcheck::Feature::Arena);
        return;
    }
    hooks::Inline(g_spawnHook, reinterpret_cast<void*>(step), reinterpret_cast<void*>(&SpawnStepDetour));
    if (!g_spawnHook) {
        logger::Info("Arena: stuck-enemy fix NOT installed (hook on the spawn step at {:#x} failed)", step);
        buildcheck::MarkOff(buildcheck::Feature::Arena);
        return;
    }
    framelimiter::AddTickListener(OnTick);
    logger::Write("Arena: stuck-enemy fix installed");
}
}  // namespace fixes::arena
