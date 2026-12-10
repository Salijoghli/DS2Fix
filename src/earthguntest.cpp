// Pickup gun (Earth) probe (see earthguntest.h).

#include "earthguntest.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "fixes/camera.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace earthguntest {
namespace {
namespace gt = fixes::gun::test;
namespace cam = fixes::camera;

// GameplayCommandId (table at 0x1402685F8; controls.dcon lists them in this order).
constexpr int kCmdForward = 0, kCmdJump = 4, kCmdContext = 5, kCmdGunAim = 0x13, kCmdFire = 0x20, kCmdCharge = 0x21;
constexpr int kGunContext = 6;  // input context while a gun is held
// ProjectileWeapon fields.
constexpr int kShotsInRow = 0x518, kCooldown = 0x520, kFireDesc = 0x548, kReticle = 0x554, kFlags = 0x558,
              kSpread = 0x580, kHeat = 0x590, kOverheatTimer = 0x594;
constexpr uint32_t kOverheated = 0x40;
constexpr float kWalkSpeed = 30.0f, kStandSpeed = 5.0f;  // units / s

enum class Step { WaitGameplay, WaitGun, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_timeout = 1800, g_start = 0;
bool g_game = false, g_auto = false;

template <class T>
T Rd(uintptr_t p, T fallback) {
    if (!p) return fallback;
    __try {
        return *reinterpret_cast<const T*>(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}

using GetPos_t = const float*(__fastcall*)(void*, float*);
bool PlayerPos(float out[3]) {
    void* p = gt::Player();
    if (!p) return false;
    __try {
        float buf[4] = {};
        const float* r = (*reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(p) + 0x70))(p, buf);
        if (!r) return false;
        for (int i = 0; i < 3; ++i) out[i] = r[i];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The player's move state (character +0x3B0), its desc (+0x10) and the desc's flags (+0xD0, bit 0 = InAir; only
// meaningful for a CharacterMoveState).
struct Move {
    uintptr_t state = 0, desc = 0;
    uint16_t flags = 0;
};
Move PlayerMove() {
    Move m;
    auto p = reinterpret_cast<uintptr_t>(gt::Player());
    m.state = Rd<uintptr_t>(p ? p + 0x3B0 : 0, 0);
    m.desc = Rd<uintptr_t>(m.state ? m.state + 0x10 : 0, 0);
    m.flags = Rd<uint16_t>(m.desc ? m.desc + 0xD0 : 0, 0);
    return m;
}

// ---- samples, standing vs walking
struct Range {
    unsigned n = 0;
    float lo = 0, hi = 0;
    double sum = 0;
    void Add(float v) {
        if (!std::isfinite(v)) return;
        if (n++ == 0) lo = hi = v;
        lo = std::min(lo, v);
        hi = std::max(hi, v);
        sum += v;
    }
    std::string Text() const {
        return n ? std::format("{:.2f}..{:.2f} (avg {:.2f})", lo, hi, sum / n) : std::string("-");
    }
};
struct Pose {
    double seconds = 0;
    Range zoom, fov, side, up, rendered, reticle, spread;
};
Pose g_stand, g_walk, g_standFire, g_walkFire;  // not firing / firing (a shot in the last 1.2 s)

std::string PoseText(const Pose& p) {
    return std::format("{:.1f} s: aim camera distance {}, FOV {}, side {}, up {}; rendered FOV {}; reticle scale {}, "
                       "spread {}",
                       p.seconds, p.zoom.Text(), p.fov.Text(), p.side.Text(), p.up.Text(), p.rendered.Text(),
                       p.reticle.Text(), p.spread.Text());
}

// ---- gun state
uintptr_t g_weapon = 0, g_fireDesc = 0;
unsigned g_lastUpdates = 0, g_lastAimSteps = 0;
double g_lastSeen = -1;  // last time the gun counted as held
bool g_held = false;
float g_lastPos[3] = {};
bool g_havePos = false;
double g_lastSample = 0, g_lastReport = 0;

// shots
int g_lastShots = 0;
float g_lastCooldown = 0;
unsigned g_shots = 0;
double g_lastShotT = -10;
bool g_overheated = false;
double g_overheatT0 = 0;
unsigned g_overheats = 0;
float g_heatMax = 0;

// Recoil kicks, from the kick start (the weapon's animation event; it comes a frame or more before the shot shows in
// the weapon's counters): how far the aim camera's own pitch / yaw (where the kick goes) and the rendered view pitch
// moved in the next 0.6 s, against the last values before the kick.
struct ViewHist {
    double t = 0;
    float aimPitch = 0, aimYaw = 0, view = 0;
};
ViewHist g_hist[16];
unsigned g_histN = 0;
struct Kick {
    bool active = false;
    double t0 = 0;
    ViewHist base;
    float aimPitch = 0, aimYaw = 0, view = 0;  // peak signed change
    float height = 0;
    const char* key = "";
} g_kick;
unsigned g_lastRecoil = 0, g_kicks = 0;
Range g_kickAim, g_kickView, g_kickAimCharged, g_kickViewCharged;
void Peak(float& peak, float d) {
    if (std::fabs(d) > std::fabs(peak)) peak = d;
}

// jump / interact
unsigned g_lastJumps = 0, g_lastPresses = 0, g_lastTaps = 0, g_lastHolds = 0;
struct Watch {
    bool active = false;
    double t0 = 0, window = 0.6;
    Move before;
    bool inAir = false, changed = false;
    int ctx0 = -1;
    bool gated = false;
    bool used = false;  // the game used the press (chest, item, lever, ...) instead of the drop
    const char* what = "";  // the script step that pressed the key ("" = a player press)
    float z0 = NAN, zMax = NAN;  // Death's height at the press and the highest in the window (jump)
} g_jump, g_press;
unsigned g_jumpsAir = 0, g_jumpsIgnored = 0, g_drops = 0, g_pressesKept = 0;
// The hold to drop check: tap -> kept, hold -> dropped, re-pick -> back in hand. 0 = not run, 1 = ok, -1 = failed.
int g_tapKept = 0, g_holdDropped = 0, g_repicked = 0;
// "chest": the first tap, next to a chest: the game uses it (the chest opens) and the gun stays in hand.
int g_chestTap = 0;
bool g_chest = false;
const char* g_lastInteract = "";  // the auto step that last pressed interact

void Finish(const char* verdict, const std::string& why) {
    gt::ForceGame(false);
    gt::TryForceJump(false);
    logger::Info("EarthGunTest: standing, not firing {}", PoseText(g_stand));
    logger::Info("EarthGunTest: walking, not firing  {}", PoseText(g_walk));
    logger::Info("EarthGunTest: standing, firing     {}", PoseText(g_standFire));
    logger::Info("EarthGunTest: walking, firing      {}", PoseText(g_walkFire));
    logger::Info("EarthGunTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

std::string Summary() {
    auto steady = [](const Range& a, const Range& b, float tol) {
        return a.n && b.n && std::fabs(a.hi - b.lo) <= tol && std::fabs(b.hi - a.lo) <= tol;
    };
    gt::Stats s = gt::Get();
    std::string cam = !g_stand.zoom.n || !g_walk.zoom.n
                          ? "camera: not sampled standing and walking"
                          : std::format("camera while walking: distance {} FOV {} (rendered FOV {})",
                                        steady(g_stand.zoom, g_walk.zoom, 0.5f) ? "same" : "CHANGES",
                                        steady(g_stand.fov, g_walk.fov, 0.2f) ? "same" : "CHANGES",
                                        steady(g_stand.rendered, g_walk.rendered, 0.2f) ? "same" : "CHANGES");
    auto pair = [](const char* what, const Pose& walk, const Pose& stand) {
        return walk.reticle.n && stand.reticle.n
                   ? std::format("{}: reticle walking {:.2f} (avg {:.2f}) vs standing {:.2f} (avg {:.2f}), spread "
                                 "walking avg {:.2f} vs standing avg {:.2f}",
                                 what, walk.reticle.hi, walk.reticle.sum / walk.reticle.n, stand.reticle.hi,
                                 stand.reticle.sum / stand.reticle.n, walk.spread.sum / walk.spread.n,
                                 stand.spread.sum / stand.spread.n)
                   : std::format("{}: not sampled walking and standing", what);
    };
    auto check = [](int v) { return v > 0 ? "ok" : v < 0 ? "FAILED" : "not run"; };
    return std::format("mode {}; {} shots, max heat {:.2f}, {} overheat(s); recoil kicks {} ({} removed); kick (normal "
                       "fire) aim camera pitch {}, rendered pitch {}; kick (charged shot) aim camera pitch {}, rendered "
                       "pitch {}; {}; {}; {}; jumps {} ({} left the ground, {} ignored); interact presses {} (held back "
                       "{}, used by the game {}, passed after the hold {}, gun dropped {} time(s), kept {}); hold to drop "
                       "(hold {} ms): tap keeps the gun {}, hold drops it {}, picked up again {}, tap at a chest opens "
                       "it {}",
                       g_game ? "game" : "DS2Fix", g_shots, g_heatMax, g_overheats, s.recoilStarts, s.recoilSkipped,
                       g_kickAim.Text(), g_kickView.Text(), g_kickAimCharged.Text(), g_kickViewCharged.Text(), cam,
                       pair("not firing", g_walk, g_stand), pair("firing", g_walkFire, g_standFire),
                       g_jumpsAir + g_jumpsIgnored, g_jumpsAir, g_jumpsIgnored, s.presses, s.tapsHeld, s.pressesUsed,
                       s.holdsPassed, g_drops, g_pressesKept, gt::HoldMs(), check(g_tapKept), check(g_holdDropped),
                       check(g_repicked), check(g_chestTap));
}

void LogGun(uintptr_t weapon, uintptr_t desc) {
    std::string cls = fixes::itemhelp::ItemClassName(reinterpret_cast<void*>(weapon));
    logger::Info("EarthGunTest: gun held: {} (object {:#x}, desc {:#x}); UseAmmo {}, MaxAmmo {}, ForceTargetCamera {}, "
                 "UseMovementScatter {}, MinMoveSpeed {:.1f}, MoveSpeedExponent {:.2f}, MovementInitSpread {:.2f}..{:.2f}, "
                 "MovementSpread {:.2f}..{:.2f}, MovementPenaltyPcnt {:.2f}, Reticule shrink {:.2f} s / exponent {:.2f} / "
                 "max size {:.2f} / growth {:.2f} s",
                 cls.empty() ? std::string("(class name not readable)") : cls, weapon, desc, Rd<uint8_t>(desc + 0x424, 0),
                 Rd<int>(desc + 0x428, -1), Rd<uint8_t>(desc + 0x43C, 0), Rd<uint8_t>(desc + 0x4D0, 0),
                 Rd<float>(desc + 0x4D4, NAN), Rd<float>(desc + 0x4D8, NAN), Rd<float>(desc + 0x4E0, NAN),
                 Rd<float>(desc + 0x4E4, NAN), Rd<float>(desc + 0x4E8, NAN), Rd<float>(desc + 0x4EC, NAN),
                 Rd<float>(desc + 0x4F0, NAN), Rd<float>(desc + 0x4C0, NAN), Rd<float>(desc + 0x4C4, NAN),
                 Rd<float>(desc + 0x4C8, NAN), Rd<float>(desc + 0x4CC, NAN));
}

void LogFireDesc(uintptr_t f) {
    logger::Info("EarthGunTest: fire description {:#x}: Cooldown {:.2f} s (auto x{:.2f}), ChargeDuration {:.2f}, "
                 "FireWhenReleased {}, RecoilUp {}, RecoilHeight {:.1f}..{:.1f}, RecoilLeftRight {:.1f}..{:.1f}, "
                 "RecoilVDecayRate {:.2f}, OverheatIncrement {:.3f}, OverheatMultiplier {:.3f}, OverheatDuration "
                 "{:.2f} s, OverheatCoolSpeed {:.2f}/s",
                 f, Rd<float>(f + 0x2C, NAN), Rd<float>(f + 0x30, NAN), Rd<float>(f + 0x34, NAN),
                 Rd<uint8_t>(f + 0x38, 0), Rd<int>(f + 0x60, -1), Rd<float>(f + 0x64, NAN), Rd<float>(f + 0x68, NAN),
                 Rd<float>(f + 0x6C, NAN), Rd<float>(f + 0x70, NAN), Rd<float>(f + 0x7C, NAN),
                 Rd<float>(f + 0x8C, NAN), Rd<float>(f + 0x90, NAN), Rd<float>(f + 0x94, NAN),
                 Rd<float>(f + 0x98, NAN));
}

// ---- auto driver (input::Send, like a player)
bool IsMouseVk(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2; }

void SendVk(int vk, bool up) {
    if (!vk) return;
    INPUT in{};
    if (IsMouseVk(vk)) {
        in.type = INPUT_MOUSE;
        switch (vk) {
            case VK_LBUTTON: in.mi.dwFlags = up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN; break;
            case VK_RBUTTON: in.mi.dwFlags = up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN; break;
            case VK_MBUTTON: in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN; break;
            default:
                in.mi.dwFlags = up ? MOUSEEVENTF_XUP : MOUSEEVENTF_XDOWN;
                in.mi.mouseData = vk == VK_XBUTTON1 ? XBUTTON1 : XBUTTON2;
        }
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}

struct Keys {
    int aim = 0, fire = 0, charge = 0, forward = 0, jump = 0, interact = 0;
} g_keys;
bool g_down[6] = {};  // the script's keys held now, in Keys order
int KeyIndex(int Keys::*k) {
    int Keys::*all[] = {&Keys::aim, &Keys::fire, &Keys::charge, &Keys::forward, &Keys::jump, &Keys::interact};
    for (int i = 0; i < 6; ++i)
        if (all[i] == k) return i;
    return 0;
}
// One script step: at `t` (s after the gun was first held) press (down) or release a key. `cond`: only when the gun
// is (1) / is not (-1) in hand at that moment; a skipped press also skips the next release of that key.
struct Action {
    double t;
    int Keys::*key;
    bool down;
    const char* what;
    int cond = 0;
};
std::vector<Action> g_script;
size_t g_next = 0;
double g_autoT0 = 0;
bool g_skipUp[6] = {};
double g_holdT = 0.6;  // how long the script holds interact to drop the gun
struct Expect {
    bool active = false;
    double t = 0;
    bool held = false;
    int* result = nullptr;
    const char* what = "";
} g_expect;  // the gun in hand (or not) at `t`

void BuildScript() {
    g_keys.aim = fixes::keybinds::ContextInput(kCmdGunAim, kGunContext);
    g_keys.fire = fixes::keybinds::ContextInput(kCmdFire, kGunContext);
    g_keys.charge = fixes::keybinds::ContextInput(kCmdCharge, kGunContext);
    g_keys.forward = fixes::keybinds::GameplayInput(kCmdForward);
    g_keys.jump = fixes::keybinds::GameplayInput(kCmdJump);
    g_keys.interact = fixes::keybinds::GameplayInput(kCmdContext);
    logger::Info("EarthGunTest: auto keys (VK): aim {:#x}, fire {:#x}, charged shot {:#x}, forward {:#x}, jump {:#x}, "
                 "interact {:#x}",
                 g_keys.aim, g_keys.fire, g_keys.charge, g_keys.forward, g_keys.jump, g_keys.interact);
    // The hold to drop as it applies now (any slider value; 0 in game mode): hold 0.3 s past it, at least 0.6 s.
    g_holdT = std::max(0.6, gt::HoldMs() / 1000.0 + 0.3);
    double off = 0;  // later steps start this much later ("chest": time for the chest to open)
    auto at = [&](double t, int Keys::*k, bool down, const char* w, int cond = 0) {
        g_script.push_back({t + off, k, down, w, cond});
    };
    // "chest": Death stands next to a closed chest with the gun: a tap opens it (the game drops the gun there).
    if (g_chest) {
        at(0.5, &Keys::interact, true, "interact tap near a chest");
        at(0.6, &Keys::interact, false, nullptr);
        off = 4.0;
    }
    // Walk without firing first (the reticle / spread from movement alone), then stand.
    at(1.0, &Keys::forward, true, "walk (not firing)");
    at(3.0, &Keys::forward, false, "stop");
    at(4.0, &Keys::aim, true, "aim");
    at(5.5, &Keys::forward, true, "walk (aim held)");
    at(8.0, &Keys::forward, false, "stop");
    for (int i = 0; i < 6; ++i) {
        at(9.0 + i * 0.3, &Keys::fire, true, "fire tap");
        at(9.08 + i * 0.3, &Keys::fire, false, nullptr);
    }
    at(11.5, &Keys::fire, true, "fire held");
    at(13.0, &Keys::forward, true, "walk (fire held)");
    at(15.0, &Keys::forward, false, "stop");
    at(16.5, &Keys::fire, false, "fire released");
    for (int i = 0; i < 2; ++i) {
        at(18.0 + i * 2.5, &Keys::charge, true, "charged shot");
        at(19.5 + i * 2.5, &Keys::charge, false, nullptr);
    }
    at(23.5, &Keys::aim, false, "aim released");
    at(24.5, &Keys::jump, true, "jump");
    at(24.6, &Keys::jump, false, nullptr);
    // Candidate for jumping with the gun (test only): the jump press calls the player's forceJump.
    at(25.0, &Keys::jump, true, "jump (forceJump test)");
    at(25.1, &Keys::jump, false, nullptr);
    // Hold to drop: a tap keeps the gun (DS2Fix; the game drops it when there is nothing to interact with), a hold
    // drops it, a tap next to the dropped gun picks it up again.
    at(26.0, &Keys::interact, true, "interact tap");
    at(26.1, &Keys::interact, false, nullptr);
    at(28.0, &Keys::interact, true, "interact tap to pick the gun up again (the tap dropped it)", -1);
    at(28.1, &Keys::interact, false, nullptr);
    double h = 30.0;
    at(h, &Keys::interact, true, "interact hold");
    at(h + g_holdT, &Keys::interact, false, "interact released");
    at(h + g_holdT + 2.0, &Keys::interact, true, "interact tap to pick the gun up again", -1);
    at(h + g_holdT + 2.1, &Keys::interact, false, nullptr);
    at(h + g_holdT + 4.5, &Keys::forward, false, nullptr);  // end: time for the pickup check
    g_next = 0;
}

void RunScript(double now) {
    while (g_next < g_script.size() && now - g_autoT0 >= g_script[g_next].t) {
        const Action& a = g_script[g_next++];
        int k = KeyIndex(a.key);
        if (!a.down && g_skipUp[k]) {
            g_skipUp[k] = false;
            continue;
        }
        if (a.down && a.cond && (a.cond > 0) != g_held) {
            g_skipUp[k] = true;
            continue;
        }
        if (a.what) logger::Info("EarthGunTest: auto: {} (t {:.1f} s)", a.what, now - g_autoT0);
        if (a.key == &Keys::jump && a.down) gt::TryForceJump(a.what && std::strstr(a.what, "forceJump"));
        if (a.key == &Keys::interact && a.down) {
            g_lastInteract = a.what;
            if (a.cond < 0) g_expect = {true, now + 1.8, true, &g_repicked, "1.8 s after the tap next to the dropped gun"};
        }
        g_down[k] = a.down;
        SendVk(g_keys.*a.key, !a.down);
    }
}

void ReleaseAll() {
    for (int Keys::*k : {&Keys::aim, &Keys::fire, &Keys::charge, &Keys::forward, &Keys::jump, &Keys::interact}) {
        SendVk(g_keys.*k, true);
        g_down[KeyIndex(k)] = false;
    }
}

// ---- per frame while the gun is held (and its update ran this frame)
double g_lastWalkLog = 0;
void Sample(double now, uintptr_t weapon) {
    float dt = static_cast<float>(now - g_lastSample);
    g_lastSample = now;
    float pos[3];
    float speed = -1;
    if (PlayerPos(pos)) {
        if (g_havePos && dt > 0) speed = std::hypot(pos[0] - g_lastPos[0], pos[1] - g_lastPos[1]) / dt;
        std::copy(pos, pos + 3, g_lastPos);
        g_havePos = true;
    }
    cam::AimSample a = cam::Aim();
    float reticle = Rd<float>(weapon + kReticle, NAN), spread = Rd<float>(weapon + kSpread, NAN);
    float heat = Rd<float>(weapon + kHeat, 0);
    bool firing = now - g_lastShotT < 1.2;
    bool walking = speed >= kWalkSpeed, standing = speed >= 0 && speed <= kStandSpeed;
    Pose* pose = walking ? (firing ? &g_walkFire : &g_walk) : standing ? (firing ? &g_standFire : &g_stand) : nullptr;
    if (pose && a.steps != g_lastAimSteps) {
        pose->seconds += dt;
        pose->zoom.Add(a.zoom);
        pose->fov.Add(a.fov);
        pose->side.Add(a.side);
        pose->up.Add(a.up);
        pose->rendered.Add(fixes::fov::RenderedFov());
        pose->reticle.Add(reticle);
        pose->spread.Add(spread);
    }
    g_lastAimSteps = a.steps;
    if (walking && now - g_lastWalkLog >= 0.25) {  // continuous while walking
        g_lastWalkLog = now;
        logger::Info("EarthGunTest:   walking{}: speed {:.0f}, reticle {:.2f}, spread {:.2f}, heat {:.2f}",
                     firing ? " + firing" : "", speed, reticle, spread, heat);
    }
    if (now - g_lastReport >= 5.0) {
        g_lastReport = now;
        logger::Info("EarthGunTest: t {:.0f} s: speed {:.0f}, aim camera distance {:.1f} FOV {:.1f} side {:.1f} up "
                     "{:.1f} yaw {:.3f} pitch {:.3f}, rendered FOV {:.1f}, reticle {:.2f}, spread {:.2f}, heat {:.2f}",
                     now - g_start, speed, a.zoom, a.fov, a.side, a.up, a.yaw, a.pitch, fixes::fov::RenderedFov(),
                     reticle, spread, heat);
    }

    // fire description in use
    uintptr_t fire = Rd<uintptr_t>(weapon + kFireDesc, 0);
    if (fire > 0x100000 && fire != g_fireDesc) {
        g_fireDesc = fire;
        LogFireDesc(fire);
    }

    // shots: the shots-in-a-row counter goes up, or the cooldown is set again
    int shots = Rd<int>(weapon + kShotsInRow, 0);
    float cooldown = Rd<float>(weapon + kCooldown, 0);
    g_heatMax = std::max(g_heatMax, heat);
    bool shot = shots > g_lastShots || cooldown > g_lastCooldown + 0.01f;
    g_lastShots = shots;
    g_lastCooldown = cooldown;
    if (shot) {
        ++g_shots;
        g_lastShotT = now;
        if (g_shots <= 20 || g_shots % 10 == 0)
            logger::Info("EarthGunTest: shot {}: heat {:.3f}, shots in a row {}, cooldown {:.2f} s", g_shots, heat,
                         shots, cooldown);
    }

    // recoil kicks
    float yaw = 0, view = 0;
    cam::GameView(yaw, view);
    gt::Stats s = gt::Get();
    if (g_kick.active) {
        Peak(g_kick.aimPitch, a.pitch - g_kick.base.aimPitch);
        Peak(g_kick.aimYaw, a.yaw - g_kick.base.aimYaw);
        Peak(g_kick.view, view - g_kick.base.view);
        if (now - g_kick.t0 >= 0.6) {
            g_kick.active = false;
            bool charged = std::strcmp(g_kick.key, "charged shot") == 0;
            (charged ? g_kickAimCharged : g_kickAim).Add(std::fabs(g_kick.aimPitch));
            (charged ? g_kickViewCharged : g_kickView).Add(std::fabs(g_kick.view));
            if (g_kicks <= 20 || g_kicks % 10 == 0)
                logger::Info("EarthGunTest:   kick {} ({}): picked height {:.1f} (0 = removed); in 0.6 s the aim camera "
                             "pitch moved {:+.3f} (from {:.3f}), yaw {:+.3f}; rendered view pitch {:+.2f} deg",
                             g_kicks, g_kick.key, g_kick.height, g_kick.aimPitch, g_kick.base.aimPitch, g_kick.aimYaw,
                             g_kick.view);
        }
    }
    if (s.recoilStarts != g_lastRecoil) {
        g_lastRecoil = s.recoilStarts;
        ++g_kicks;
        if (!g_kick.active) {
            // Baseline: the oldest view of the last 0.15 s from before the kick started (it can reach the camera
            // before the probe sees it).
            ViewHist base{now, a.pitch, a.yaw, view};
            for (unsigned i = 0; i < std::min<unsigned>(g_histN, 16); ++i) {
                const ViewHist& h = g_hist[(g_histN - 1 - i) % 16];
                if (now - h.t > 0.15) break;
                base = h;
            }
            const char* key = g_down[KeyIndex(&Keys::charge)] ? "charged shot"
                              : g_down[KeyIndex(&Keys::fire)] ? "fire key"
                              : g_down[KeyIndex(&Keys::aim)]  ? "aim key"
                                                              : "player";
            g_kick = {true, now, base, 0, 0, 0, s.lastRecoilUp, key};
            Peak(g_kick.aimPitch, a.pitch - base.aimPitch);
            Peak(g_kick.aimYaw, a.yaw - base.aimYaw);
            Peak(g_kick.view, view - base.view);
        }
    }
    g_hist[g_histN++ % 16] = {now, a.pitch, a.yaw, view};

    bool over = (Rd<uint32_t>(weapon + kFlags, 0) & kOverheated) != 0;
    if (over && !g_overheated) {
        ++g_overheats;
        g_overheatT0 = now;
        logger::Info("EarthGunTest: OVERHEATED after shot {} (heat {:.2f}, lock {:.2f} s)", g_shots, heat,
                     Rd<float>(weapon + kOverheatTimer, NAN));
    } else if (!over && g_overheated) {
        logger::Info("EarthGunTest: overheat over after {:.2f} s", now - g_overheatT0);
    }
    g_overheated = over;
}

void WatchKeys(double now) {
    gt::Stats s = gt::Get();
    if (s.jumpPresses != g_lastJumps) {
        g_lastJumps = s.jumpPresses;
        g_jump = {true, now, 0.8, PlayerMove(), false, false, -1};
        float pos[3];
        if (PlayerPos(pos)) g_jump.z0 = g_jump.zMax = pos[2];
        logger::Info("EarthGunTest: jump key pressed holding the gun: move state {:#x} (desc {:#x}, flags {:#06x})",
                     g_jump.before.state, g_jump.before.desc, g_jump.before.flags);
    }
    if (g_jump.active) {
        Move m = PlayerMove();
        if (m.flags & 1) g_jump.inAir = true;
        if (m.desc != g_jump.before.desc) g_jump.changed = true;
        float pos[3];
        if (PlayerPos(pos) && !(pos[2] <= g_jump.zMax)) g_jump.zMax = pos[2];
        if (now - g_jump.t0 >= g_jump.window) {
            g_jump.active = false;
            (g_jump.inAir ? g_jumpsAir : g_jumpsIgnored)++;
            logger::Info("EarthGunTest: jump: {} (move state {}; now {:#x}); height +{:.1f}; forceJump calls {}; "
                         "gun in hand {}",
                         g_jump.inAir ? "Death left the ground" : "IGNORED: Death stayed on the ground",
                         g_jump.changed ? "changed" : "unchanged", m.desc, g_jump.zMax - g_jump.z0, gt::ForceJumps(),
                         gt::InputContextNow() == 6 ? "yes" : "NO");
        }
    }
    if (s.presses != g_lastPresses) {
        g_lastPresses = s.presses;
        // Every press goes to the game; a drop waits for the hold time: watch until then plus the drop.
        double window = gt::HoldMs() / 1000.0 + 1.2;
        g_press = {true, now, window, {}, false, false, s.pressContext, s.pressGated, false, g_lastInteract};
        g_lastInteract = "";
        int c = s.pressContext;
        const char* name = c == 0 ? " (none)" : c == 7 ? " (pick up item)" : c == 12 ? " (NPC)" : c == 15 ? " (pick up gun)" : "";
        std::string how = std::format("passed at once (a drop waits for {} ms of hold)", gt::HoldMs());
        logger::Info("EarthGunTest: interact key pressed holding the gun{}{}: active context {}{}; {}",
                     *g_press.what ? " by " : "", g_press.what, c, name, how);
    }
    if (s.tapsHeld != g_lastTaps) {
        g_lastTaps = s.tapsHeld;
        logger::Info("EarthGunTest: interact tap held back by the hold to drop");
    }
    if (s.holdsPassed != g_lastHolds) {
        g_lastHolds = s.holdsPassed;
        logger::Info("EarthGunTest: interact hold passed on after the hold time");
    }
    if (g_press.active && s.pressUsed && !g_press.used) {
        g_press.used = true;
        logger::Info("EarthGunTest: the game used the interact press (context {}): the drop was not run", s.pressContext);
    }
    if (g_press.active && now - g_press.t0 >= g_press.window) {
        g_press.active = false;
        int ctx = gt::ContextType();
        bool dropped = !g_held || ctx == 15;
        (dropped ? g_drops : g_pressesKept)++;
        const char* what = g_press.what;
        int* result = std::strcmp(what, "interact tap") == 0    ? &g_tapKept
                      : std::strcmp(what, "interact hold") == 0 ? &g_holdDropped
                                                                : nullptr;
        bool chest = std::strcmp(what, "interact tap near a chest") == 0;
        if (chest) result = &g_chestTap;
        if (result && g_game && result != &g_holdDropped) result = nullptr;  // the game drops on a tap
        bool want = result == &g_holdDropped;                                // a hold drops, a tap keeps
        if (result) *result = dropped == want && (!chest || g_press.used) ? 1 : -1;
        if (chest && !g_press.used)
            logger::Info("EarthGunTest: tap at the chest: the game did NOT use the press (chest not opened) FAILED");
        logger::Info("EarthGunTest: {:.1f} s after the interact press{}{}{}: context {} -> {}, {}gun {}{}",
                     g_press.window, *what ? " (" : "", what, *what ? ")" : "", g_press.ctx0, ctx,
                     g_press.used ? "used by the game, " : "", dropped ? "DROPPED" : "kept",
                     !result ? "" : *result > 0 ? " (as expected)" : " (NOT as expected)");
    }
    if (g_expect.active && now >= g_expect.t) {
        g_expect.active = false;
        *g_expect.result = g_held == g_expect.held ? 1 : -1;
        logger::Info("EarthGunTest: {}: gun {}", g_expect.what, g_held ? "back in hand" : "NOT in hand");
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay(), now, 30, 2.0 + g_delay)) return;
            g_start = now;
            g_step = Step::WaitGun;
            if (g_game) gt::ForceGame(true);
            logger::Info("EarthGunTest: in gameplay; waiting for a pickup gun in Death's hands ({} behaviour{}; "
                         "timeout {:.0f} s)",
                         g_game ? "game" : "DS2Fix", g_auto ? ", auto keys" : "", g_timeout);
            return;
        case Step::WaitGun:
        case Step::Run: {
            if (now - g_start > g_timeout) {
                if (g_auto) ReleaseAll();
                if (g_step == Step::WaitGun) return Finish("SKIP", "no pickup gun was held");
                return Finish("LOGGED", Summary() + " (timeout)");
            }
            gt::Stats s = gt::Get();
            unsigned steps = cam::Aim().steps;
            bool updating = s.weapon && s.updates != g_lastUpdates;
            g_lastUpdates = s.updates;
            bool aiming = steps != g_lastAimSteps;
            if (updating && aiming) g_lastSeen = now;
            bool held = g_lastSeen >= 0 && now - g_lastSeen < 0.5;
            if (held && !g_held) {
                auto weapon = reinterpret_cast<uintptr_t>(s.weapon);
                if (weapon != g_weapon) LogGun(weapon, reinterpret_cast<uintptr_t>(s.desc));
                g_weapon = weapon;
                logger::Info("EarthGunTest: gun in hand (t {:.1f} s)", now - g_start);
                if (g_step == Step::WaitGun) {
                    g_step = Step::Run;
                    g_lastSample = g_lastReport = g_autoT0 = now;
                    if (g_auto) BuildScript();
                }
            } else if (!held && g_held) {
                logger::Info("EarthGunTest: gun no longer in hand (t {:.1f} s)", now - g_start);
            }
            g_held = held;
            if (g_step != Step::Run) {
                g_lastAimSteps = steps;
                return;
            }
            WatchKeys(now);
            if (held && updating) Sample(now, g_weapon);
            else g_lastAimSteps = steps;
            if (g_auto) {
                RunScript(now);
                if (g_next >= g_script.size() && now - g_autoT0 > g_script.back().t + 1.5 && !g_jump.active &&
                    !g_press.active && !g_expect.active) {
                    ReleaseAll();
                    return Finish("LOGGED", Summary());
                }
            }
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_earthguntest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[160]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    if (const char* s = std::strstr(buf, "timeout=")) {
        double d = std::atof(s + 8);
        if (d >= 10 && d <= 7200) g_timeout = d;
    }
    auto word = [&](const char* w) {  // a word of its own, not part of another key
        size_t len = std::strlen(w);
        for (const char* s = buf; (s = std::strstr(s, w)) != nullptr; s += len) {
            bool start = s == buf || !std::isalnum(static_cast<unsigned char>(s[-1]));
            bool end = !std::isalnum(static_cast<unsigned char>(s[len]));
            if (start && end) return true;
        }
        return false;
    };
    g_game = word("game");
    g_auto = word("auto");
    g_chest = word("chest");
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("EarthGunTest: probe on ({} behaviour{}, delay {:.0f} s, timeout {:.0f} s)", g_game ? "game" : "DS2Fix",
                 g_auto ? ", auto keys" : "", g_delay, g_timeout);
}
}  // namespace earthguntest
