// Hold back a level-up that comes during a cutscene or NPC dialogue and make it once gameplay resumes. Always on.
//
// The bug (vanilla since 2015; Steam 574933780658195373 "stuck in angel level of tree of life", the officer's answer:
// "a known issue that occurs when you level up while meeting him"; known bugs #2 / #50 in docs/development.md): Death meets the Archon in
// Lostlight (z3_world, Z3_AO) with an almost full XP bar, and the game gets stuck or crashes at the end of the scene.
// Players' workaround: level up first.
//
// The Archon's scene (worlds.bin, visual scripts in z3_world): Z3_MQ1_Archon_VSM's trigger Z3_MQ1_Archon_Trg sends
// Play_CS14 to Z3_AO_01_VSM, whose CinematicModule plays Z3_AO_01_cinematic. Its finish (onCinematicComplete) calls
// back "Cutscene14 Done", which in the same frame removes the cinematic Archon, spawns the dialogue Archon
// (Archon_QUEST), completes objective Z3MQ1_obj1_find_archon (quest_z3mq0_find_archon: its XP reward), adds the
// quest Rod of Arafel and autosaves 0.5 s later. Z3_AO_01_cinema15.1b (the Rod of Arafel's return) completes
// Z3MQ1 the same way. So the quest XP lands while the scene is handing control back.
//
// What a level-up does (Player::addExperience 0x1404A73D8, patches.h kAddExperience): the XP is added to the XP into
// the level ([[[player data]+0x10]+0x24]) and onAddExperience is sent; then, while that reaches the level's
// requirement (required-XP lookup, desc + level): subtract it, level+1 (player+0xA4), recompute stats (vtable
// +0x460), +1 skill point, the script events onLevelUp and onAddSkillPoint on the player and to every listener (the
// HUD's level-up message), and finally Death plays his "LevelUp" animation (0x1406A3CE4, blend 0.25 s). That
// animation and the level-up UI then run on top of a scene that is still giving control back, with the script's
// spawns / move states going on.
//
// Fix: a mid hook on the level-up check (`cmp [xp+0x24], ebx; jb`, kLevelUpCheck) makes the check fail while a
// cutscene or NPC dialogue camera is up (camera::ScriptedCameraActive) or was up in the last 1.5 s. The XP stays
// added (the bar is just over full), nothing else in addExperience changes. Once the hold is over and the player is
// in plain gameplay (gamestate::InGameplay: no menu, pause, loading or dialogue), DS2Fix calls the game's
// addExperience with 0 XP: the game's own loop then makes every level-up that is due, with its skill points, events,
// HUD message and animation, exactly as for any XP. Generic rather than only for the Archon: the same timing applies
// to every quest reward handed out at a scene's end or in a conversation, and the only change is that the level-up
// message comes a moment later. A level-up the player asks for (cheats buttons) is never held.
// If the game is saved while a level-up is held (the autosave right after the scene) and that save is loaded later,
// the over-full XP is in the save and the next XP Death gets outside a scene makes the level-up.
// Logged: "LevelUp: ...".
#include "fixes/leveldefer.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "leveldeferlogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::leveldefer {
namespace {
namespace ll = leveldeferlogic;

constexpr int kAddExpSlot = 0x5F8;  // Player::addExperience in every player-class vtable
constexpr int kLevelSlot = 0x250;   // getLevel
constexpr int kLevelOffset = 0xA4;  // player: level (addExperience increments it)
constexpr int kXpOffset = 0x24;     // XP holder: XP into the current level

using GetPlayer_t = void*(__fastcall*)(void*);
using AddExp_t = uintptr_t(__fastcall*)(void*, int);
using DescGet_t = void**(__fastcall*)(void*, void**);
using RequiredXp_t = unsigned(__fastcall*)(void*, int);
using VInt_t = int(__fastcall*)(void*);

SafetyHookMid g_hook;
GetPlayer_t g_getPlayer = nullptr;
uintptr_t g_addExp = 0;
DescGet_t g_descGet = nullptr;
RequiredXp_t g_requiredXp = nullptr;

int g_bypass = 0;               // game thread
bool g_testHold = false;        // game thread
bool g_testOn = true;           // game thread
double g_lastScripted = -1;     // game thread: Seconds() of the last frame with a scene / dialogue camera
bool g_pending = false;         // game thread
int g_heldLevel = 0;            // level when the first held level-up came
unsigned g_held = 0, g_applied = 0;

template <class T>
T VFunc(void* obj, int slot) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[slot / 8]);
}

void* CallGetPlayer() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The player, only if its class uses the Player::addExperience we know.
void* Player() {
    void* p = CallGetPlayer();
    if (!p || !g_addExp) return nullptr;
    __try {
        return reinterpret_cast<uintptr_t>(VFunc<void*>(p, kAddExpSlot)) == g_addExp ? p : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ReadLevel(void* p) {
    __try {
        return VFunc<VInt_t>(p, kLevelSlot)(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool CallAddExp(void* p, int xp) {
    __try {
        reinterpret_cast<AddExp_t>(g_addExp)(p, xp);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadInt(uintptr_t base, int off) {
    __try {
        return *reinterpret_cast<const int*>(base + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool HoldNow() {
    bool scripted = camera::ScriptedCameraActive();
    double now = timing::Seconds();
    if (scripted) g_lastScripted = now;
    return ll::ShouldHold(g_bypass > 0, g_testHold, scripted, g_lastScripted < 0 ? -1.0 : now - g_lastScripted);
}

// rdi = player, rsi = XP holder, rbx = XP the level needs; at `cmp [rsi+0x24], ebx` / `jb` (no level-up).
void OnLevelUpCheck(safetyhook::Context& ctx) {
    int xp = ReadInt(ctx.rsi, kXpOffset);
    unsigned need = static_cast<unsigned>(ctx.rbx);
    if (xp < 0 || static_cast<unsigned>(xp) < need) return;  // no level-up this time
    if (!HoldNow() || !g_testOn) return;
    ctx.rbx = 0xFFFFFFFFull;  // the check fails: `jb` to the end, the XP stays added
    ++g_held;
    if (!g_pending) {
        g_pending = true;
        g_heldLevel = ReadInt(ctx.rdi, kLevelOffset);
        logger::Info("LevelUp: level-up held back ({}; level {}, XP {} of {} needed); made once gameplay resumes",
                     g_testHold ? "test hold" : gamestate::Reason()[0] ? gamestate::Reason() : "just after a scene",
                     g_heldLevel, xp, need);
    }
}

void OnTick() {
    bool hold = HoldNow();  // also keeps the "last scene" time current
    if (!ll::ShouldApply(g_pending, gamestate::InGameplay() && !framelimiter::Loading(), hold)) return;
    g_pending = false;
    void* p = Player();
    if (!p) {
        logger::Write("LevelUp: held level-up dropped: no player (the over-full XP makes it at the next XP gain)");
        return;
    }
    int before = ReadLevel(p);
    bool ok;
    {
        Bypass b;
        ok = CallAddExp(p, 0);  // the game's own level-up loop, for every level that is due
    }
    int after = ReadLevel(p);
    if (after > before) ++g_applied;
    logger::Info("LevelUp: held level-up made{}: level {} -> {}", ok ? "" : " (addExperience FAILED)", before, after);
}
}  // namespace

Bypass::Bypass() { ++g_bypass; }
Bypass::~Bypass() { --g_bypass; }

bool Ready() { return g_hook && g_getPlayer && g_addExp; }
void SetTestEnabled(bool on) { g_testOn = on; }
void SetTestHold(bool on) { g_testHold = on; }
bool Pending() { return g_pending; }
unsigned Held() { return g_held; }
unsigned Applied() { return g_applied; }

bool PlayerLevel(int* level, unsigned* required) {
    void* p = Player();
    if (!p || !g_descGet || !g_requiredXp) return false;
    __try {
        *level = VFunc<VInt_t>(p, kLevelSlot)(p);
        void* desc = nullptr;
        g_descGet(p, &desc);
        if (!desc) return false;
        *required = g_requiredXp(desc, *level);
        // Release the reference the getter added (count at +8; 0 -> the object's deleting destructor, slot 0).
        if (_InterlockedDecrement(reinterpret_cast<volatile long*>(static_cast<char*>(desc) + 8)) == 0)
            (*reinterpret_cast<void(__fastcall***)(void*, int)>(desc))[0](desc, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool GiveXp(int xp) {
    void* p = Player();
    return p && CallAddExp(p, xp);
}

void Install() {
    uintptr_t getPlayer = memory::Resolve(patches::kGetPlayer);
    uintptr_t addExp = memory::Resolve(patches::kAddExperience);
    uintptr_t check = memory::Resolve(patches::kLevelUpCheck);
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (!getPlayer || !addExp || !check) {
        logger::Write("LevelUp: not installed (game code not found); level-ups during scenes are not held back");
        return;
    }
    g_getPlayer = reinterpret_cast<GetPlayer_t>(getPlayer);
    g_addExp = addExp;
    g_descGet = reinterpret_cast<DescGet_t>(call(addExp + 0x3CA));
    g_requiredXp = reinterpret_cast<RequiredXp_t>(call(addExp + 0x3E4));
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(check), &OnLevelUpCheck);
    if (!g_hook) {
        logger::Write("LevelUp: hook failed; level-ups during scenes are not held back");
        return;
    }
    framelimiter::AddTickListener(&OnTick);
    logger::Write("LevelUp: installed (level-ups during cutscenes / NPC dialogue are made when gameplay resumes)");
}
}  // namespace fixes::leveldefer
