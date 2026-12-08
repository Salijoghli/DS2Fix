// Enemy randomizer test probe (see randomizertest.h).
#include "randomizertest.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <unordered_map>
#include <vector>

#include "arenalogic.h"
#include "config.h"
#include "fixes/arena.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/randomizer.h"
#include "log.h"
#include "timing.h"

namespace randomizertest {
namespace {
namespace arena = fixes::arena;
namespace rz = fixes::randomizer;
using arenalogic::Vec3;

constexpr double kSettle = 5.0;      // after the first swapped encounter spawn, before the check
constexpr double kWatch = 120.0;     // seconds of play to watch them die
constexpr double kLeaveList = 10.0;  // a dead enemy must be off the alive list by then
constexpr float kNearSpawn = 2500.f;
constexpr int kMaxKept = 16;
constexpr int kLevelGap = 3;        // a swapped enemy's level may differ this much from its original type's in the area
constexpr double kStallFail = 250;  // ms: a swapped spawn this slow is a visible hitch (a type that had to load)

enum class Step { Wait, Collect, Watch, Done };
Step g_step = Step::Wait;
double g_waitLimit = 600;
double g_played = 0, g_last = 0, g_t = 0;
bool g_wasLoading = false;
int g_spawns = 0, g_swapsSeen = 0, g_encounterSpawns = 0;

struct Kept {
    void* monster = nullptr;  // referenced
    void* module = nullptr;
    std::string from, to, point;
    bool swapped = false;
    Vec3 at;
    double deadAt = 0;  // > 0: first seen dead (play time)
    bool offList = false;
};
std::vector<Kept> g_kept;
void* g_module = nullptr;  // the encounter under test
// The level the area gave each type that spawned as itself (spawn level, before NG+ / DS2Fix scaling), since the last
// loading screen; the level check compares swapped enemies against their original type's.
std::unordered_map<std::string, int> g_areaLevel;
struct LevelCase {
    std::string point, from, to;
    int level = -1;
};
std::vector<LevelCase> g_levelCases;  // swapped spawns whose original type's level wasn't known yet
int g_levelChecked = 0, g_levelBad = 0;
double g_maxSwapMs = 0, g_maxKeptMs = 0;
std::string g_slowest;

void CheckLevel(const LevelCase& c) {
    auto it = g_areaLevel.find(c.from);
    if (it == g_areaLevel.end() || c.level < 0) return;
    ++g_levelChecked;
    int gap = c.level - it->second;
    bool ok = gap <= kLevelGap && gap >= -kLevelGap;
    if (!ok) ++g_levelBad;
    logger::Info("RandomizerTest: level at {}: {} -> {} got level {}, {} spawns at level {} here: {}", c.point, c.from,
                 c.to, c.level, c.from, it->second, ok ? "OK" : "LEVEL MISMATCH");
}

void AddRef(void* p) { _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8)); }

void Release(void* p) {  // the game's intrusive reference count (+8); the last one runs the deleting destructor
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

std::string Text(const Vec3& v) { return std::format("({:.0f}, {:.0f}, {:.0f})", v.x, v.y, v.z); }

void Finish(const char* verdict, const std::string& why) {
    for (Kept& k : g_kept)
        if (k.monster) Release(k.monster);
    g_kept.clear();
    rz::SetTestListener(nullptr);
    // The level and hitch checks run over every spawn seen, not only the encounter's.
    std::string extra = std::format("; levels: {} swaps compared with their original type in the area, {} off by more "
                                    "than {}; slowest swapped spawn {:.1f} ms{}, slowest kept {:.1f} ms",
                                    g_levelChecked, g_levelBad, kLevelGap, g_maxSwapMs,
                                    g_slowest.empty() ? "" : " at " + g_slowest, g_maxKeptMs);
    if (std::strcmp(verdict, "PASS") == 0 && g_levelBad > 0) verdict = "FAIL";
    if (std::strcmp(verdict, "PASS") == 0 && g_maxSwapMs > kStallFail) verdict = "FAIL";
    logger::Info("RandomizerTest: RESULT {} {}{} (spawns of listed types seen {}, swaps {}, randomizer swaps in total {})",
                 verdict, why, extra, g_spawns, g_swapsSeen, rz::Swaps());
    logger::Write("RandomizerTest: the randomizer stays on until the game is restarted (DS2Fix.ini unchanged)");
    g_step = Step::Done;
}

void OnSpawn(const rz::Spawn& s) {
    if (g_step == Step::Done) return;
    ++g_spawns;
    bool swapped = s.outcome == randomizerlogic::Outcome::Swap;
    if (swapped) ++g_swapsSeen;
    if (s.module) ++g_encounterSpawns;
    logger::Info("RandomizerTest: spawn at {} {}: {}{} -> {}{}, level {}, {:.1f} ms", s.spawnPointName, Text(s.at),
                 s.from, swapped ? "" : std::string(" ") + randomizerlogic::OutcomeText(s.outcome), s.to,
                 s.module ? std::format(" (encounter {:#x})", reinterpret_cast<uintptr_t>(s.module)) : std::string(),
                 s.level, s.ms);
    if (s.monster) {
        double& worst = swapped ? g_maxSwapMs : g_maxKeptMs;
        if (s.ms > worst) {
            worst = s.ms;
            if (swapped) g_slowest = s.spawnPointName + " (" + s.from + " -> " + s.to + ")";
        }
        if (!swapped && s.level > 0) {
            g_areaLevel[s.from] = s.level;
            for (auto it = g_levelCases.begin(); it != g_levelCases.end();)
                if (it->from == s.from) {
                    CheckLevel(*it);
                    it = g_levelCases.erase(it);
                } else {
                    ++it;
                }
        } else if (swapped) {
            LevelCase c{s.spawnPointName, s.from, s.to, s.level};
            if (g_areaLevel.count(s.from)) CheckLevel(c);
            else if (g_levelCases.size() < 64) g_levelCases.push_back(c);
        }
    }
    if (!s.module || !s.monster) return;
    if (g_step == Step::Wait) {
        if (!swapped) return;
        g_module = s.module;
        g_step = Step::Collect;
        g_t = g_played;
        logger::Info("RandomizerTest: swapped encounter spawn; keeping the enemies of encounter {:#x} for {:.0f} s",
                     reinterpret_cast<uintptr_t>(s.module), kSettle);
    }
    if (g_step != Step::Collect || s.module != g_module || static_cast<int>(g_kept.size()) >= kMaxKept) return;
    AddRef(s.monster);  // alive: the game just created it
    Kept k;
    k.monster = s.monster;
    k.module = s.module;
    k.from = s.from;
    k.to = s.to;
    k.point = s.spawnPointName;
    k.swapped = swapped;
    k.at = s.at;
    g_kept.push_back(std::move(k));
}

void Check() {
    int swapped = 0, bad = 0;
    for (Kept& k : g_kept) {
        float health = arena::TestHealth(k.monster);
        bool monster = arena::TestIsMonster(k.monster);
        bool inFight = arena::TestInFight(k.monster);
        Vec3 pos;
        bool read = arena::TestPosition(k.monster, &pos);
        float fromSpawn = read ? arenalogic::Dist(pos, k.at) : -1.f;
        bool ok = monster && (health <= 0.f || inFight);
        if (k.swapped) {
            ++swapped;
            if (!ok) ++bad;
        }
        logger::Info("RandomizerTest: {} {} ({}) from {}: {}, health {:.0f}, {}, {}", k.swapped ? "swapped" : "kept",
                     k.to, k.swapped ? "was " + k.from : std::string("original"), k.point,
                     monster ? "a Monster" : "NOT a Monster", health,
                     inFight ? "on the encounter's alive list" : "NOT on the alive list",
                     read ? std::format("{:.0f} from its spawn point{}", fromSpawn, fromSpawn > kNearSpawn ? " (far)" : "")
                          : std::string("position unreadable"));
    }
    if (bad) return Finish("FAIL", std::format("{} of {} swapped enemies not a Monster or not on the alive list", bad, swapped));
    logger::Info("RandomizerTest: {} enemies kept ({} swapped), all tracked; watching them die for up to {:.0f} s",
                 g_kept.size(), swapped, kWatch);
    logger::Info("RandomizerTest: SHOT swapped_enemies");  // the session screenshots it: are the new types visible?
    g_t = g_played;
    g_step = Step::Watch;
}

void WatchDeaths() {
    int dead = 0, off = 0;
    for (Kept& k : g_kept) {
        if (k.deadAt == 0 && arena::TestHealth(k.monster) <= 0.f) {
            k.deadAt = g_played;
            logger::Info("RandomizerTest: {} {} from {} died", k.swapped ? "swapped" : "kept", k.to, k.point);
        }
        if (k.deadAt == 0) continue;
        ++dead;
        if (!k.offList && !arena::TestInFight(k.monster)) {
            k.offList = true;
            logger::Info("RandomizerTest: {} from {} left the alive list {:.1f} s after its death", k.to, k.point,
                         g_played - k.deadAt);
        }
        if (k.offList) {
            ++off;
            continue;
        }
        if (g_played - k.deadAt > kLeaveList)
            return Finish("FAIL", std::format("{} from {} died but is still on the encounter's alive list after {:.0f} s",
                                              k.to, k.point, kLeaveList));
    }
    bool allGone = off == static_cast<int>(g_kept.size());
    if (allGone || g_played - g_t > kWatch) {
        int swappedDead = 0;
        for (const Kept& k : g_kept) swappedDead += k.swapped && k.offList;
        Finish("PASS", std::format("{} enemies tracked by the encounter; {} died and left its alive list ({} of them "
                                   "swapped){}",
                                   g_kept.size(), off, swappedDead, allGone ? "" : "; the rest still alive at the end"));
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    bool loading = fixes::framelimiter::Loading();
    if (loading && !g_wasLoading) {  // another area: its types and levels
        g_areaLevel.clear();
        g_levelCases.clear();
    }
    if (loading && !g_wasLoading && g_step != Step::Wait) {
        g_wasLoading = loading;
        return Finish("SKIP", "level load during the check");
    }
    g_wasLoading = loading;
    if (loading || !fixes::gamestate::InGameplay()) return;
    g_played += dt;
    switch (g_step) {
        case Step::Wait:
            if (g_played > g_waitLimit)
                Finish("SKIP", std::format("no swapped encounter spawn within {:.0f} s of play ({} encounter spawns)",
                                           g_waitLimit, g_encounterSpawns));
            return;
        case Step::Collect:
            if (g_played - g_t >= kSettle) Check();
            return;
        case Step::Watch:
            WatchDeaths();
            return;
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_randomizertest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "wait=")) {
        int n = std::atoi(s + 5);
        if (n >= 30 && n <= 3600) g_waitLimit = n;
    }
    int seed = 1;
    if (const char* s = std::strstr(buf, "seed=")) {
        int n = std::atoi(s + 5);
        if (n >= 0 && n <= 9999) seed = n;
    }
    config::SetOverride(L"Randomizer", L"Enabled", L"1");
    config::SetOverride(L"Randomizer", L"Stable", L"1");
    config::SetOverride(L"Randomizer", L"Seed", std::to_wstring(seed));
    rz::Reload();
    rz::SetTestListener(&OnSpawn);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("RandomizerTest: probe on (randomizer forced on, seed {}), waits up to {:.0f} s for a swapped "
                 "encounter spawn",
                 seed, g_waitLimit);
}
}  // namespace randomizertest
