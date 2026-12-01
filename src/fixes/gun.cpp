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
// Aim circle  The aim camera hands the weapon's reticle scale (+0x554: 1 standing, more while moving / firing) to the
//             HUD's Reticle_Scale (patches::kGunReticleScale). With a gun held it gets AimCircleScale / 100 instead:
//             a fixed size that never grows, like Redemption's.
// Hold to     The interact key (GameplayCommandId CONTEXT 5) goes to the move state's interact handler (base
// drop        MoveState 0x140618858). It first lets the player's context manager act (PlayerContextMan, player +0xB28,
//             activate 0x14065106C: open a chest, pick up an item, talk, pull a lever, pick up the gun, ...). Only when
//             that did nothing does the state take its own interact transition, which with a gun in hand drops the
//             gun (patches::kGunInteractDrop). Every press goes to the game as it is, so chests, potions, levers and
//             the rest work as in the game; only that drop transition is cancelled (the handler answers "not
//             handled") while the keyboard / mouse press is shorter than the hold time (kHoldMs, always on). If the key is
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
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::gun {
namespace {
constexpr const wchar_t* kSection = L"Gun";
constexpr int kCmdJump = 4, kCmdContext = 5;  // GameplayCommandId
constexpr int kGunInputContext = 6;           // input context while an item is on the BFG attach point
constexpr int kContextMan = 0xB28, kContextType = 0xD0;
constexpr int kDescUseAmmo = 0x424, kDescMoveScatter = 0x4D0;  // RangedWeaponDesc
constexpr int kRecoilUp = 0x568;                                // ProjectileWeapon: picked kick height
constexpr int kHoldMs = 300;  // hold the interact key this long to drop a gun
constexpr int kMinCircle = 40, kMaxCircle = 150;
constexpr double kDropBlockS = 0.3;  // interact ignored this long after the key is released from a DS2Fix drop
constexpr double kStaleS = 0.25;     // a press whose map wasn't asked this long is over (its release was never seen)
constexpr double kRepressS = 0.05;   // key shown as up this long when the hold time is reached, then down again

using GetPlayer_t = void*(__fastcall*)(void*);
using InputContext_t = int(__fastcall*)();

SafetyHookInline g_recoilHook, g_cmdHook;
SafetyHookMid g_scatterHook, g_shotSpreadHook, g_reticleHook, g_dropHook;
uintptr_t g_scatterSkip = 0, g_shotSpreadSkip = 0, g_dropSkip = 0;
GetPlayer_t g_getPlayer = nullptr;
InputContext_t g_inputContext = nullptr;

std::atomic<bool> g_forceGame{false}, g_tryJump{false};
std::atomic<unsigned> g_forceJumps{0};
std::atomic<int> g_circle{70};
std::atomic<bool> g_logRecoil{false}, g_logScatter{false};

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

// ---- Aim circle: xmm8 = the reticle scale going to the HUD
void OnReticleScale(safetyhook::Context& ctx) {
    if (GameMode() || !GunHeld()) return;
    ctx.xmm8.f32[0] = static_cast<float>(g_circle.load(std::memory_order_relaxed)) / 100.0f;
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
};
Press g_press;
double g_blockUntil = 0;  // timing::Seconds until which new interact presses are held back (after a drop)
bool g_jumpDown = false;

bool GateContext(void* map, int inputContext, bool down) {
    double now = timing::Seconds();
    if (!down) {
        if (map == g_press.map) {
            if (g_press.cancelled && !g_press.drop) {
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
            logger::Info("Gun: interact key pressed with a gun (context {}): passed on", g_stats.pressContext);
        }
    }
    if (map != g_press.map) return true;
    g_press.seen = now;
    if (g_press.blocked || g_press.dropped) return false;
    if (g_press.drop && inputContext != kGunInputContext) {  // the gun is down: hold back the rest of the press
        g_press.dropped = true;
        return false;
    }
    if (g_press.cancelled && !g_press.allow && inputContext == kGunInputContext &&
        (now - g_press.t0) * 1000.0 >= HoldMs()) {
        g_press.allow = true;
        g_press.upUntil = now + kRepressS;
        ++g_stats.holdsPassed;
        logger::Info("Gun: interact key held {:.2f} s: dropping the gun", now - g_press.t0);
    }
    return now >= g_press.upUntil;
}

// The move state's own interact transition after the context manager did nothing (rbx = move state): with a gun in
// hand it drops the gun. Cancelled for a keyboard / mouse press shorter than the hold time.
void OnInteractDrop(safetyhook::Context& ctx) {
    if (GameMode() || HoldMs() <= 0 || !g_press.map || !g_press.gun || g_press.blocked) return;
    if (!GunHeld() || !gamestate::InGameplay()) return;
    if (g_press.allow) {
        g_press.drop = true;
        return;
    }
    if (!g_press.cancelled) {
        g_press.cancelled = true;
        g_stats.pressGated = true;
        logger::Info("Gun: nothing to interact with: drop held back (hold {} ms to drop the gun)", HoldMs());
    }
    ctx.rcx = 0;  // the handler answers "not handled"
    ctx.rip = g_dropSkip;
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
int ContextType() { return ReadContextType(); }
void* Player() { return CallGetPlayer(); }
int HoldMs() { return fixes::gun::HoldMs(); }
}  // namespace test

void Reload() {
    int hold = std::clamp(config::GetInt(kSection, L"DropHoldMs", 500), 0, kMaxHoldMs);
    int circle = std::clamp(config::GetInt(kSection, L"AimCircleScale", 45), kMinCircle, kMaxCircle);
    bool changed = hold != g_holdMs.exchange(hold) || circle != g_circle.exchange(circle);
    int circle = std::clamp(config::GetInt(kSection, L"AimCircleScale", 70), kMinCircle, kMaxCircle);
    bool changed = circle != g_circle.exchange(circle);
    static bool first = true;
    if (changed || first) logger::Info("Gun: aim circle {}%, hold to drop {} ms", circle, kHoldMs);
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
    if (uintptr_t a = memory::Resolve(patches::kGunShotSpread); a && g_inputContext) {
        g_shotSpreadSkip = a + patches::kGunShotSpread.skipOffset;
        g_shotSpreadHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnShotSpread);
    }
    if (uintptr_t a = memory::Resolve(patches::kGunReticleScale); a && g_inputContext)
        g_reticleHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnReticleScale);
    if (uintptr_t a = memory::Resolve(patches::kGunInteractDrop); a && g_inputContext) {
        g_dropSkip = a + patches::kGunInteractDrop.skipOffset;
        g_dropHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnInteractDrop);
    }
    if (uintptr_t a = memory::Resolve(patches::kInputCommandDown)) {
        g_cmdHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&CommandDownDetour));
        g_stats.hooked[2] = static_cast<bool>(g_cmdHook);
    }
    logger::Info("Gun: hooks: recoil {}, movement spread {}, shot spread {}, aim circle {}, interact key {}, drop {}",
                 g_stats.hooked[0] ? "ok" : "MISSING", g_stats.hooked[1] ? "ok" : "MISSING",
                 g_shotSpreadHook ? "ok" : "MISSING", g_reticleHook ? "ok" : "MISSING",
                 g_stats.hooked[2] ? "ok" : "MISSING", g_dropHook ? "ok" : "MISSING (drops at once)");
}
}  // namespace fixes::gun
