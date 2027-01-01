// War hunts Death ([WarHunt] Enabled; off by default).
//
// While Death roams outdoors a clock runs; when it is up, War comes along the way Death walked (warhuntlogic.h, Trail), so he stands on a floor and
// can reach him. He is the game's own War from the fight at the Crowfather's (`dark_war/dark_war`), made by a spawn point of the area
// (randomizer::SpawnAs) and put on the trail in the same moment; his model is loaded in the background as the randomizer's are (respackage).
//
// His script (read from its bytecode) has three moves he shares with Death (Emerge, Stage2Trans, Death), all made for his arena: they put both of
// them somewhere, over edges too, with a camera of their own and Death's weapons in his hands, and none can be broken off cleanly. So none begins:
// the game starts them with `interactiveByName`, which says no when the hunter asks (SharedMove). What is left of his states:
//   Emerge       one frame after he is made (`onInitTimer`): the timers his `onInit` starts are put off for good, and what the end of the move does
//                is done here (`registerBoss`, `setCurrentTarget`, `setBehaviorCombat`).
//   Stage2Trans  below 60 % health while `Stage` is 1: `onStage2` puts him into stage 2 before that.
//   Death        his last health, or a fall (`WType` 31): there the Crowfather would finish the fight. Here he is beaten and dies as in that scene
//                (Die); after a fall another one with his health goes on for him. Mostly he is caught before he lands and put back on the trail.
// He only walks; left behind, he turns up on the trail again where the camera doesn't look. When Death gets far away or goes somewhere he
// doesn't follow, he loses the trail and comes back another time. Nothing of him is saved.
#include "fixes/warhunt.h"

#include <windows.h>
#include <safetyhook.hpp>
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
#include "fixes/ngplus.h"
#include "ngpluslogic.h"
#include "fixes/randomizer.h"
#include "fixes/rematch.h"
#include "fixes/respackage.h"
#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "menu/menu.h"
#include "patches.h"
#include "scriptvm.h"
#include "timing.h"
#include "warhuntlogic.h"
#include "wherelogic.h"

namespace fixes::warhunt {
namespace {
namespace wl = warhuntlogic;
constexpr const char* kWar = "dark_war/dark_war";

std::atomic<bool> g_on{false}, g_changed{false}, g_now{false};
// Game thread.
wl::Trail g_trail;
void* g_war = nullptr;      // a reference is held
void* g_package = nullptr;  // the request for his model
bool g_asked = false;
double g_behind = 0;  // seconds left behind
wl::Still g_still;
wl::Drop g_drop;
double g_roamed = 0, g_next = 0, g_last = 0, g_came = 0, g_away = 0, g_retry = 0;
int g_most = 0;  // his full health
float g_health = 0;       // before he fell
double g_keepHealth = 0;  // until then it stays
double g_dying = 0;       // seconds since the last blow; 0: he fights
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
    g_dying = 0;
    cheats::Untouchable(nullptr);
}
void Again() {
    g_roamed = 0;
    g_next = wl::Wait(Random());
    g_away = 0;
    g_state.clear();
}

// Character::interactiveByName: no move with Death for the hunter (everybody else's go on as usual).
SafetyHookInline g_sharedHook;
bool __fastcall SharedMove(void* self, const uint64_t* name, void* other) {
    if (!g_war || self != g_war) return g_sharedHook.call<bool>(self, name, other);
    logger::Info("WarHunt: a move he shares with Death doesn't begin");
    return false;
}

void Fight() {
    scriptvm::Call0(g_war, "registerBoss", nullptr);
    const int target = scriptvm::CallWith(g_war, "setCurrentTarget", g_war, "getPlayer");
    if (target != 0) logger::Info("WarHunt: he got no target ({})", target);
    scriptvm::Call0(g_war, "setBehaviorCombat", nullptr);
    scriptvm::Call0(g_war, "onStage2", nullptr);
}

// On the trail again, at `to`.
void TurnUp(const wl::Point& to, const wl::Point& death, const char* why, double dist) {
    const float at[3] = {to.x, to.y, to.z + 10};
    devtools::MoveObject(g_war, at);
    g_behind = 0;
    g_still.Clear();
    g_drop.Clear();
    logger::Info("WarHunt: {} ({:.0f} units), he turns up {:.0f} units away", why, dist, wl::Dist(to, death));
}

void Strong(void* war) {
    levelscaling::Toughen(war, cheats::dev::Level(), wl::kHealth, wl::kDamage);
    g_most = levelscaling::test::MaxHealth(war);
}

bool Come(const wl::Point& death, double nearest = wl::kNear) {
    wl::Point at;
    if (!g_trail.Pick(death, &at, nearest)) return false;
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
    g_still.Clear();
    g_drop.Clear();
    g_health = levelscaling::test::Health(war), g_keepHealth = 0;
    Fight();
    logger::Info("WarHunt: he comes, {:.0f} units away{}, health {:.0f}, {} of his timers put off ({} -> {} in the world)", wl::Dist(at, death), moved ? "" : " (NOT moved)",
                 levelscaling::test::Health(war), off, had, has);
    return true;  // his name and health bar say who it is
}

bool Unseen(const wl::Point& p) {
    float at[4] = {}, right[4] = {}, forward[4] = {}, yaw = 0, pitch = 0;
    return camera::RenderedCamera(at, yaw, pitch) && camera::RenderedAxes(right, forward) && !wl::InView({at[0], at[1], at[2]}, {forward[0], forward[1], forward[2]}, p);
}

void Die(double dt) {
    const double was = std::exchange(g_dying, g_dying + dt);
    if (was < wl::kBurns && g_dying >= wl::kBurns) cutsceneskip::PlayAnimation(g_war, "DarkWar_Transform");
    const bool there = devtools::InWorld(g_war);
    if (there && g_dying < wl::kGone) return;
    if (there) devtools::TakeOut(g_war);
    logger::Info("WarHunt: gone {:.1f} s after the last blow{}", g_dying, there ? "" : " (by himself)");
    Hold(nullptr);
    Again();
}

void Hunt(const wl::Point& death, bool follows, double now, double dt) {
    wl::Seen s;
    float at[4] = {};
    s.there = devtools::InWorld(g_war) && devtools::Position(g_war, at);
    if (s.there && levelscaling::test::MaxHealth(g_war) < g_most * 0.9) Strong(g_war);  // the game computed his attributes again
    s.health = levelscaling::test::Health(g_war);
    if (s.there && now < g_keepHealth && s.health < g_health) levelscaling::SetHealth(g_war, g_health), s.health = g_health;
    s.dist = wl::Dist({at[0], at[1], at[2]}, death);
    std::string state;
    if (s.there) scriptvm::Call0(g_war, "getScriptState", &state);
    if (state != g_state) {
        logger::Info("WarHunt: {} -> {} ({:.0f} units, health {:.0f})", g_state.empty() ? "-" : g_state, state, s.dist, s.health);
        g_state = state;
    }
    bool nowhere = false;
    if (s.there && (state == "Death" || state == "Emerge")) {
        s.beaten = state == "Death" && !g_drop.Falling() && s.health <= wl::kLast * g_most;
        cutsceneskip::GiveControl();  // these states take it away
        if (!s.beaten) {
            logger::Info("WarHunt: a fall, another one goes on for him");
            const float health = g_health;
            const double came = g_came;
            devtools::TakeOut(g_war);
            if (state == "Death" && Come(death, wl::kStuckNear)) {
                levelscaling::SetHealth(g_war, health);
                g_health = health, g_came = came;
                return;
            }
            nowhere = true;
        }
    } else if (s.there) {
        if (const bool fell = g_drop.Add(at[2], dt); fell || wl::Pit(g_health, s.health)) {  // off an edge
            wl::Point place;
            nowhere = !g_trail.Pick(death, &place, wl::kStuckNear);
            if (!nowhere) {
                TurnUp(place, death, "fell", s.dist);
                levelscaling::SetHealth(g_war, g_health);
                s.health = g_health;
                g_keepHealth = now + 1;
            }
        } else if (!g_drop.Falling()) {
            g_health = static_cast<float>(s.health);
        }
    }
    g_behind = s.dist > wl::kBehind && follows ? g_behind + dt : 0;
    const bool stuck = g_still.Add({at[0], at[1], at[2]}, dt) > wl::kStuckFor && s.dist > wl::kStuckAt && follows;
    if (wl::Point place; (stuck || g_behind > wl::kBehindFor) && g_trail.Pick(death, &place, stuck ? wl::kStuckNear : wl::kNear) &&
                         wl::Dist(place, death) < s.dist && Unseen({at[0], at[1], at[2]}) && Unseen(place)) {
        TurnUp(place, death, stuck ? "held up" : "left behind", s.dist);
    }
    g_away = s.dist > wl::kLostAt || !follows ? g_away + dt : 0;
    s.away = nowhere ? wl::kLostAfter + 1 : g_away;
    const wl::End end = wl::Over(s);
    if (end == wl::End::None) return;
    logger::Info("WarHunt: {} after {:.0f} s", end == wl::End::Beaten ? "beaten" : "he lost the trail", now - g_came);
    const bool dies = end == wl::End::Beaten && state == "Death" && s.there && cutsceneskip::FreeCharacter(g_war, "Death") &&
                      cutsceneskip::PlayAnimation(g_war, "DarkWar_Dead");
    if (s.there && !dies) devtools::TakeOut(g_war);
    if (end == wl::End::Beaten) {
        const int level = std::max(1, cheats::dev::Level()), gilt = static_cast<int>(wl::Gilt(level) * ngpluslogic::Reward(ngplus::Step())),
                  xp = static_cast<int>(wl::Xp(level) * ngpluslogic::Reward(ngplus::Step()));
        cheats::dev::PayGilt(gilt);
        cheats::dev::AddXp(xp);
        ::menu::Notify("You beat War: " + std::to_string(gilt) + " gilt, " + std::to_string(xp) + " XP.", 6);
    } else {
        ::menu::Notify("War has lost your trail.", 4);
    }
    if (dies) {
        g_dying = 0.001;
        cheats::Untouchable(g_war);
        return;
    }
    Hold(nullptr);
    Again();
}

void OnTick() {
    const double now = timing::Seconds(), dt = std::min(now - std::exchange(g_last, now), 0.25);
    if (g_changed.exchange(false)) Again();
    const bool on = g_on || g_now;
    randomizer::KeepPoints(on || g_war);  // after a fall another one comes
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
    if (g_war && g_dying > 0) return Die(dt);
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
    if (outside && wl::OnGround(cutsceneskip::MoveState(player))) g_trail.Add(death);
    if (g_war) return Hunt(death, outside, now, dt);
    if (!g_asked && on) {
        g_asked = true;
        const int id = g_sharedHook && respackage::Available() ? respackage::Id("dark_war") : -1;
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
    const bool on = config::GetBool(L"WarHunt", L"Enabled", false);
    if (g_on.exchange(on) != on) g_changed = true;
}

void Install() {
    Reload();
    if (const uintptr_t at = memory::Resolve(patches::kCharInteractiveByName))
        hooks::Inline(g_sharedHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&SharedMove));
    logger::Info("WarHunt: {}", g_sharedHook ? "ready" : "NOT available");
    framelimiter::AddTickListener(&OnTick);
}
}  // namespace fixes::warhunt
