// War hunts Death ([WarHunt] HowOften; off by default).
//
// While Death roams outdoors a clock runs; when it is up, War comes along the way Death walked (warhuntlogic.h, Trail), so he stands on a floor and
// can reach him. He is the game's own War from the fight at the Crowfather's (`dark_war/dark_war`), made by a spawn point of the area
// (randomizer::SpawnAs) and put on the trail in the same moment; his model is loaded in the background as the randomizer's are (respackage).
//
// His script (read from its bytecode) has three moves he shares with Death, all made for his arena: they put both of them somewhere, over edges too.
//   Emerge       one frame after he is made (`onInitTimer`), 10 s. Broken off, it leaves him without a body: he sinks through the ground. So it
//                never begins: the two timers his `onInit` starts (the other one is a tutorial hint) are put off for good, and what the end of
//                the move does is done here (`registerBoss`, `setCurrentTarget`, `setBehaviorCombat`).
//   Stage2Trans  below 60 % health while `Stage` is 1: `onStage2` puts him into stage 2 before that.
//   Death        his last health, or a fall (`WType` 31): there the Crowfather would finish the fight. After a fall he fights on; else he is beaten:
//                both are freed and he is taken out of the world.
// He only walks; left behind, he turns up on the trail again where the camera doesn't look. When Death gets far away or goes somewhere he
// doesn't follow, he loses the trail and comes back another time. Nothing of him is saved.
#include "fixes/warhunt.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>
#include <random>
#include <utility>

#include "config.h"
#include "fixes/camera.h"
#include "fixes/cheats.h"
#include "fixes/cutsceneskip.h"
#include "fixes/devtools.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/levelscaling.h"
#include "fixes/randomizer.h"
#include "fixes/rematch.h"
#include "fixes/respackage.h"
#include "log.h"
#include "menu/menu.h"
#include "scriptvm.h"
#include "timing.h"
#include "warhuntlogic.h"
#include "wherelogic.h"

namespace fixes::warhunt {
namespace {
namespace wl = warhuntlogic;
constexpr const char* kWar = "dark_war/dark_war";

std::atomic<int> g_from{0}, g_to{0};  // minutes, 0: off
std::atomic<bool> g_changed{false}, g_now{false};
// Game thread.
wl::Trail g_trail;
void* g_war = nullptr;      // a reference is held
void* g_package = nullptr;  // the request for his model
bool g_asked = false;
double g_behind = 0;  // seconds left behind
wl::Still g_still;
double g_roamed = 0, g_next = 0, g_last = 0, g_came = 0, g_away = 0, g_retry = 0;
int g_most = 0;  // his full health
wl::Point g_his, g_deaths;  // where the two stood in the last frame before a shared move
std::string g_state;
std::minstd_rand g_random{std::random_device{}()};

// The timers of a world (patches.h, kTimerTick): World +0xA0 the list; in it the timers' array at +0x10, count +0x18, and the ones added while it
// runs at +0x20, count +0x28. A timer's duration: +0x10, seconds.
constexpr int kWorldOf = 0x58, kTimers = 0xA0, kTimerSeconds = 0x10;
int ReadTimers(void* world, void** out, int max) {
    int n = 0;
    __try {
        char* list = world ? *reinterpret_cast<char**>(static_cast<char*>(world) + kTimers) : nullptr;
        for (int at : {0x10, 0x20}) {
            if (!list) break;
            void** array = *reinterpret_cast<void***>(list + at);
            const int count = *reinterpret_cast<int*>(list + at + 8);
            for (int i = 0; array && i < count && count < 100000 && n < max; ++i) out[n++] = array[i];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
void* WorldOf(void* obj) {
    __try {
        return *reinterpret_cast<void**>(static_cast<char*>(obj) + kWorldOf);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
bool PutOff(void* timer) {
    __try {
        float* seconds = reinterpret_cast<float*>(static_cast<char*>(timer) + kTimerSeconds);
        if (!(*seconds >= 0 && *seconds <= 10)) return false;
        *seconds = 1e9f;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

double Random() { return std::uniform_real_distribution<double>(0, 1)(g_random); }
void Hold(void* war) {
    if (war) levelscaling::test::AddRef(war);
    if (void* old = std::exchange(g_war, war)) levelscaling::test::Release(old);
}
void Again() {
    g_roamed = 0;
    g_next = wl::Wait({static_cast<double>(g_from), static_cast<double>(g_to)}, Random());
    g_away = 0;
    g_state.clear();
}

// Out of a move they share, and on with the fight.
void Free(void* player, const char* why) {
    const std::string his = cutsceneskip::MoveState(g_war), deaths = cutsceneskip::MoveState(player);
    const bool war = cutsceneskip::FreeCharacter(g_war, "Idle"), death = wl::Shared(deaths) && cutsceneskip::FreeCharacter(player);
    cutsceneskip::GiveControl();
    devtools::MoveObject(g_war, &g_his.x);  // the move has pulled them together already
    if (death) devtools::MoveObject(player, &g_deaths.x);
    logger::Info("WarHunt: {}: he was in '{}' ({}), Death in '{}' ({})", why, his, war ? "freed" : "NOT freed", deaths, death ? "freed" : "left");
}
void Fight() {
    scriptvm::Call0(g_war, "registerBoss", nullptr);
    const int target = scriptvm::CallWith(g_war, "setCurrentTarget", g_war, "getPlayer");
    if (target != 0) logger::Info("WarHunt: he got no target ({})", target);
    scriptvm::Call0(g_war, "setBehaviorCombat", nullptr);
    scriptvm::Call0(g_war, "onStage2", nullptr);
}

void Strong(void* war) {
    levelscaling::Toughen(war, cheats::dev::Level(), wl::kHealth, wl::kDamage);
    g_most = levelscaling::test::MaxHealth(war);
}

bool Come(const wl::Point& death) {
    wl::Point at;
    if (!g_trail.Pick(death, &at)) return false;
    void* world = WorldOf(cheats::dev::Player());
    static void* before[8192];
    static void* after[8192];
    const int had = ReadTimers(world, before, static_cast<int>(std::size(before)));
    void* war = randomizer::SpawnAs(kWar, &death.x);  // comes with a reference
    if (!war) return false;
    const int has = ReadTimers(world, after, static_cast<int>(std::size(after)));
    std::sort(before, before + had);
    int off = 0;
    for (int i = 0; i < has; ++i) off += !std::binary_search(before, before + had, after[i]) && PutOff(after[i]);
    const float to[3] = {at.x, at.y, at.z + 10};
    const bool moved = devtools::MoveObject(war, to);
    Hold(war);
    Strong(war);
    levelscaling::test::Release(war);
    Again();
    g_came = timing::Seconds();
    g_behind = 0;
    g_his = {to[0], to[1], to[2]}, g_deaths = death;
    Fight();
    logger::Info("WarHunt: he comes, {:.0f} units away{}, health {:.0f}, {} of his timers put off ({} -> {} in the world)", wl::Dist(at, death), moved ? "" : " (NOT moved)",
                 levelscaling::test::Health(war), off, had, has);
    return true;  // his name and health bar say who it is
}

bool Unseen(const wl::Point& p) {
    float at[4] = {}, right[4] = {}, forward[4] = {}, yaw = 0, pitch = 0;
    return camera::RenderedCamera(at, yaw, pitch) && camera::RenderedAxes(right, forward) && !wl::InView({at[0], at[1], at[2]}, {forward[0], forward[1], forward[2]}, p);
}

void Hunt(void* player, const wl::Point& death, bool follows, double now, double dt) {
    wl::Seen s;
    float at[4] = {};
    s.there = devtools::InWorld(g_war) && devtools::Position(g_war, at);
    if (s.there && levelscaling::test::MaxHealth(g_war) < g_most * 0.9) Strong(g_war);  // the game computed his attributes again
    s.health = levelscaling::test::Health(g_war);
    s.dist = wl::Dist({at[0], at[1], at[2]}, death);
    std::string state;
    if (s.there) scriptvm::Call0(g_war, "getScriptState", &state);
    if (state != g_state) {
        logger::Info("WarHunt: {} -> {} ({:.0f} units, health {:.0f})", g_state.empty() ? "-" : g_state, state, s.dist, s.health);
        g_state = state;
    }
    if (state == "Emerge") Free(player, "his entrance"), Fight();
    if (state == "Death" && s.there) {
        s.beaten = s.health <= wl::kLast * g_most;
        Free(player, s.beaten ? "his end" : "a fall");
        if (!s.beaten) Fight();
    } else if (s.there && state != "Emerge") {
        g_his = {at[0], at[1], at[2]}, g_deaths = death;
    }
    g_behind = s.dist > wl::kBehind && follows ? g_behind + dt : 0;
    const bool stuck = g_still.Add({at[0], at[1], at[2]}, dt) > wl::kStuckFor && s.dist > wl::kStuckAt && follows;
    if (wl::Point place; (stuck || g_behind > wl::kBehindFor) && g_trail.Pick(death, &place, stuck ? wl::kStuckNear : wl::kNear) &&
                         wl::Dist(place, death) < s.dist && Unseen({at[0], at[1], at[2]}) && Unseen(place)) {
        const float to[3] = {place.x, place.y, place.z + 10};
        devtools::MoveObject(g_war, to);
        g_his = place;
        g_behind = 0;
        g_still.Clear();
        logger::Info("WarHunt: {} ({:.0f} units), he turns up {:.0f} units away", stuck ? "held up" : "left behind", s.dist, wl::Dist(place, death));
    }
    g_away = s.dist > wl::kLostAt || !follows ? g_away + dt : 0;
    s.away = g_away;
    const wl::End end = wl::Over(s);
    if (end == wl::End::None) return;
    logger::Info("WarHunt: {} after {:.0f} s", end == wl::End::Beaten ? "beaten" : "he lost the trail", now - g_came);
    if (s.there) devtools::TakeOut(g_war);
    if (end == wl::End::Beaten) {
        const int level = std::max(1, cheats::dev::Level()), gilt = wl::Gilt(level), xp = wl::Xp(level);
        cheats::dev::PayGilt(gilt);
        cheats::dev::AddXp(xp);
        ::menu::Notify("You beat War: " + std::to_string(gilt) + " gilt, " + std::to_string(xp) + " XP.", 6);
    } else {
        ::menu::Notify("War has lost your trail.", 4);
    }
    Hold(nullptr);
    Again();
}

void OnTick() {
    const double now = timing::Seconds(), dt = std::min(now - std::exchange(g_last, now), 0.25);
    if (g_changed.exchange(false)) Again();
    const bool on = g_to > 0 || g_now;
    randomizer::KeepPoints(on);
    if (framelimiter::Loading() || (!on && !g_war)) {
        if (g_war) {
            logger::Info("WarHunt: the area is gone, and he with it");
            Hold(nullptr);
            Again();
        }
        g_trail.Clear();
        return;
    }
    void* player = cheats::dev::Player();
    float p[4] = {};
    if (!player || !gamestate::InGameplay() || !devtools::Position(player, p)) return;
    const wl::Point death{p[0], p[1], p[2]};
    static std::string area, region;  // once a second: the table search is not for every frame
    static double lookAt = 0;
    if (now >= lookAt) {
        lookAt = now + 1;
        const wherelogic::Snapshot where = devtools::WhereNow();
        const wherelogic::Spot spot = wherelogic::Locate(where.world, where.pos);
        area = where.ok ? where.mapArea : "";
        region = spot.region >= 0 ? devplaces::kRegions[spot.region].name : "";
    }
    const bool outside = wl::Hunted(area, region);
    if (outside) g_trail.Add(death);
    if (g_war) return Hunt(player, death, outside, now, dt);
    if (!g_asked && on) {
        g_asked = true;
        const int id = respackage::Available() ? respackage::Id("dark_war") : -1;
        if (id >= 0 && respackage::Load({id})) g_package = respackage::LastRequest();
        logger::Info("WarHunt: his model {}", g_package ? "is being loaded" : "can't be loaded; he won't come");
    }
    if (!outside || rematch::Active()) return g_trail.Clear();
    g_roamed += dt;
    void* boss = nullptr;
    bool alive = false;
    std::string name;
    enemyinfo::RegisteredBoss(boss, alive, name);
    if ((g_roamed < g_next && !g_now) || alive || now < g_retry || !g_package || !respackage::Done(g_package)) return;
    if (Come(death)) g_now = false;
    else g_retry = now + 2;
}
}  // namespace

std::string ComeNow() {
    g_now = true;
    return "war hunt: he comes as soon as there is a place on Death's way";
}

void Reload() {
    const wl::Minutes m = wl::HowOften(config::GetString(L"WarHunt", L"HowOften"));
    if (g_from.exchange(static_cast<int>(m.from)) != static_cast<int>(m.from)) g_changed = true;
    g_to = static_cast<int>(m.to);
}

void Install() {
    Reload();
    framelimiter::AddTickListener(&OnTick);
}
}  // namespace fixes::warhunt
