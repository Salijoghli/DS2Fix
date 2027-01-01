// Sound captions ([Captions] Enabled, off by default).
//
// Two sources (captionlogic.h):
//
// Combat, from the game's own AI, for every enemy and boss (patches.h kCaptionActionBegin / kCaptionTargetAcquired /
// kCaptionScriptAttack, arena::SetSpawnedListener):
//  - A monster beginning an AI behaviour action while Death is its current target (AIGenericAction::beginAction):
//    the action's ID and MoveState names and its AttackType say what it is (captionlogic::ClassifyAction): "Enemy
//    attack", "Heavy attack coming", "Roar", "Summoning", "Enemies appearing"; moves, turns and the ends of moves get
//    nothing.
//  - A scripted monster registering a melee / ranged attack (registerMeleeAttack / registerRangedAttack): "Enemy attack".
//  - A monster's target scan acquiring Death (onTargetAcquired, when its AlertSound plays): "Enemy alerted".
//  - An encounter (SpawnMonsterEventModule) spawning an enemy: "Enemies appearing".
// The hooks only copy what they need (the monster, with a reference held, the action's names) into a queue; the frame
// tick (game thread) classifies it, asks the monster for its position (vtable getPosition) and gives the side from the
// rendered camera (camera::RenderedCamera / RenderedAxes: left / right / behind; ahead = no direction). The boss
// manager's registered boss gets its name in front ("Absalom: attack"). Each distinct action is logged once
// ("Captions: action ..."), so the names the game really uses can be checked.
//
// Every combat caption is for an actor the game itself counts as hostile to Death: its isEnemy(actor, Death)
// (patches.h kIsEnemy, faction IDs; false for NPCs, allies, Death's summons, Despair, the dead), asked in the tick
// (captionlogic::CombatShown).
//
// Sound names (fixes::audio's PostEvent hook hands each started event to OnEvent with its Wwise game object) only for
// the world and the UI (captionlogic::kRules: puzzles, switches, barriers, pickups, quests, low health); no enemy sound
// names (a sound can't be tied to the creature that made it: allies and NPCs play the same footsteps and voices). For
// placed sounds the side comes from Wwise (AK::SoundEngine::Query::GetPosition / GetListenerPosition, exported by the
// exe): the tick asks, since the Query calls take Wwise's main lock, which its audio thread holds while it calls back
// into the game.
//
// Display: where the subtitles are, in square brackets as subtitles write sounds (captionlogic::Anchor: the first subtitle
// line's place; while a subtitle or the boss health bar is there, right above it). The button prompts keep off the lines
// (LinesOnScreen, fixes/hud.cpp). Three lines at most, newest at the bottom,
// priority attacks > alerts / roars > world > movement, a repeat refreshes its line (captionlogic::Board), each line
// fades out after 2 s. The lines are text fields DS2Fix adds to the HUD movie (hudcanvas _root.ds2Cap0..2, depth above
// the game's own HUD clips) in the subtitles' font, colour, size and box ([Subtitles] Size, Background, BackgroundOpacity; subtitles::LookNow), so they look like the game's text;
// the side is an arrow beside the line ("◄ [Enemy attack]", "[Roar] ►") when that font has the arrow glyphs, else "<" /
// ">", and "[Roar, behind]". If the fields can't be made (no HUD movie text), the DS2Fix overlay
// draws the same lines at the same place instead (Active / Draw, menu.cpp).
//
// Log: the first caption of each rule, each distinct combat action once, "Captions: on / off". Test aid: with captions
// on, the first 50 distinct sound event names heard while fighting are kept, and if two minutes of fighting go by
// without any caption they are logged (captionlogic::FightNames).
#include "fixes/captions.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_set>

#include <imgui.h>
#include <safetyhook.hpp>

#include "captionlogic.h"
#include "config.h"
#include "enemyinfologic.h"
#include "fixes/arena.h"
#include "fixes/audio.h"
#include "fixes/camera.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/subtitles.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::captions {
namespace {
namespace cl = captionlogic;

// AK::SoundEngine::Query::GetPosition(AkGameObjectID, AkSoundPosition&) and GetListenerPosition(AkUInt32,
// AkListenerPosition&), exported by the exe. This Wwise (2014) has AkSoundPosition = {Position, Orientation} and
// AkListenerPosition = {OrientationFront, OrientationTop, Position}, three floats each. AK_Success = 1.
using GetPosition_t = int(__fastcall*)(uint64_t obj, float* pos);
using GetListener_t = int(__fastcall*)(uint32_t index, float* pos);
GetPosition_t g_getPosition = nullptr;
GetListener_t g_getListener = nullptr;

using CStr_t = const char*(__fastcall*)(const void*);
using ObjFn_t = void*(__fastcall*)(void*);
using GetPlayer_t = void*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float*);
using IsEnemy_t = bool(__fastcall*)(void*, void*);
IsEnemy_t g_isEnemy = nullptr;      // kIsEnemy: the game's hostility check (factions)
CStr_t g_cstr = nullptr;            // Name -> C string (kSacrificeCStrCall)
ObjFn_t g_getDesc = nullptr;        // object -> its description (kSacrificeDescCall)
GetPlayer_t g_getPlayer = nullptr;  // kGetPlayer
SafetyHookMid g_actionHook, g_alertHook, g_scriptHook;

// AIGenericAction / Monster fields (patches.h kCaptionActionBegin)
constexpr int kActionMonster = 0x190, kActionAttackType = 0x1A0, kActionId = 0xD0, kActionMoveState = 0x1E0;
constexpr int kMonsterTarget = 0xA40;  // Monster::getCurrentTarget
constexpr int kGetPosSlot = 0x70;      // WorldObject vtable: getPosition(this, float out[4]) -> out
constexpr int kDescName = 0x1F8;       // description: name (a text key such as "$Creature.TheSwarm.Name")
constexpr double kSpawnAfterLoad = 5.0;  // enemies an area puts in place while it loads aren't "appearing" (seconds)
double g_loadedAt = -100;                // game thread: the last loading frame
constexpr float kSpawnRange = 6000;    // encounter spawns farther from the camera than this (game units) get no line

std::atomic<bool> g_enabled{false}, g_log{false};
std::atomic<void*> g_player{nullptr};  // Death, as of the last tick (the hooks compare targets with it)
std::mutex g_mutex;
cl::Board g_board;  // g_mutex
std::atomic<bool> g_any{false};  // lines on the board
struct Pending {
    const cl::Rule* rule;
    uint64_t obj;
    char event[64];
};
Pending g_pending[16];  // g_mutex: sound matches waiting for the tick
int g_pendingN = 0;
std::atomic<bool> g_anyPending{false};

using Src = cl::Source;
struct CombatEvent {
    Src src = Src::Action;
    void* monster = nullptr;  // a reference is held until the tick
    int attackType = 0;
    char id[48] = {}, move[48] = {};
};
CombatEvent g_combat[24];  // g_mutex
int g_combatN = 0;
std::atomic<bool> g_anyCombat{false};

std::mutex g_logMutex;
std::unordered_set<std::string> g_logged;        // g_logMutex: sound event names (F2 log)
std::unordered_set<std::string> g_actionsLogged;  // game thread: distinct combat actions logged
bool g_ruleLogged[std::size(cl::kRules)] = {};    // game thread
cl::FightNames g_fight;                           // g_mutex
cl::Quiet g_quiet;                                // g_mutex

// ---- guarded game access (no C++ objects with destructors in these: SEH)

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

void* ReadPtr(const void* base, int off) {
    __try {
        return *reinterpret_cast<void* const*>(static_cast<const char*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void NameText(const void* name, char* out, size_t cap) {
    out[0] = 0;
    if (!g_cstr) return;
    __try {
        if (!*static_cast<const uint64_t*>(name)) return;
        const char* s = g_cstr(name);
        if (s) strncpy_s(out, cap, s, _TRUNCATE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

bool Pos(void* obj, cl::Vec& out) {
    alignas(16) float p[4] = {};
    __try {
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + kGetPosSlot);
        fn(obj, p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    out = {p[0], p[1], p[2]};
    return true;
}

bool Hostile(void* obj, void* player) {
    if (!g_isEnemy || !obj || !player) return false;
    __try {
        return g_isEnemy(obj, player);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* Player() {
    if (!g_getPlayer) return nullptr;
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void DescName(void* obj, char* out, size_t cap) {
    out[0] = 0;
    if (!g_getDesc) return;
    void* desc = nullptr;
    __try {
        desc = g_getDesc(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        desc = nullptr;
    }
    if (desc) NameText(static_cast<char*>(desc) + kDescName, out, cap);
}

// Wwise side of a placed sound (world sounds).
cl::Side SideOfSafe(uint64_t obj) {
    if (!g_getPosition || !g_getListener) return cl::Side::None;
    float s[6] = {}, l[9] = {};
    __try {
        if (g_getPosition(obj, s) != 1 || g_getListener(0, l) != 1) return cl::Side::None;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return cl::Side::None;
    }
    return cl::SideOf(cl::Vec{l[0], l[1], l[2]}, cl::Vec{l[3], l[4], l[5]}, cl::Vec{l[6], l[7], l[8]},
                      cl::Vec{s[0], s[1], s[2]});
}

// The side of a game object from the rendered camera; None if unknown or ahead. `dist`: from the camera (-1 unknown).
cl::Side SideOfObject(void* obj, float* dist = nullptr) {
    if (dist) *dist = -1;
    cl::Vec at;
    float cam[3], right[3], fwd[3], yaw = 0, pitch = 0;
    if (!obj || !Pos(obj, at) || !camera::RenderedCamera(cam, yaw, pitch) || !camera::RenderedAxes(right, fwd))
        return cl::Side::None;
    cl::Vec c{cam[0], cam[1], cam[2]};
    if (dist) {
        cl::Vec d = cl::Sub(at, c);
        *dist = std::sqrt(cl::Dot(d, d));
    }
    return cl::SideOnScreen(c, cl::Vec{fwd[0], fwd[1], fwd[2]}, cl::Vec{right[0], right[1], right[2]}, at);
}

// ---- hooks (whatever thread runs the AI / sound: only copy into the queues)

void PushCombat(const CombatEvent& e) {
    std::lock_guard lock(g_mutex);
    if (g_combatN == static_cast<int>(std::size(g_combat))) return;  // a burst: the rest of this frame's go
    AddRef(e.monster);
    g_combat[g_combatN++] = e;
    g_anyCombat = true;
}

// Threats to Death for the HUD (WatchThreats), noted whether the captions are on or not.
std::atomic<void*> g_watched{nullptr};
std::atomic<double> g_threat{-1e9};

int AttackTypeAt(void* action, void* player) {  // 0 = no attack, or not on `player`
    __try {
        auto* a = static_cast<char*>(action);
        void* m = *reinterpret_cast<void**>(a + kActionMonster);
        if (!m || *reinterpret_cast<void**>(static_cast<char*>(m) + kMonsterTarget) != player) return 0;
        return *reinterpret_cast<int*>(a + kActionAttackType);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool ReadAction(void* action, void* player, CombatEvent& e) {
    __try {
        auto* a = static_cast<char*>(action);
        void* m = *reinterpret_cast<void**>(a + kActionMonster);
        if (!m || *reinterpret_cast<void**>(static_cast<char*>(m) + kMonsterTarget) != player) return false;
        e.monster = m;
        e.attackType = *reinterpret_cast<int*>(a + kActionAttackType);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    NameText(static_cast<char*>(action) + kActionId, e.id, sizeof e.id);
    NameText(static_cast<char*>(action) + kActionMoveState, e.move, sizeof e.move);
    return true;
}

void OnActionBegin(safetyhook::Context& ctx) {
    if (void* w = g_watched.load(std::memory_order_relaxed); w && ctx.rcx)
        if (int t = AttackTypeAt(reinterpret_cast<void*>(ctx.rcx), w); t >= 1 && t <= 4)
            g_threat.store(timing::Seconds(), std::memory_order_relaxed);
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    void* player = g_player.load(std::memory_order_relaxed);
    CombatEvent e;
    e.src = Src::Action;
    if (player && ctx.rcx && ReadAction(reinterpret_cast<void*>(ctx.rcx), player, e)) PushCombat(e);
}

void OnTargetAcquired(safetyhook::Context& ctx) {
    if (void* w = g_watched.load(std::memory_order_relaxed); w && ctx.rdi && ReadPtr(reinterpret_cast<void*>(ctx.rdi), 0) == w)
        g_threat.store(timing::Seconds(), std::memory_order_relaxed);
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    void* player = g_player.load(std::memory_order_relaxed);
    void* m = reinterpret_cast<void*>(ctx.rbx);
    if (!player || !m || !ctx.rdi || ReadPtr(reinterpret_cast<void*>(ctx.rdi), 0) != player) return;
    CombatEvent e;
    e.src = Src::Alert;
    e.monster = m;
    PushCombat(e);
}

void OnScriptAttack(safetyhook::Context& ctx) {
    if (void* w = g_watched.load(std::memory_order_relaxed); w && ctx.rdx && ReadPtr(reinterpret_cast<void*>(ctx.rdx), kMonsterTarget) == w)
        g_threat.store(timing::Seconds(), std::memory_order_relaxed);
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    void* player = g_player.load(std::memory_order_relaxed);
    void* m = reinterpret_cast<void*>(ctx.rdx);
    if (!player || !m || ReadPtr(m, kMonsterTarget) != player) return;
    CombatEvent e;
    e.src = Src::ScriptAttack;
    e.monster = m;
    PushCombat(e);
}

void OnSpawned(void* enemy) {  // game thread (arena's spawn step hook)
    if (!g_enabled.load(std::memory_order_relaxed) || !enemy) return;
    CombatEvent e;
    e.src = Src::Spawn;
    e.monster = enemy;
    PushCombat(e);
}

void LogName(const char* name) {
    std::lock_guard lock(g_logMutex);
    if (g_logged.size() >= 4000 || !g_logged.insert(name).second) return;
    logger::Info("Captions: event '{}'{}", name, cl::Match(name) ? " (has a caption)" : "");
}

void OnEvent(const char* name, uint32_t, uint64_t obj) {
    if (g_log.load(std::memory_order_relaxed)) LogName(name);
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    const cl::Rule* r = cl::Match(name);
    std::lock_guard lock(g_mutex);
    g_fight.Event(name, r != nullptr, timing::Seconds());
    if (!r) return;
    if (g_pendingN == static_cast<int>(std::size(g_pending))) return;
    Pending& p = g_pending[g_pendingN++];
    p.rule = r;
    p.obj = obj;
    strncpy_s(p.event, name, _TRUNCATE);
    g_anyPending = true;
}

const char* SideName(cl::Side s) {
    return s == cl::Side::Left ? "left" : s == cl::Side::Right ? "right" : s == cl::Side::Behind ? "behind" : "ahead / no place";
}

// ---- frame tick (game thread)

// Test aid (see the top): two minutes of fighting without a caption log the names heard.
void FightTick(double now) {
    static double last = 0;
    double dt = last > 0 ? now - last : 0;
    last = now;
    if (dt > 0.5) dt = 0.5;  // a load or a pause in the ticks
    std::string list;
    {
        std::lock_guard lock(g_mutex);
        if (!g_fight.Tick(dt, now, gamestate::InGameplay())) return;
        for (int i = 0; i < g_fight.n; ++i) list += (i ? ", " : "") + g_fight.names[i];
    }
    logger::Info("Captions: no caption in {:.0f} s of fighting; {} distinct events heard in the fights: {}",
                 cl::FightNames::kFightSeconds, std::count(list.begin(), list.end(), ',') + (list.empty() ? 0 : 1),
                 list.empty() ? "(none)" : list);
}

void SoundTick(double now) {
    if (!g_anyPending.load(std::memory_order_relaxed)) return;
    Pending p[std::size(g_pending)];
    int n = 0;
    {
        std::lock_guard lock(g_mutex);
        n = g_pendingN;
        for (int i = 0; i < n; ++i) p[i] = g_pending[i];
        g_pendingN = 0;
        g_anyPending = false;
    }
    cl::Side side[std::size(g_pending)];
    for (int i = 0; i < n; ++i) {
        side[i] = p[i].rule->group == cl::Group::Ui ? cl::Side::None : SideOfSafe(p[i].obj);
        size_t k = static_cast<size_t>(p[i].rule - cl::kRules);
        if (k < std::size(g_ruleLogged) && !g_ruleLogged[k]) {  // each rule's first caption
            g_ruleLogged[k] = true;
            logger::Info("Captions: '{}' for event '{}' ({}); further ones of this rule not logged", p[i].rule->text,
                         p[i].event, SideName(side[i]));
        }
    }
    std::lock_guard lock(g_mutex);
    if (!g_enabled.load()) return;
    for (int i = 0; i < n; ++i)
        if (g_quiet.Allow(p[i].rule, now)) g_board.Add(p[i].rule->text, side[i], p[i].rule->prio, now);
}

void CombatTick(double now) {
    if (!g_anyCombat.load(std::memory_order_relaxed)) return;
    CombatEvent ev[std::size(g_combat)];
    int n = 0;
    {
        std::lock_guard lock(g_mutex);
        n = g_combatN;
        for (int i = 0; i < n; ++i) ev[i] = g_combat[i];
        g_combatN = 0;
        g_anyCombat = false;
    }
    void* boss = nullptr;
    std::string bossName;
    bool bossRead = false;
    struct Out {
        std::string text;
        cl::Side side;
        cl::Prio prio;
    };
    Out out[std::size(g_combat)];
    int nOut = 0;
    void* player = g_player.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) {
        CombatEvent& e = ev[i];
        // Only actors the game counts as hostile to Death, and for an action / attack / alert only while Death is
        // their target (the hooks checked it too): never NPCs, allies, Death's summons, Despair.
        bool targetsDeath = player && ReadPtr(e.monster, kMonsterTarget) == player;
        if (!cl::CombatShown(e.src, Hostile(e.monster, player), targetsDeath)) {
            Release(e.monster);
            continue;
        }
        cl::Combat c = e.src == Src::Action   ? cl::ClassifyAction(e.id, e.move, e.attackType)
                       : e.src == Src::ScriptAttack ? cl::Combat::Attack
                       : e.src == Src::Alert  ? cl::Combat::Alert
                                              : cl::Combat::Appear;
        if (e.src == Src::Action && g_actionsLogged.size() < 600) {  // each distinct action once
            char desc[96];
            DescName(e.monster, desc, sizeof desc);
            std::string key = std::string(desc) + "|" + e.id + "|" + e.move + "|" + std::to_string(e.attackType);
            if (g_actionsLogged.insert(key).second)
                logger::Info("Captions: action '{}' (move state '{}', attack type {}) of {} -> {}", e.id, e.move,
                             e.attackType, desc[0] ? desc : "?", c == cl::Combat::None ? "(none)" : cl::CombatText(c));
        }
        if (c != cl::Combat::None) {
            float dist = -1;
            cl::Side side = SideOfObject(e.monster, &dist);
            static int sidesLogged = 0;  // the side against the positions, for checks from a log
            cl::Vec at;
            float cam[3], yaw = 0, pitch = 0;
            if (sidesLogged < 40 && Pos(e.monster, at) && camera::RenderedCamera(cam, yaw, pitch)) {
                ++sidesLogged;
                logger::Info("Captions: '{}' {} (enemy at {:.0f}, {:.0f}; camera at {:.0f}, {:.0f}, yaw {:.0f})",
                             cl::CombatText(c),
                             side == cl::Side::Left ? "left" : side == cl::Side::Right ? "right"
                                                           : side == cl::Side::Behind  ? "behind" : "ahead",
                             at.x, at.y, cam[0], cam[1], yaw);
            }
            if (!(e.src == Src::Spawn && (dist > kSpawnRange || now - g_loadedAt < kSpawnAfterLoad))) {
                if (!bossRead) {
                    bool alive = false;
                    enemyinfo::RegisteredBoss(boss, alive, bossName);
                    if (!alive) bossName.clear();
                    bossRead = true;
                }
                bool isBoss = boss && e.monster == boss && !bossName.empty();
                out[nOut++] = {cl::CombatCaption(c, isBoss ? bossName.c_str() : nullptr), side, cl::CombatPrio(c)};
            }
        }
        Release(e.monster);
    }
    if (!nOut) return;
    std::lock_guard lock(g_mutex);
    if (!g_enabled.load()) return;
    for (int i = 0; i < nOut; ++i) g_board.Add(out[i].text.c_str(), out[i].side, out[i].prio, now);
    g_fight.Event(nullptr, true, now);
}

void OnTick() {
    g_player.store(g_enabled.load(std::memory_order_relaxed) ? Player() : nullptr, std::memory_order_relaxed);
    double now = timing::Seconds();
    if (framelimiter::Loading()) g_loadedAt = now;
    if (g_enabled.load(std::memory_order_relaxed)) FightTick(now);
    SoundTick(now);
    CombatTick(now);
    std::lock_guard lock(g_mutex);
    g_board.Expire(now);
    g_any = g_board.n > 0;
}

// ---- display: text fields in the HUD movie (game thread, HUD update listener)

constexpr const char* kFieldNames[cl::Board::kMax] = {"_root.ds2Cap0", "_root.ds2Cap1", "_root.ds2Cap2"};
// A black copy of each line under it, a little to the lower right: the subtitles' text has a shadow too.
constexpr const char* kShadowNames[cl::Board::kMax] = {"_root.ds2CapS0", "_root.ds2CapS1", "_root.ds2CapS2"};
constexpr double kShadowOff = 1.6, kShadowAlpha = 0.85;  // stage units at 100 %, share of the line's alpha
constexpr const char* kFmt = "_root.ds2CapFmt";
constexpr double kDepth = 15911;     // above the boss name label (15901) and the game's HUD clips
constexpr double kFontSize = 22;     // stage units (1280 x 720 stage) at a subtitle size of 100 %
constexpr double kBoxPad = 8;        // the box around the text, as the subtitles' (at 100 %)
constexpr const char* kBox = "_root.ds2CapBg";

void* g_root = nullptr;       // movie root the fields were made in
bool g_fieldsOk = false;      // fields made and the font draws letters
bool g_fieldsFailed = false;  // could not be made: the overlay draws instead
bool g_arrows = false;        // the font has the arrow glyphs
std::string g_fieldText[cl::Board::kMax];
bool g_fieldShown[cl::Board::kMax] = {};
double g_checkAt = 0;
cl::Anchor g_anchor;          // pixels, game thread
cl::Rect g_linesPx;           // the area the lines took last (LinesOnScreen)
int g_linesW = 0, g_linesH = 0;
uint64_t g_linesMs = 0;
std::atomic<int> g_overlayBottom{0};  // the anchor for the overlay fallback (pixels; 0 = default)

// The box behind the lines, one for all of them as behind a subtitle of several lines.
struct Box {
    double l = 0, t = 0, r = 0, b = 0, opacity = -1;
    bool operator==(const Box&) const = default;
} g_box;

void DrawBox(void* root, const Box& x, double alpha) {
    std::string c = kBox;
    if (!(x == g_box)) {
        g_box = x;
        gfx::Invoke(root, (c + ".clear").c_str(), nullptr, 0);
        gfx::Value fill[2] = {gfx::Value::Number(0x000000), gfx::Value::Number(x.opacity)};
        gfx::Invoke(root, (c + ".beginFill").c_str(), fill, 2);
        const double pts[5][2] = {{x.l, x.t}, {x.r, x.t}, {x.r, x.b}, {x.l, x.b}, {x.l, x.t}};
        for (int i = 0; i < 5; ++i) {
            gfx::Value xy[2] = {gfx::Value::Number(pts[i][0]), gfx::Value::Number(pts[i][1])};
            gfx::Invoke(root, (c + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
        }
        gfx::Invoke(root, (c + ".endFill").c_str(), nullptr, 0);
    }
    gfx::SetNumber(root, (c + "._alpha").c_str(), alpha);
    gfx::SetValue(root, (c + "._visible").c_str(), gfx::Value::Bool(alpha > 0));
}

double FieldWidth(void* root, const std::string& f, const char* text) {
    gfx::SetString(root, (f + ".text").c_str(), text);
    double w = 0;
    gfx::GetNumber(root, (f + ".textWidth").c_str(), w);
    return w;
}

bool MakeFields(void* root) {
    for (int i = 0; i < 2 * cl::Board::kMax; ++i) {  // the shadows first: under every line
        std::string f = i < cl::Board::kMax ? kShadowNames[i] : kFieldNames[i - cl::Board::kMax];
        gfx::Value a[6] = {gfx::Value::String(f.c_str() + 6), gfx::Value::Number(kDepth + i), gfx::Value::Number(0),
                           gfx::Value::Number(0),             gfx::Value::Number(900),         gfx::Value::Number(40)};
        gfx::Invoke(root, "_root.createTextField", a, 6);
        double probe = 0;
        if (!gfx::GetNumber(root, (f + "._x").c_str(), probe)) return false;
        gfx::SetValue(root, (f + ".selectable").c_str(), gfx::Value::Bool(false));
        gfx::SetValue(root, (f + ".multiline").c_str(), gfx::Value::Bool(false));
        gfx::SetValue(root, (f + ".wordWrap").c_str(), gfx::Value::Bool(false));
        gfx::SetValue(root, (f + ".html").c_str(), gfx::Value::Bool(false));
        gfx::SetValue(root, (f + ".embedFonts").c_str(), gfx::Value::Bool(true));
        gfx::SetString(root, (f + ".autoSize").c_str(), "center");
        gfx::SetValue(root, (f + ".border").c_str(), gfx::Value::Bool(false));
        gfx::SetString(root, (f + ".text").c_str(), "");
        gfx::SetValue(root, (f + "._visible").c_str(), gfx::Value::Bool(false));
    }
    gfx::Value box[2] = {gfx::Value::String(kBox + 6), gfx::Value::Number(kDepth - 1)};
    gfx::Invoke(root, "_root.createEmptyMovieClip", box, 2);
    g_box = {};
    // The menu font on all three (as the boss name label: the field's own format, changed), then the glyph checks.
    std::string f0 = kFieldNames[0], fmtPath = kFmt;
    gfx::Value fmt;
    bool ok = gfx::InvokeResult(root, (f0 + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
              gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    gfx::SetString(root, (fmtPath + ".font").c_str(), ::enemyinfo::kReticleFont);
    gfx::SetNumber(root, (fmtPath + ".size").c_str(), kFontSize);
    gfx::SetNumber(root, (fmtPath + ".color").c_str(), 0xCCCCCC);
    gfx::SetString(root, (fmtPath + ".align").c_str(), "center");
    gfx::SetValue(root, (fmtPath + ".bold").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (fmtPath + ".italic").c_str(), gfx::Value::Bool(false));
    gfx::SetNumber(root, (fmtPath + ".leftMargin").c_str(), 0);
    gfx::SetNumber(root, (fmtPath + ".rightMargin").c_str(), 0);
    if (!gfx::GetValue(root, kFmt, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        return false;
    }
    for (const char* f : kFieldNames) gfx::Invoke(root, (std::string(f) + ".setNewTextFormat").c_str(), &fmt, 1);
    for (const char* f : kShadowNames) gfx::Invoke(root, (std::string(f) + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    double wi = FieldWidth(root, f0, "iiiiiiii"), wm = FieldWidth(root, f0, "MMMMMMMM");
    // Arrows: drawn glyphs differ in width from a code point no font has (U+E000, private use: the missing-glyph box).
    double wa = FieldWidth(root, f0, "\xE2\x97\x84\xE2\x96\xBA\xE2\x97\x84\xE2\x96\xBA");
    double wx = FieldWidth(root, f0, "\xEE\x80\x80\xEE\x80\x80\xEE\x80\x80\xEE\x80\x80");
    gfx::SetString(root, (f0 + ".text").c_str(), "");
    bool letters = ::enemyinfo::GlyphsDrawn(wm, wi);
    g_arrows = letters && wa > 1 && std::fabs(wa - wx) > 1;
    logger::Info("Captions: HUD text in {}: MMMMMMMM {:.1f}, iiiiiiii {:.1f} wide{}; arrows {} ({:.1f} vs {:.1f})",
                 ::enemyinfo::kReticleFont, wm, wi, letters ? "" : ": letters not drawn, the overlay draws instead",
                 g_arrows ? "drawn" : "not in the font, \"<\" / \">\" instead", wa, wx);
    return letters;
}

void HideFields(void* root) {
    if (root == g_root && std::any_of(std::begin(g_fieldShown), std::end(g_fieldShown), [](bool s) { return s; }))
        gfx::SetValue(root, (std::string(kBox) + "._visible").c_str(), gfx::Value::Bool(false));
    for (int i = 0; i < cl::Board::kMax; ++i)
        if (g_fieldShown[i]) {
            if (root == g_root)
                for (const char* f : {kFieldNames[i], kShadowNames[i]})
                    gfx::SetValue(root, (std::string(f) + "._visible").c_str(), gfx::Value::Bool(false));
            g_fieldShown[i] = false;
        }
}

bool EnsureFields(void* root) {
    double now = timing::Seconds();
    if (root == g_root && now < g_checkAt) return g_fieldsOk;
    g_checkAt = now + 1.0;
    double x = 0;
    if (root == g_root && gfx::GetNumber(root, (std::string(kFieldNames[0]) + "._x").c_str(), x)) return g_fieldsOk;
    g_root = root;
    for (auto& t : g_fieldText) t.clear();
    for (bool& s : g_fieldShown) s = false;
    g_fieldsOk = MakeFields(root);
    if (!g_fieldsOk) {
        static int logged = 0;
        if (logged++ < 3) logger::Info("Captions: could not add the caption lines to the HUD movie; the overlay draws them");
    }
    g_fieldsFailed = !g_fieldsOk;
    return g_fieldsOk;
}

// The anchor: cleared of the subtitle line and the boss health bar (pixels). Returns false without a screen size.
bool PlaceAnchor(double areaPx, int& sw, int& sh) {
    hud::MeasuredRect mr[hud::kMeasuredRects];
    uint64_t frame = 0;
    if (!hud::Measured(mr, sw, sh, frame) || sw <= 0 || sh <= 0) return false;
    g_anchor.Size(sw, sh);
    double l = 0, t = 0, r = 0, b = 0;
    int bw = 0, bh = 0;
    uint64_t ms = 0;
    const bool line = subtitles::LineOnScreen(l, t, r, b, bw, bh, ms) && bw == sw && bh == sh && timing::Ms() - ms < 250;
    // With the background on, both boxes reach past their text there: the subtitle's by kBoxPad, the captions' by half.
    const subtitles::Look look = subtitles::LookNow();
    if (line && look.background)
        t -= std::max(0.0, 1.5 * kBoxPad * look.size / 100 * ::enemyinfo::StageMap(sw, sh).s - sh * cl::Anchor::kGap);
    if (line && g_anchor.Clear({l, t, r, b}, areaPx))
        logger::Info("Captions: lines moved up to {:.0f} px (of {}) to clear the subtitles", g_anchor.bottom, sh);
    const hud::MeasuredRect& boss = mr[3];  // hudpresets::kPartKeys order: Health, Potions, ActiveGear, BossHealth, ...
    if (boss.valid && boss.visible && g_anchor.Clear({boss.l, boss.t, boss.r, boss.b}, areaPx))
        logger::Info("Captions: lines moved up to {:.0f} px (of {}) to clear the boss health bar", g_anchor.bottom, sh);
    g_overlayBottom = static_cast<int>(g_anchor.bottom);
    return true;
}

void OnHudUpdate(void*, void* movie) {
    void* root = movie ? *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18) : nullptr;
    if (!root) return;
    if (root != g_root && g_root) {  // another HUD movie: the old fields went with the old one
        g_root = nullptr;
        for (bool& s : g_fieldShown) s = false;
    }
    cl::Board b;
    double now = timing::Seconds();
    {
        std::lock_guard lock(g_mutex);
        b = g_board;
    }
    bool show = g_enabled.load(std::memory_order_relaxed) && b.n > 0 && gamestate::InGameplay() && !framelimiter::Loading();
    if (!show) {
        g_anchor.Reset();
        if (g_root) HideFields(g_root);
        return;
    }
    if (!EnsureFields(root)) {
        int sw = 0, sh = 0;
        PlaceAnchor(0, sw, sh);  // the overlay uses the same place
        return;
    }
    const subtitles::Look look = subtitles::LookNow();
    double scale = look.size / 100.0;
    double lineH = 0;
    double width[cl::Board::kMax] = {};
    for (int i = 0; i < b.n; ++i) {
        std::string f = kFieldNames[i];
        std::string text = cl::LineText(b.lines[i].text, b.lines[i].side, g_arrows);
        if (text != g_fieldText[i]) {
            gfx::SetString(root, (f + ".text").c_str(), text.c_str());
            gfx::SetString(root, (std::string(kShadowNames[i]) + ".text").c_str(), text.c_str());
            gfx::SetNumber(root, (std::string(kShadowNames[i]) + ".textColor").c_str(), 0x000000);
            g_fieldText[i] = text;
        }
        for (const char* n : {kFieldNames[i], kShadowNames[i]}) {
            gfx::SetNumber(root, (std::string(n) + "._xscale").c_str(), scale * 100);
            gfx::SetNumber(root, (std::string(n) + "._yscale").c_str(), scale * 100);
        }
        double h = 0;
        gfx::GetNumber(root, (f + "._width").c_str(), width[i]);
        gfx::GetNumber(root, (f + "._height").c_str(), h);
        lineH = std::max(lineH, h);
    }
    if (lineH <= 0) lineH = (kFontSize + 6) * scale;
    const double gap = 0;
    int sw = 0, sh = 0;
    ::enemyinfo::StageMap map(1280, 720);
    double areaPx = 0;
    double bottomStage = 720 * cl::Anchor::kDefaultBottom;
    {
        // Pixels per stage unit first (the area the lines take on screen), then the anchor.
        hud::MeasuredRect mr[hud::kMeasuredRects];
        uint64_t frame = 0;
        if (hud::Measured(mr, sw, sh, frame) && sw > 0 && sh > 0) map = ::enemyinfo::StageMap(sw, sh);
        areaPx = (cl::Board::kMax * lineH + (cl::Board::kMax - 1) * gap) * map.s;
        if (PlaceAnchor(areaPx, sw, sh)) {
            bottomStage = (g_anchor.bottom - map.oy) / map.s;
            double wide = *std::max_element(width, width + b.n) * map.s;
            g_linesPx = {(sw - wide) / 2, g_anchor.bottom - (b.n * lineH + (b.n - 1) * gap) * map.s, (sw + wide) / 2,
                         g_anchor.bottom};
            g_linesW = sw;
            g_linesH = sh;
            g_linesMs = timing::Ms();
        }
    }
    double most = 0;
    for (int i = 0; i < cl::Board::kMax; ++i) {
        std::string f = kFieldNames[i], sh0 = kShadowNames[i];
        if (i >= b.n) {
            if (g_fieldShown[i]) {
                gfx::SetValue(root, (f + "._visible").c_str(), gfx::Value::Bool(false));
                gfx::SetValue(root, (sh0 + "._visible").c_str(), gfx::Value::Bool(false));
                g_fieldShown[i] = false;
            }
            continue;
        }
        double top = cl::LineTop(i, b.n, bottomStage, lineH, gap);
        gfx::SetNumber(root, (f + "._x").c_str(), ::enemyinfo::kStageW / 2 - width[i] / 2);
        gfx::SetNumber(root, (f + "._y").c_str(), top);
        double alpha = 100.0 * cl::Board::Alpha(b.lines[i], now);
        most = std::max(most, alpha);
        gfx::SetNumber(root, (f + "._alpha").c_str(), alpha);
        gfx::SetNumber(root, (sh0 + "._x").c_str(), ::enemyinfo::kStageW / 2 - width[i] / 2 + kShadowOff * scale);
        gfx::SetNumber(root, (sh0 + "._y").c_str(), top + kShadowOff * scale);
        gfx::SetNumber(root, (sh0 + "._alpha").c_str(), alpha * kShadowAlpha);
        if (!g_fieldShown[i]) {
            gfx::SetValue(root, (f + "._visible").c_str(), gfx::Value::Bool(true));
            gfx::SetValue(root, (sh0 + "._visible").c_str(), gfx::Value::Bool(true));
            g_fieldShown[i] = true;
        }
    }
    double half = *std::max_element(width, width + b.n) / 2 + kBoxPad * scale;
    DrawBox(root, {::enemyinfo::kStageW / 2 - half, cl::LineTop(0, b.n, bottomStage, lineH, gap) - kBoxPad * scale / 2,
                   ::enemyinfo::kStageW / 2 + half, bottomStage + kBoxPad * scale / 2, look.opacity},
            look.background ? most : 0);
}

void UpdateWatcher() {
    bool on = g_enabled.load() || g_log.load();
    audio::SetCaptionWatcher(on ? &OnEvent : nullptr);
}

template <class Fn>
bool Mid(SafetyHookMid& hook, const PatchSpec& spec, Fn fn) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) return false;
    hook = safetyhook::create_mid(reinterpret_cast<void*>(at), fn);
    return static_cast<bool>(hook);
}
}  // namespace

void WatchThreats(void* player) { g_watched.store(player, std::memory_order_relaxed); }
double LastThreat() { return g_threat.load(std::memory_order_relaxed); }

void Install() {
    if (!kAvailable) {
        logger::Info("Captions: not installed: being redesigned, disabled for now ([Captions] in DS2Fix.ini is ignored)");
        return;
    }
    HMODULE exe = GetModuleHandleW(nullptr);
    g_getPosition = reinterpret_cast<GetPosition_t>(
        GetProcAddress(exe, "?GetPosition@Query@SoundEngine@AK@@YA?AW4AKRESULT@@_KAEAUAkSoundPosition@@@Z"));
    g_getListener = reinterpret_cast<GetListener_t>(
        GetProcAddress(exe, "?GetListenerPosition@Query@SoundEngine@AK@@YA?AW4AKRESULT@@KAEAUAkListenerPosition@@@Z"));
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    g_cstr = reinterpret_cast<CStr_t>(call(memory::Resolve(patches::kSacrificeCStrCall)));
    g_getDesc = reinterpret_cast<ObjFn_t>(call(memory::Resolve(patches::kSacrificeDescCall)));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_isEnemy = reinterpret_cast<IsEnemy_t>(memory::Resolve(patches::kIsEnemy));
    bool action = g_cstr && g_getPlayer && g_isEnemy && Mid(g_actionHook, patches::kCaptionActionBegin, &OnActionBegin);
    bool alert = g_getPlayer && g_isEnemy && Mid(g_alertHook, patches::kCaptionTargetAcquired, &OnTargetAcquired);
    bool script = g_getPlayer && g_isEnemy && Mid(g_scriptHook, patches::kCaptionScriptAttack, &OnScriptAttack);
    if (g_isEnemy) arena::SetSpawnedListener(&OnSpawned);
    Reload();
    framelimiter::AddTickListener(&OnTick);
    hud::AddUpdateListener(&OnHudUpdate);
    logger::Info("Captions: {} (sound events {}, sound positions {}; enemy actions {}, alerts {}, scripted attacks {})",
                 g_enabled ? "on" : "off", audio::PostHooked() ? "watched" : "NOT watched",
                 g_getPosition && g_getListener ? "found" : "NOT found", action ? "watched" : "NOT watched",
                 alert ? "watched" : "NOT watched", script ? "watched" : "NOT watched");
}

void Reload() {
    bool was = g_enabled.load();
    g_enabled = config::GetBool(L"Captions", L"Enabled", false);
    if (g_enabled != was) {
        logger::Info("Captions: {}", g_enabled ? "on" : "off");
        std::lock_guard lock(g_mutex);
        g_fight = cl::FightNames{};
    }
    if (!g_enabled) {
        std::lock_guard lock(g_mutex);
        g_board = cl::Board{};
        g_pendingN = 0;
        g_any = g_anyPending = false;  // queued combat events are released by the next tick
    }
    UpdateWatcher();
}

bool LinesOnScreen(double& l, double& t, double& r, double& b, int& bufferWidth, int& bufferHeight, uint64_t& ms) {
    if (!g_linesMs) return false;
    l = g_linesPx.l, t = g_linesPx.t, r = g_linesPx.r, b = g_linesPx.b;
    bufferWidth = g_linesW;
    bufferHeight = g_linesH;
    ms = g_linesMs;
    return true;
}

// The overlay draws only when the HUD movie fields could not be made.
bool Active() { return g_fieldsFailed && g_any.load(std::memory_order_relaxed); }

void Draw() {
    cl::Board b;
    double now = timing::Seconds();
    {
        std::lock_guard lock(g_mutex);
        b = g_board;
    }
    if (!b.n) return;
    auto& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    float size = ImGui::GetFontSize() * 1.3f * subtitles::LookNow().size / 100.0f;
    float pad = size * 0.35f, gap = size * 0.25f;
    int anchor = g_overlayBottom.load(std::memory_order_relaxed);
    float bottom = anchor > 0 ? static_cast<float>(anchor) : io.DisplaySize.y * static_cast<float>(cl::Anchor::kDefaultBottom);
    for (int i = b.n - 1; i >= 0; --i) {
        const auto& l = b.lines[i];
        float a = cl::Board::Alpha(l, now);
        std::string text = cl::LineText(l.text, l.side, false);
        ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, text.c_str());
        float cx = io.DisplaySize.x * 0.5f;
        float y1 = bottom, y0 = y1 - ts.y - 2 * pad;
        ImVec2 p0(cx - ts.x * 0.5f - pad, y0), p1(cx + ts.x * 0.5f + pad, y1);
        if (a > 0) {
            dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, static_cast<int>(170 * a)), pad * 0.6f);
            dl->AddText(font, size, ImVec2(p0.x + pad, p0.y + pad), IM_COL32(255, 255, 255, static_cast<int>(255 * a)),
                        text.c_str());
        }
        bottom = y0 - gap;
    }
}

bool LogEvents() { return g_log.load(); }

void SetLogEvents(bool on) {
    g_log = on;
    UpdateWatcher();
    logger::Info("Captions: sound event names {}", on ? "logged (once each)" : "no longer logged");
}
}  // namespace fixes::captions
