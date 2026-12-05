// Pickup guns ([Gun]; "Controls > Guns" in the menus): the two-handed guns Death picks up in the world, like
// Salvation, the angel gun on Earth (angel_gun/angel_gun in scripts.obsp: a ScriptedProjectileWeapon, native class
// ProjectileWeapon; UseAmmo with 10000 rounds, ForceTargetCamera, attach point "BFG"). While one is held the game's
// input context is 6 ("aiming / firing", 0x14016D30C: the player has an item on the BFG attach point) and the camera
// is the aim camera (TargetCameraState with the gun's own offsets).
//
// The gun's data (ProjectileWeaponDesc): PrimaryFire (left mouse: Cooldown 0.1 s, overheat +0.01 per shot plus
// 0.005 per shot in a row, overheated at 1 for OverheatDuration 1.5 s, cooling 0.5 per second) and SecondaryFire
// (middle mouse, charged: 8 projectiles, Cooldown 1 s, overheat +0.6 / +0.2, RecoilHeightMin / Max 10 / 17 degrees),
// UseMovementScatter with MinMoveSpeed 45, MaxVelocity 240, MovementInitSpreadAngleMax 0.2 and MovementPenaltyPcnt 0.3,
// and its move state while held (MoveState 101251, which has no jump: the jump command arrives, the move state
// ignores it). All of this is the game's design; none of it comes from DS2Fix (the aim camera hook passes through at
// the default strength, and even below it uses fixed values while the gun is held).
//
// No recoil   (always on) The recoil kick starts in ProjectileWeapon::startRecoil (patches::kGunStartRecoil), run by
//             the weapon's animation event for the shot; the aim camera then adds the kick to its pitch / yaw. The
//             call is skipped, so no kick is picked and nothing reaches the camera.
// Steady aim  (always on) The weapon update's movement spread step (patches::kGunMoveScatter) widens the spread and
//             grows the reticle while Death moves (only guns with UseMovementScatter: Salvation); it is skipped (the
//             game's own path for guns without it). A shot in a row widens the spread too (patches::kGunShotSpread);
//             with a gun held (input context 6) that step is skipped as well, so the spread stays at the first shot's.
//             The camera distance and FOV don't change with movement either way.
// Aim circle  The aim camera (TargetCameraState) is the only caller of the HUD's Reticle_Scale: every aimed item
//             goes through it (patches::kGunReticleScale; rdi = the camera state, [rdi+0x130] = the aimed item,
//             rbx = that item as a ranged weapon or 0). It hands the HUD the weapon's reticle scale (+0x554: 1
//             standing, more while moving / firing; a fixed 1 for items that aren't ranged weapons). The HUD scales
//             its whole _root.targetreticle by it, whichever reticle the item shows (hudcanvas: generic, generic_gun
//             for Redemption and the pickup guns, portalgun for Voidwalker, ghosthook for Deathgrip, grabbable). It
//             gets kCircle / 100 (45%) instead: a fixed size that never grows, the same for every aimed gear
//             (Redemption, Deathgrip, Voidwalker, pickup guns, anything else that aims).
// Every gun  The handler gating above only works for guns whose move state sends the press through the interact
//             handler (Salvation, angel_gun/angel_gun). The DLC demon gun (demon_gun/demon_gun_dlc, ScriptedProjectile-
//             Weapon like the others, also on the BFG attach point: input context 6) drops on the raw press: neither
//             hook ran, a tap dropped it and chests didn't open (v0.6.0 report). So with a gun in hand (input context
//             6) of class demon_gun/... (demon_gun, demon_gun_dlc, demon_gun_dlc90) a keyboard / mouse interact
//             press is held back from the game from its first frame (gunpresslogic.h). Not for Salvation
//             (angel_gun/...): held back, the game's context manager never saw the key down and found no chest (a
//             tap opened nothing: v0.6.0-80 report); it keeps the handler gating, which lets the press through. On the next game
//             tick DS2Fix runs the player's context manager for it, as the handler would: a press it used (chest,
//             item, lever, NPC) stays hidden and never drops the gun. Otherwise the game sees the press only once it
//             is held for kHoldMs; then the gun's own drop runs, and once the gun is down the rest of the press is held
//             back (and the block time after the release applies). F2 Dev > Testing "Hold to drop: every gun" (off =
//             the handler gating only).
// Aim target While aiming, the aim camera also puts the lock-on reticle (reticule_focus: the target's name, level and
// name        health) over the aimed target and scales it by the UIManager's +0x1B0 pair (patches::kAimTargetScale);
//             locked on without aiming the focus camera gives the same reticle a fixed {1, 1}. With that pair above 1
//             the name and level were much bigger while aiming (user report, Earth gun). DS2Fix passes {1, 1} there
//             too (the centring uses the same value), so the text has its lock-on size with every aimed gear; the
//             aim circle (_root.targetreticle, no text in it) is scaled separately. F2 Dev > Testing "Aim: target
//             name at lock-on size".
// No Soul     Soul Splitter is instant-use gear: the game never makes it the active gear, so DS2Fix selects it itself
// Splitter    (gearscroll.cpp) and the real active gear stays underneath. The aim key (GameplayCommandId AIMMODE 0x17,
// aim         right mouse by default; the keyboard / mouse map builds the aim bit of its controller state from it)
//             then aimed that hidden gear (Redemption, Voidwalker, ...) while the HUD showed Soul Splitter. While
//             Soul Splitter is selected (gearscroll::InstantSelected) on foot (input context 0) in gameplay, the map's
//             answer for AIMMODE is "up", so the game never enters aim mode. Keyboard / mouse only (the controller's
//             map has its own query). That block only keeps aim mode from STARTING: while the aim camera is up (aim
//             started before Soul Splitter was selected, or on the other split body, whose aim shows when you control
//             it again) the press reaches the game, which toggles the aim off; the gear key and middle click pass
//             the same way (gearscroll.cpp), so the aimed gear fires / ends. Blocking them there left the aim stuck
//             (v0.6.0 report). Decided once per press (splitteraimlogic.h). F2 Dev > Testing "Splitter: aim can
//             always be left" (off = the old block). An aim left running on the body you switched away from stays
//             as the game keeps it; switching back shows it and the keys leave it.
// Split body The game's input context (patches::kInputContext, 6 = a gun on the BFG attach point) looks at one
// gun         player object, and with Soul Splitter's split bodies that wasn't the body holding the gun: a pickup gun
//             taken by a split body left the context at 0 (live_1205b report: "aim camera opened ... input context 0,
//             aimed angel_gun"), so the keys kept their on-foot meaning (left click did the gun's other attack, right
//             click nothing: one of the gun's three attacks worked). When the game answers 0 and the body you control
//             (the gear owner, gearscroll::Owner) has an item on its BFG attach point (the game's own lookup,
//             0x1404A2BB4, called from the context query), the answer is 6, as for the main body. F2 Dev > Testing
//             "Gun on a split body: gun keys".
// Hold to     The interact key (GameplayCommandId CONTEXT 5) goes to the move state's interact handler (base
// drop        MoveState 0x140618858). Its desc's AllowContext (flags +0x144 bit 8) must be set; OverrideContext
//             (bit 7) picks the order. Without it the player's context manager acts first (PlayerContextMan, player
//             +0xB28, activate 0x14065106C: open a chest, pick up an item, talk, pull a lever, pick up the gun, ...)
//             and the state's own interact transition (OnContext, desc +0xE0) runs only when that did nothing
//             (patches::kGunInteractDrop). The gun's move state has OverrideContext: its OnContext transition (the
//             drop) runs FIRST, so in the game a tap drops the gun even next to a chest
//             (patches::kGunInteractFirst). While the keyboard / mouse press is shorter than the hold time (kHoldMs)
//             that transition is cancelled at either place; at
//             the first one DS2Fix runs the context manager itself instead and the handler returns its answer, so a
//             tap opens a chest, picks up an item or pulls a lever. A press the context manager used never drops
//             the gun, even held on. Every press goes to the game as it is. If the key is
//             still down when the hold time is reached, the keyboard / mouse map's answer for CONTEXT
//             (patches::kInputCommandDown) goes up for kRepressS and down again, so the game sees a new press and
//             this time the drop goes through. Not for the controller (its map has its own query: no tracked press,
//             nothing cancelled). Once the gun is down (input context no longer 6) the rest of that press is held
//             back, and so are presses for kDropBlockS after its release, so the same press can't pick the dropped
//             gun up again (context 15). Only while really in gameplay (gamestate::InGameplay: no dialogue, menu or
//             cutscene) with the gun held. A press whose map stops asking for 0.25 s (release never seen) is
//             forgotten, so no held-back state can outlive it.

#include "fixes/gun.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/itemhelp.h"
#include "gunpresslogic.h"
#include "splitteraimlogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::gun {
namespace {
constexpr int kCmdJump = 4, kCmdContext = 5, kCmdAimMode = 0x17;  // GameplayCommandId
constexpr int kGunInputContext = 6;           // input context while an item is on the BFG attach point
constexpr int kFootInputContext = 0;          // input context on foot (gameplay)
constexpr int kAimItem = 0x130, kAimState = 0x118;  // TargetCameraState: aimed item, last reticle state
constexpr int kContextMan = 0xB28, kContextType = 0xD0;
constexpr int kDescUseAmmo = 0x424, kDescMoveScatter = 0x4D0;  // RangedWeaponDesc
constexpr int kRecoilUp = 0x568;                                // ProjectileWeapon: picked kick height
constexpr int kHoldMs = 300;  // hold the interact key this long to drop a gun
constexpr int kCircle = 45;  // the aim circle's fixed size, percent of the game's (was the AimCircleScale setting)
constexpr double kDropBlockS = 0.3;  // interact ignored this long after the key is released from a DS2Fix drop
constexpr double kStaleS = 0.25;     // a press whose map wasn't asked this long is over (its release was never seen)
constexpr double kRepressS = 0.05;   // key shown as up this long when the hold time is reached, then down again

using GetPlayer_t = void*(__fastcall*)(void*);
using InputContext_t = int(__fastcall*)();

SafetyHookInline g_recoilHook, g_cmdHook;
SafetyHookMid g_targetScaleHook;
SafetyHookMid g_scatterHook, g_shotSpreadHook, g_reticleHook, g_dropHook, g_firstHook;
uintptr_t g_scatterSkip = 0, g_shotSpreadSkip = 0, g_dropSkip = 0, g_firstSkip = 0;
using Activate_t = bool(__fastcall*)(void*);
Activate_t g_activate = nullptr;  // PlayerContextMan activate (0x14065106C), read from the call in kGunInteractFirst
GetPlayer_t g_getPlayer = nullptr;
InputContext_t g_inputContext = nullptr;
SafetyHookInline g_ctxHook;
using BfgItem_t = void**(__fastcall*)(void* character, void** out);  // the BFG attach point's item (a ref'd handle)
BfgItem_t g_bfgItem = nullptr;
std::atomic<bool> g_splitBodyGun{true};  // F2 Dev > Testing "Gun on a split body: gun keys"

std::atomic<bool> g_forceGame{false}, g_tryJump{false};
std::atomic<unsigned> g_forceJumps{0};
std::atomic<int> g_circle{kCircle};
std::atomic<bool> g_logRecoil{false}, g_logScatter{false};
test::AimInfo g_aim;                   // game thread: the last aim camera reticle step
std::atomic<double> g_aimT{-10};       // timing::Seconds of the last aim camera reticle step
std::atomic<bool> g_holdAllGuns{true};  // F2 Dev > Testing "Hold to drop: every gun"
std::atomic<bool> g_targetScale1{true};  // F2 Dev > Testing "Aim: target name at lock-on size"
std::atomic<bool> g_aimLeave{true};    // F2 Dev > Testing "Splitter: aim can always be left"
test::SplitAimStats g_splitAim;        // game thread: aim key with Soul Splitter selected (probe)

test::Stats g_stats;  // game thread

bool GameMode() { return g_forceGame.load(std::memory_order_relaxed); }
int HoldMs() { return GameMode() ? 0 : kHoldMs; }

bool GunHeld() {
    if (!g_inputContext) return false;
    __try {
        return g_inputContext() == kGunInputContext;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <class T>
T ReadSafe(uintptr_t p, T fallback) {
    __try {
        return *reinterpret_cast<const T*>(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}

void* CallGetPlayer() {
    if (!g_getPlayer) return nullptr;
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ReadContextType() {
    auto player = reinterpret_cast<uintptr_t>(CallGetPlayer());
    if (!player) return -1;
    uintptr_t man = ReadSafe<uintptr_t>(player + kContextMan, 0);
    return man ? ReadSafe<int>(man + kContextType, -1) : -1;
}

// ---- Gun on a split body: the input context of the body you control
bool BodyHoldsGun(void* body) {
    void* out = nullptr;
    __try {
        g_bfgItem(body, &out);
        if (!out) return false;
        // Release the handle, as the game does.
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(out) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(out))[0](out, 1);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int __fastcall InputContextDetour() {
    int c = g_ctxHook.call<int>();
    if (c != 0 || !g_bfgItem || !g_splitBodyGun.load(std::memory_order_relaxed)) return c;
    void* body = fixes::gearscroll::Owner();
    if (!body || !BodyHoldsGun(body)) return c;
    static void* logged = nullptr;
    if (logged != body) {
        logged = body;
        logger::Info("Gun: the body you control holds a gun but the game's input context is 0 (a split body?): gun "
                     "keys (context 6) for it");
    }
    return kGunInputContext;
}

// ---- No recoil
void __fastcall StartRecoilDetour(uintptr_t weapon) {
    ++g_stats.recoilStarts;
    g_stats.lastRecoilT = timing::Seconds();
    if (!GameMode()) {
        ++g_stats.recoilSkipped;
        g_stats.lastRecoilUp = 0;
        if (!g_logRecoil.exchange(true)) {
            uintptr_t fire = ReadSafe<uintptr_t>(weapon + 0x548, 0);
            logger::Info("Gun: recoil kick removed (the shot's kick would be {:.0f}..{:.0f} degrees up)",
                         fire ? ReadSafe<float>(fire + 0x64, 0) : 0.0f, fire ? ReadSafe<float>(fire + 0x68, 0) : 0.0f);
        }
        return;
    }
    g_recoilHook.call<void>(weapon);
    g_stats.lastRecoilUp = ReadSafe<float>(weapon + kRecoilUp, 0);
}

// ---- Steady aim (rdi = weapon, rbx = RangedWeaponDesc)
void OnMoveScatter(safetyhook::Context& ctx) {
    uintptr_t desc = ctx.rbx;
    if (desc && ReadSafe<uint8_t>(desc + kDescUseAmmo, 0)) {
        g_stats.weapon = reinterpret_cast<void*>(ctx.rdi);
        g_stats.desc = reinterpret_cast<void*>(desc);
        ++g_stats.updates;
    }
    if (GameMode() || !desc || !ReadSafe<uint8_t>(desc + kDescMoveScatter, 0)) return;
    ++g_stats.scatterSkips;
    if (!g_logScatter.exchange(true)) logger::Write("Gun: movement spread off: the spread keeps its size");
    ctx.rip = g_scatterSkip;
}

// A shot in a row widens the spread (rbx = weapon); skipped while a gun is held.
void OnShotSpread(safetyhook::Context& ctx) {
    if (GameMode() || !GunHeld()) return;
    ++g_stats.shotSpreadSkips;
    ctx.rip = g_shotSpreadSkip;
}

// ---- Aim circle: xmm8 = the reticle scale going to the HUD, rbx = the aimed weapon (0 = none)

// Every aimed item (rdi = TargetCameraState): its class is logged once per item.
void NoteAimItem(uintptr_t item, bool applied) {
    static uintptr_t last = 0;
    static bool lastApplied = false;
    if (item == last && applied == lastApplied) return;
    last = item;
    lastApplied = applied;
    if (!item) return;
    std::string cls = fixes::itemhelp::ItemClassName(reinterpret_cast<void*>(item));
    if (applied)
        logger::Info("Gun: aiming {}: aim circle {}%", cls.empty() ? "?" : cls, g_circle.load());
    else
        logger::Info("Gun: aiming {}: aim circle at the game's size", cls.empty() ? "?" : cls);
}

void OnReticleScale(safetyhook::Context& ctx) {
    uintptr_t item = ReadSafe<uintptr_t>(ctx.rdi + kAimItem, 0);
    g_aim.item = reinterpret_cast<void*>(item);
    g_aim.state = static_cast<int>(ctx.r14 & 0xFFFFFFFF);
    g_aim.lastState = ReadSafe<int>(ctx.rdi + kAimState, -1);
    g_aim.scale = ctx.xmm8.f32[0];
    g_aimT.store(timing::Seconds(), std::memory_order_relaxed);
    ++g_aim.steps;
    // Aim mode reached with Soul Splitter selected: a path the aim block doesn't cover (logged once per aim).
    static unsigned splitterAimSteps = 0;
    if (fixes::gearscroll::InstantSelected()) {
        if (splitterAimSteps++ == 0)
            logger::Info("Gun: aim camera opened with Soul Splitter selected (not blocked; input context {}, aimed {})",
                         g_inputContext ? g_inputContext() : -1,
                         fixes::itemhelp::ItemClassName(reinterpret_cast<void*>(item)));
    } else {
        splitterAimSteps = 0;
    }
    bool apply = !GameMode();
    NoteAimItem(item, apply);
    if (!apply) return;
    ctx.xmm8.f32[0] = static_cast<float>(g_circle.load(std::memory_order_relaxed)) / 100.0f;
}

// ---- Aim target name: rcx = the scale pair (two floats) for the lock-on reticle over the aimed target.
void OnAimTargetScale(safetyhook::Context& ctx) {
    uint64_t game = ctx.rcx;
    static uint64_t logged = 0;
    bool fix = !GameMode() && g_targetScale1.load(std::memory_order_relaxed);
    if (game != logged) {
        logged = game;
        float f[2];
        std::memcpy(f, &game, sizeof f);
        logger::Info("Gun: aim target name / level: game scale {:.2f} x {:.2f}{}", f[0], f[1],
                     fix ? ", shown at the lock-on size 1 x 1" : "");
    }
    if (fix) ctx.rcx = 0x3F8000003F800000ull;  // {1.0f, 1.0f}
}

// ---- No Soul Splitter aim: the keyboard / mouse map's AIMMODE answer while Soul Splitter is selected on foot.
bool BlockSplitterAim(int inputContext, bool down) {
    static int decided = -1;  // this press: -1 not decided yet, 0 passed, 1 held back (decided once per press)
    if (!down) {
        decided = -1;
        return false;
    }
    if (decided >= 0) return decided == 1;
    if (GameMode() || inputContext != kFootInputContext || !fixes::gearscroll::InstantSelected() ||
        !gamestate::InGameplay())
        return false;  // not decided: asked again next query
    splitteraim::Input in;
    in.splitterSelected = true;
    in.aiming = AimingNow();
    in.leaveAllowed = g_aimLeave.load(std::memory_order_relaxed);
    if (!splitteraim::BlockAimKey(in)) {  // aim is up: the key toggles it off (it must reach the game)
        decided = 0;
        ++g_splitAim.aimKeyPassed;
        g_splitAim.lastPassT = timing::Seconds();
        logger::Info("Gun: aim key passed with Soul Splitter selected: aim is up, the key leaves it");
        return false;
    }
    decided = 1;
    ++g_splitAim.aimKeyBlocked;
    logger::Info("Gun: aim key ignored: Soul Splitter is selected (it doesn't aim)");
    return true;
}

// ---- Hold to drop (game thread)
struct Press {
    void* map = nullptr;     // the input map that reported the key down
    double t0 = 0;
    double seen = 0;         // last query of the press's map
    bool gun = false;        // pressed in gameplay with a gun in hand
    bool cancelled = false;  // the game's drop transition was cancelled for this press (shorter than the hold time)
    bool allow = false;      // hold time reached: the next drop transition goes through
    double upUntil = 0;      // ... the key is shown as up until then, so the game sees a new press
    bool drop = false;       // the drop transition went through
    bool dropped = false;    // drop and the gun is down: the rest of the press is held back
    bool blocked = false;    // a press inside the block time after a drop: held back whole
    bool used = false;       // the context manager used the press (chest, item, lever, ...): never a drop
    bool hidden = false;     // every-gun mode: hidden from the game from its start (gunpresslogic.h)
    bool activateDue = false;  // ... the context manager is still to be run for it (next game tick)
};
Press g_press;
double g_blockUntil = 0;  // timing::Seconds until which new interact presses are held back (after a drop)
bool g_jumpDown = false;

// The gun in hand drops on the raw interact press, not through the move state's interact handler (the DLC demon guns,
// demon_gun/...): only for those the press is held back from its start. The others (Salvation, angel_gun/...) keep
// the handler gating: the game must see the press, its context manager only finds a chest / item / lever while the
// key is down (held back from the start, a tap at a chest found context 0 and opened nothing: v0.6.0-80 report).
// Unknown class (weapon not seen yet): the handler gating.
// Where the gun is found: the objects on the player's attach points (the game's isCarrying list), and the item the aim
// camera aims (TargetCameraState +0x130, the item NoteAimItem logs): a pickup gun forces the aim camera, so while it
// is in hand that is the gun. The attach list alone missed the DLC90 demon gun (demon_gun/demon_gun_dlc90: logged as
// aimed, never found in the list), so a tap dropped it (v0.6.0 report); the aimed item is asked first.
bool RawDropGun() {
    static void* last = nullptr;
    static gunpress::Kind lastKind = gunpress::Kind::Unknown;
    void* cand[17];
    int nc = 0;
    // The aimed item, if the aim camera ran just now.
    if (timing::Seconds() - g_aimT.load(std::memory_order_relaxed) < 1.0 && g_aim.item) cand[nc++] = g_aim.item;
    // The objects on the player's attach points (+0x430 entries of 16 bytes, object at +8, count +0x438); the pickup
    // gun is the one on the BFG point.
    auto player = reinterpret_cast<uintptr_t>(CallGetPlayer());
    uintptr_t list = player ? ReadSafe<uintptr_t>(player + 0x430, 0) : 0;
    int n = player ? ReadSafe<int>(player + 0x438, 0) : 0;
    for (int i = 0; list && i < n && i < 16; ++i)
        if (void* obj = reinterpret_cast<void*>(ReadSafe<uintptr_t>(list + i * 16 + 8, 0))) cand[nc++] = obj;
    std::string seen;  // what was looked at, for the "class unknown" line
    for (int i = 0; i < nc; ++i) {
        void* obj = cand[i];
        if (obj == last) return lastKind == gunpress::Kind::RawDrop;
        std::string cls = fixes::itemhelp::ItemClassName(obj);
        gunpress::Kind kind = gunpress::Classify(cls);
        if (kind == gunpress::Kind::Unknown) {  // not a gun (another carried object, Redemption) or no class
            if (seen.size() < 200) seen += (seen.empty() ? "" : ", ") + (cls.empty() ? std::string("?") : cls);
            continue;
        }
        last = obj;
        lastKind = kind;
        bool raw = kind == gunpress::Kind::RawDrop;
        const char* where = i == 0 && cand[0] == g_aim.item ? "aimed" : "carried";
        logger::Info("Gun: pickup gun {} ({}): interact press {}", cls, where,
                     raw ? "held back from its start (it drops on the raw press)"
                         : "goes to the game, the drop is held back in its interact handler");
        return raw;
    }
    static bool unknownLogged = false;
    if (!std::exchange(unknownLogged, true))
        logger::Warn("Gun: a gun is in hand but its class wasn't found (looked at {} object(s): {}); the interact press "
                     "goes to the game, so a tap may drop it",
                     nc, seen.empty() ? "none" : seen);
    return false;
}

bool GateContext(void* map, int inputContext, bool down) {
    double now = timing::Seconds();
    if (!down) {
        if (map == g_press.map) {
            if (g_press.hidden && !g_press.allow &&
                gunpress::KeptOnRelease((now - g_press.t0) * 1000.0, HoldMs(), g_press.used)) {
                ++g_stats.tapsHeld;
                logger::Info("Gun: interact key released after {:.2f} s: gun kept (hold {} ms to drop it)",
                             now - g_press.t0, HoldMs());
            } else if (g_press.cancelled && !g_press.drop && !g_press.used) {
                ++g_stats.tapsHeld;
                logger::Info("Gun: interact key released after {:.2f} s: gun kept (hold {} ms to drop it)",
                             now - g_press.t0, HoldMs());
            }
            if (g_press.drop && !GameMode()) g_blockUntil = now + kDropBlockS;
            g_press = {};
        }
        return false;
    }
    // A press whose release was never seen (the map stopped asking, e.g. a dialogue or menu opened) is over.
    if (g_press.map && now - g_press.seen > kStaleS) g_press = {};
    if (!g_press.map) {  // a new press
        g_press = {};
        g_press.map = map;
        g_press.t0 = now;
        // Only in gameplay with a gun really in hand: never in dialogue, menus or cutscenes.
        bool play = gamestate::InGameplay();
        g_press.gun = play && inputContext == kGunInputContext;
        if (now < g_blockUntil && !GameMode() && play) {
            g_press.blocked = true;
            logger::Info("Gun: interact key pressed right after a drop: ignored");
        } else if (g_press.gun) {
            ++g_stats.presses;
            g_stats.pressContext = ReadContextType();
            g_stats.pressGated = false;
            g_stats.pressUsed = false;
            if (!GameMode() && HoldMs() > 0 && g_activate && g_holdAllGuns.load(std::memory_order_relaxed) &&
                RawDropGun()) {
                g_press.hidden = true;  // the game sees it only after the hold time (or never, if it was used)
                g_press.activateDue = true;
                logger::Info("Gun: interact key pressed with a gun (context {}): held back, the context manager acts "
                             "on it",
                             g_stats.pressContext);
            } else {
                logger::Info("Gun: interact key pressed with a gun (context {}): passed on", g_stats.pressContext);
            }
        }
    }
    if (map != g_press.map) return true;
    g_press.seen = now;
    if (g_press.blocked || g_press.dropped) return false;
    if (g_press.drop && inputContext != kGunInputContext) {  // the gun is down: hold back the rest of the press
        g_press.dropped = true;
        return false;
    }
    if (g_press.hidden && g_press.allow) {  // shown since the hold time: until the gun is down, then held back
        if (inputContext != kGunInputContext) {
            g_press.drop = true;  // the release starts the block time (no re-pick of the dropped gun)
            g_press.dropped = true;
            return false;
        }
        return true;
    }
    if (g_press.hidden && !g_press.allow) {
        double heldMs = (now - g_press.t0) * 1000.0;
        if (g_press.activateDue || gunpress::Answer(heldMs, HoldMs(), g_press.used) == gunpress::Show::Up)
            return false;  // tap so far, or used by the context manager (activateDue: not run yet, wait for it)
        if (inputContext != kGunInputContext) return false;  // the gun is gone some other way
        g_press.allow = true;  // the game sees the press now (first time): its drop goes through
        ++g_stats.holdsPassed;
        logger::Info("Gun: interact key held {:.2f} s: dropping the gun", now - g_press.t0);
        return true;
    }
    if (g_press.cancelled && !g_press.used && !g_press.allow && inputContext == kGunInputContext &&
        (now - g_press.t0) * 1000.0 >= HoldMs()) {
        g_press.allow = true;
        g_press.upUntil = now + kRepressS;
        ++g_stats.holdsPassed;
        logger::Info("Gun: interact key held {:.2f} s: dropping the gun", now - g_press.t0);
    }
    return now >= g_press.upUntil;
}

// The move state's own interact transition (OnContext): with a gun in hand it drops the gun. True = cancel it (a
// keyboard / mouse press shorter than the hold time, or one the context manager used), false = let it run.
bool CancelDrop(const char* where) {
    if (GameMode() || HoldMs() <= 0 || !g_press.map || !g_press.gun || g_press.blocked) return false;
    if (!GunHeld() || !gamestate::InGameplay()) return false;
    if (g_press.allow && !g_press.used) {
        g_press.drop = true;
        return false;
    }
    if (!g_press.cancelled) {
        g_press.cancelled = true;
        g_stats.pressGated = true;
        logger::Info("Gun: drop held back ({}; hold {} ms to drop the gun)", where, HoldMs());
    }
    return true;
}

// After the context manager did nothing (rbx = move state; states without OverrideContext).
void OnInteractDrop(safetyhook::Context& ctx) {
    if (!CancelDrop("nothing to interact with")) return;
    ctx.rcx = 0;  // the handler answers "not handled"
    ctx.rip = g_dropSkip;
}

bool CallActivate(void* man) {
    __try {
        return g_activate(man);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Before the context manager (OverrideContext: the gun's move state; rbx = move state). When the drop is cancelled the
// context manager runs here, as the handler would run it next, and the handler returns its answer.
void OnInteractFirst(safetyhook::Context& ctx) {
    if (!CancelDrop("the press goes to the context manager")) return;
    uintptr_t player = ReadSafe<uintptr_t>(ctx.rbx + 0x18, 0);
    uintptr_t man = player ? ReadSafe<uintptr_t>(player + kContextMan, 0) : 0;
    bool used = man && CallActivate(reinterpret_cast<void*>(man));
    if (used && !g_press.used) {
        g_press.used = true;
        g_stats.pressUsed = true;
        ++g_stats.pressesUsed;
        logger::Info("Gun: interact press used by the game (context {}): gun kept", g_stats.pressContext);
    }
    ctx.rcx = used ? 1 : 0;
    ctx.rip = g_firstSkip;
}

// Game thread, start of every frame: the context manager for a held-back gun press (every-gun mode), as the game's
// interact handler would run it. Used (chest, item, lever, NPC) = the press stays hidden and never drops the gun.
void OnTick() {
    if (!g_press.activateDue) return;
    g_press.activateDue = false;
    if (!GunHeld() || !gamestate::InGameplay()) return;
    auto player = reinterpret_cast<uintptr_t>(CallGetPlayer());
    uintptr_t man = player ? ReadSafe<uintptr_t>(player + kContextMan, 0) : 0;
    bool used = man && CallActivate(reinterpret_cast<void*>(man));
    if (used) {
        g_press.used = true;
        g_stats.pressUsed = true;
        ++g_stats.pressesUsed;
        logger::Info("Gun: interact press used by the game (context {}): gun kept", g_stats.pressContext);
    }
}

// Test only: the player's forceJump (script native 0x1404ACF5C: character vtable slot 0x610).
using ForceJump_t = void(__fastcall*)(void*, void*, void*);
void ForceJump() {
    void* p = CallGetPlayer();
    if (!p) return;
    __try {
        (*reinterpret_cast<ForceJump_t*>(*reinterpret_cast<char**>(p) + 0x610))(p, nullptr, nullptr);
        ++g_forceJumps;
        logger::Info("Gun: test: forceJump called with the gun held");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        logger::Warn("Gun: test: forceJump faulted");
    }
}

bool __fastcall CommandDownDetour(void* map, int command, int inputContext) {
    bool down = g_cmdHook.call<bool>(map, command, inputContext);
    if (command == kCmdContext) return GateContext(map, inputContext, down);
    if (command == kCmdAimMode) return down && !BlockSplitterAim(inputContext, down);
    if (command == kCmdJump && inputContext == kGunInputContext) {
        if (down && !g_jumpDown) {
            ++g_stats.jumpPresses;
            g_stats.lastJumpPress = timing::Seconds();
            if (g_tryJump.load(std::memory_order_relaxed)) ForceJump();
        }
        g_jumpDown = down;
    }
    return down;
}
}  // namespace

void* HeldGun() { return GunHeld() ? g_stats.weapon : nullptr; }

bool AimingNow() { return timing::Seconds() - g_aimT.load(std::memory_order_relaxed) < 0.25; }
bool AimLeave() { return g_aimLeave.load(); }
bool SplitBodyGun() { return g_splitBodyGun.load(); }
void SetSplitBodyGun(bool on) {
    if (g_splitBodyGun.exchange(on) != on)
        logger::Info("Gun: a gun on a split body {} (F2 Dev > Testing)",
                     on ? "gets the gun keys" : "keeps the game's input context (on-foot keys)");
}
bool HoldAllGuns() { return g_holdAllGuns.load(); }
void SetHoldAllGuns(bool on) {
    if (g_holdAllGuns.exchange(on) != on)
        logger::Info("Gun: hold to drop {} (F2 Dev > Testing)",
                     on ? "for every pickup gun (the press is held back from its start)"
                        : "through the interact handler only (Salvation; the DLC demon gun drops on a tap)");
}
bool AimTargetScaleFix() { return g_targetScale1.load(); }
void SetAimTargetScaleFix(bool on) {
    if (g_targetScale1.exchange(on) != on)
        logger::Info("Gun: aim target name / level {} (F2 Dev > Testing)",
                     on ? "at the lock-on size" : "at the game's aim size");
}
void SetAimLeave(bool on) {
    if (g_aimLeave.exchange(on) != on)
        logger::Info("Gun: with Soul Splitter selected, an aim already up {} (F2 Dev > Testing)",
                     on ? "can be left with the aim / gear key" : "blocks the aim / gear key as before (can stick)");
}

namespace test {
void ForceGame(bool on) { g_forceGame = on; }
void TryForceJump(bool on) { g_tryJump = on; }
unsigned ForceJumps() { return g_forceJumps.load(); }
int InputContextNow() {
    if (!g_inputContext) return -1;
    __try {
        return g_inputContext();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
Stats Get() { return g_stats; }
AimInfo Aim() { return g_aim; }
SplitAimStats SplitAim() { return g_splitAim; }
int ContextType() { return ReadContextType(); }
bool Interact() {
    auto player = reinterpret_cast<uintptr_t>(CallGetPlayer());
    uintptr_t man = player ? ReadSafe<uintptr_t>(player + kContextMan, 0) : 0;
    return man && g_activate && CallActivate(reinterpret_cast<void*>(man));
}
void* Player() { return CallGetPlayer(); }
int HoldMs() { return fixes::gun::HoldMs(); }
}  // namespace test

void Reload() {
    static bool first = true;
    if (first) logger::Info("Gun: aim circle {}% (every aimed gear), hold to drop {} ms", g_circle.load(), kHoldMs);
    first = false;
    g_logRecoil = false;
    g_logScatter = false;
}

void Install() {
    Reload();
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t a = memory::Resolve(patches::kGunStartRecoil)) {
        g_recoilHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&StartRecoilDetour));
        g_stats.hooked[0] = static_cast<bool>(g_recoilHook);
    }
    if (uintptr_t a = memory::Resolve(patches::kGunMoveScatter)) {
        g_scatterSkip = a + patches::kGunMoveScatter.skipOffset;
        g_scatterHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnMoveScatter);
        g_stats.hooked[1] = static_cast<bool>(g_scatterHook);
    }
    g_inputContext = reinterpret_cast<InputContext_t>(memory::Resolve(patches::kInputContext));
    // Its BFG item lookup: call 0x1404A2BB4 at +0xC1 (rcx = the player, rdx = the out handle).
    if (auto* c = reinterpret_cast<const uint8_t*>(g_inputContext); c && c[0xC1] == 0xE8) {
        g_bfgItem = reinterpret_cast<BfgItem_t>(c + 0xC6 + *reinterpret_cast<const int32_t*>(c + 0xC2));
        g_ctxHook = safetyhook::create_inline(reinterpret_cast<void*>(g_inputContext),
                                              reinterpret_cast<void*>(&InputContextDetour));
    }
    if (!g_ctxHook)
        logger::Write("Gun: input context not hooked (a gun on a Soul Splitter body keeps the on-foot keys)");
    if (uintptr_t a = memory::Resolve(patches::kGunShotSpread); a && g_inputContext) {
        g_shotSpreadSkip = a + patches::kGunShotSpread.skipOffset;
        g_shotSpreadHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnShotSpread);
    }
    if (uintptr_t a = memory::Resolve(patches::kAimTargetScale))
        g_targetScaleHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnAimTargetScale);
    if (uintptr_t a = memory::Resolve(patches::kGunReticleScale); a && g_inputContext)
        g_reticleHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnReticleScale);
    if (uintptr_t a = memory::Resolve(patches::kGunInteractDrop); a && g_inputContext) {
        g_dropSkip = a + patches::kGunInteractDrop.skipOffset;
        g_dropHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnInteractDrop);
    }
    if (uintptr_t a = memory::Resolve(patches::kGunInteractFirst); a && g_inputContext) {
        uintptr_t call = a + 0x23;  // call 0x14065106C (context manager activate)
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) {
            g_activate = reinterpret_cast<Activate_t>(call + 5 + *reinterpret_cast<const int32_t*>(call + 1));
            g_firstSkip = a + patches::kGunInteractFirst.skipOffset;
            g_firstHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnInteractFirst);
        }
    }
    framelimiter::AddTickListener(&OnTick);
    if (uintptr_t a = memory::Resolve(patches::kInputCommandDown)) {
        g_cmdHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&CommandDownDetour));
        g_stats.hooked[2] = static_cast<bool>(g_cmdHook);
    }
    logger::Info("Gun: hooks: recoil {}, movement spread {}, shot spread {}, aim circle {}, interact key {}, drop {}, "
                 "drop first {}",
                 g_stats.hooked[0] ? "ok" : "MISSING", g_stats.hooked[1] ? "ok" : "MISSING",
                 g_shotSpreadHook ? "ok" : "MISSING", g_reticleHook ? "ok" : "MISSING",
                 g_stats.hooked[2] ? "ok" : "MISSING", g_dropHook ? "ok" : "MISSING (drops at once)",
                 g_firstHook ? "ok" : "MISSING (a tap drops the gun)");
}
}  // namespace fixes::gun
