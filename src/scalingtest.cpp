// Enemy level scaling in-game check (see scalingtest.h).
#include "scalingtest.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/levelscaling.h"
#include "log.h"
#include "scalinglogic.h"
#include "timing.h"

namespace scalingtest {
namespace {
namespace ls = fixes::levelscaling;
namespace lt = fixes::levelscaling::test;

constexpr double kSettle = 2.0;  // seconds between the change and the second look

struct Case {
    void* enemy = nullptr;  // referenced from `after` until the second look
    char name[80] = {};
    int from = 0, to = 0;
    bool deferred = false;
    lt::Table t0, t1;
    int a0[lt::kColumns] = {}, a1[lt::kColumns] = {};
    bool measured0 = false, measured1 = false;
    bool atChangeOk = false;
    bool firstDone = false, firstOk = false;  // the first frame after the change: full health at the new maximum
    double checkAt = 0;
    bool done = false, pass = false;
};

int g_count = 5, g_raise = 3;
int g_reverts = 0, g_revertsBad = 0;  // bosses put back to their own level (registerBoss, boss scaling off)
double g_waitLimit = 600, g_waited = 0, g_last = 0;
std::vector<Case> g_cases;
bool g_finished = false, g_loggedWait = false;

void Finish(const char* verdict, const std::string& why) {
    if (g_finished) return;
    g_finished = true;
    logger::Info("ScalingTest: RESULT {} {}", verdict, why);
}

Case* Find(void* enemy) {
    for (auto it = g_cases.rbegin(); it != g_cases.rend(); ++it)
        if (it->enemy == enemy && !it->measured1) return &*it;
    return nullptr;
}

void Before(void* enemy, int from, int to, bool deferred) {
    if (g_finished || static_cast<int>(g_cases.size()) >= g_count) return;
    Case c;
    c.enemy = enemy;
    c.from = from;
    c.to = to;
    c.deferred = deferred;
    lt::EnemyName(enemy, c.name, sizeof c.name);
    bool tables = lt::ReadTable(enemy, from, &c.t0) && lt::ReadTable(enemy, to, &c.t1);
    c.measured0 = tables && lt::Measure(enemy, c.t0, c.a0);
    if (!tables) logger::Info("ScalingTest: {}: its class stat table could not be read", c.name);
    g_cases.push_back(c);
}

void After(void* enemy, int from, int to, bool deferred) {
    Case* c = Find(enemy);
    if (!c) return;
    c->measured1 = c->measured0 && lt::Measure(enemy, c->t1, c->a1);
    std::string cols;
    bool ok = c->measured1, haveHealth = false;
    for (int i = 0; i < lt::kColumns && c->measured1; ++i) {
        if (!c->t0.have[i] || c->t0.attr[i] < 0) {
            cols += std::format(" {}: not in the table;", lt::ColumnName(i));
            continue;
        }
        auto r = scalinglogic::CheckAttr(c->a0[i], c->a1[i], c->t0.value[i], c->t1.value[i], c->t0.scale[i]);
        if (i == 0) haveHealth = true;
        ok = ok && r.Pass();
        cols += std::format(" {} (attr {:#x}, x{:.2f}): table {:.1f} -> {:.1f}, game {} -> {} {};", lt::ColumnName(i),
                            c->t0.attr[i], c->t0.scale[i], c->t0.value[i], c->t1.value[i], c->a0[i], c->a1[i],
                            r.exact ? "OK (exact)" : r.delta ? "OK (by the change; the class adds to it)" : "MISMATCH");
    }
    if (!haveHealth) ok = false;
    c->atChangeOk = ok;
    logger::Info("ScalingTest: {} level {} -> {}{}: XP {} -> {};{}{}", c->name, from, to,
                 deferred ? " (after loading)" : " (at spawn)", c->t0.xp, c->t1.xp,
                 cols.empty() ? " attributes could not be measured" : cols, haveHealth ? "" : " NO Health column");
    lt::AddRef(enemy);
    c->checkAt = timing::Seconds() + kSettle;
}

// The next frame: the game's init has filled the health by now (spawn: to the new maximum; after loading: DS2Fix
// raised it with the maximum).
void FirstLook(Case& c) {
    c.firstDone = true;
    float health = lt::Health(c.enemy);
    int max = lt::MaxHealth(c.enemy);
    bool full = max > 0 && health >= static_cast<float>(max) - 1.f && health <= static_cast<float>(max) + 1.f;
    c.firstOk = health > 0.f && max > 0 && health <= static_cast<float>(max) + 1.f && (c.deferred || full);
    logger::Info("ScalingTest: {} first frame after the change: health {:.0f} of max {} ({})", c.name, health, max,
                 c.firstOk ? (full ? "full" : "its share kept") : health <= 0.f ? "NO HEALTH" : "NOT FULL");
}

void Reverted(void* enemy, int from, int to) {
    char name[80] = {};
    lt::EnemyName(enemy, name, sizeof name);
    int level = lt::Level(enemy);
    float health = lt::Health(enemy);
    int max = lt::MaxHealth(enemy);
    bool ok = level == to && max > 0 && health > 0.f && health <= static_cast<float>(max) + 1.f;
    ++g_reverts;
    if (!ok) ++g_revertsBad;
    logger::Info("ScalingTest: boss {} put back from level {} to its own {}: level now {}, health {:.0f} of max {}: {}",
                 name, from, to, level, health, max, ok ? "PASS" : "FAIL");
}

void Look(Case& c) {
    c.done = true;
    int level = lt::Level(c.enemy);
    float health = lt::Health(c.enemy);
    int max = lt::MaxHealth(c.enemy);
    int again[lt::kColumns] = {};
    bool stable = lt::Measure(c.enemy, c.t1, again);
    for (int i = 0; i < lt::kColumns && stable; ++i)
        if (c.t1.attr[i] >= 0 && again[i] != c.a1[i]) stable = false;
    bool levelOk = level == c.to;
    bool alive = health > 0.f;
    bool full = alive && max > 0 && health >= static_cast<float>(max) - 1.f && health <= static_cast<float>(max) + 1.f;
    bool overMax = max > 0 && health > static_cast<float>(max) + 1.f;
    c.pass = c.atChangeOk && c.firstOk && levelOk && stable && !overMax;
    logger::Info("ScalingTest: {} {:.0f} s later: level {} ({}), health {:.0f} of max {} ({}), attributes {} -> {}",
                 c.name, kSettle, level, levelOk ? "kept" : "CHANGED", health, max,
                 !alive ? "dead or gone, not judged" : full ? "full" : overMax ? "ABOVE MAX" : "hit meanwhile",
                 stable ? "unchanged" : "CHANGED", c.pass ? "PASS" : "FAIL");
    lt::Release(c.enemy);
    c.enemy = nullptr;
}

void Evaluate(bool timedOut) {
    int done = 0, passed = 0, deferred = 0;
    for (auto& c : g_cases)
        if (c.done) {
            ++done;
            passed += c.pass;
            deferred += c.deferred;
        }
    if (!timedOut && done < g_count) return;
    if (done == 0) return Finish("SKIP", "no enemy was scaled (none spawned, or all were left alone by the rules)");
    std::string why = std::format("{} of {} scaled enemies passed ({} at spawn, {} after loading){}; {} boss(es) put "
                                  "back to their own level, {} wrong",
                                  passed, done, done - deferred, deferred,
                                  done < g_count ? std::format("; only {} of the {} wanted came up in time", done, g_count)
                                                 : std::string(),
                                  g_reverts, g_revertsBad);
    Finish(passed == done && g_revertsBad == 0 ? "PASS" : "FAIL", why);
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (gameplay) g_waited += dt;
    if (!g_loggedWait) {
        g_loggedWait = true;
        logger::Info("ScalingTest: waiting up to {:.0f} s of play for {} enemies to be scaled", g_waitLimit, g_count);
    }
    for (auto& c : g_cases)
        if (c.measured1 && !c.done && !c.firstDone) FirstLook(c);
        else if (c.measured1 && !c.done && now >= c.checkAt) Look(c);
        else if (!c.measured1 && !c.done && c.enemy) {  // `after` never came (setLevel failed)
            c.done = true;
            c.enemy = nullptr;
        }
    bool waiting = false;
    for (auto& c : g_cases) waiting |= c.measured1 && !c.done;
    if (waiting) return;
    Evaluate(g_waited > g_waitLimit);
}

int Option(const char* buf, const char* key, int lo, int hi, int def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    int n = std::atoi(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_scalingtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_count = Option(buf, "count=", 1, 20, 5);
    g_raise = Option(buf, "raise=", 0, 10, 3);
    g_waitLimit = Option(buf, "wait=", 30, 3600, 600);
    g_cases.reserve(g_count);  // pointers into it stay valid between before and after
    lt::Hooks h;
    h.before = &Before;
    h.after = &After;
    h.reverted = &Reverted;
    lt::Force(g_raise, h);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ScalingTest: probe on: {} enemies, test raise {}, wait {:.0f} s", g_count, g_raise, g_waitLimit);
}
}  // namespace scalingtest
