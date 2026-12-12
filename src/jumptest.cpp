// Jump camera hold test probe (see jumptest.h).
//
// What the player sees is measured: fixes::camera's recorder compares every rendered gameplay camera matrix while the
// camera is held with the camera as it was at take-off (height and pitch), next to what the game's own matrix did.
// Input is sent with input::Send like a real keyboard / mouse, from the frame tick on the game thread, so the game sees
// it through its normal raw input path.

#include "jumptest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "jumpcamlogic.h"
#include "log.h"
#include "menu/menu.h"
#include "timing.h"

namespace jumptest {
namespace {
namespace cam = fixes::camera;

// GameplayCommandId values (table at 0x1402685F8: GAMEPLAY_JUMP 4, GAMEPLAY_BLOCK 6 (evade / roll),
// GAMEPLAY_PRIMARY_ATTACK 0x12, GAMEPLAY_POWERATTACK 0x1B).
constexpr int kCmdJump = 0x04, kCmdEvade = 0x06, kCmdAttack = 0x12, kCmdPower = 0x1B;
constexpr double kPress = 0.08, kSettle = 1.2, kComboFrom = 0.2,
                 kComboGap = 0.25, kMinRound = 1.0, kQuiet = 0.6, kTimeout = 8.0;
constexpr int kComboPresses = 6;
constexpr float kMaxDz = 2.0f, kMaxDpitch = 0.5f;  // rendered camera change allowed while held (units, degrees)
constexpr float kMaxStepDz = 3.0f, kMaxStepDpitch = 1.0f;  // one-frame change allowed in the catch-up after landing
constexpr float kMinRise = 20.0f;                  // Death must rise this much for the round to count
constexpr float kBackDz = 0.5f, kBackDpitch = 0.05f;  // at the end: correction gone (camera back on the game's)

enum class Kind { Jump, JumpAttack, AirCombo, Slam, ComboJump, WeaponComboJump, Roll, AimPause };
constexpr Kind kKinds[] = {Kind::Jump,      Kind::JumpAttack,      Kind::AirCombo, Kind::Slam,
                           Kind::ComboJump, Kind::WeaponComboJump, Kind::Roll,     Kind::AimPause};
constexpr int kKindCount = 8;
const char* KindName(Kind k) {
    switch (k) {
        case Kind::Jump: return "Space jump";
        case Kind::JumpAttack: return "Space jump attack";
        case Kind::AirCombo: return "weapon air combo";
        case Kind::Slam: return "slam";
        case Kind::ComboJump: return "primary, primary, jump";
        case Kind::WeaponComboJump: return "secondary, secondary, jump";
        case Kind::Roll: return "two rolls";
        case Kind::AimPause: return "aim, pause, resume";
    }
    return "?";
}
// A ground combo that ends in a jump: the jump finisher (flip kick / launch) must be held still to the landing.
bool IsComboJump(Kind k) { return k == Kind::ComboJump || k == Kind::WeaponComboJump; }

// Scripted presses of a round (all but the air combo): seconds after the round's start, which key.
enum class Key { Jump, Attack, Weapon, Evade };
struct Press {
    double at;
    Key key;
};
constexpr Press kJumpPresses[] = {{0.0, Key::Jump}};
constexpr Press kJumpAttackPresses[] = {{0.0, Key::Jump}, {0.25, Key::Attack}};
// Slam: a heavy secondary weapon slams on the first press ("Heavy - Air Slam"); a light melee one needs its air
// combo's fourth hit ("Melee - Air Combo 4 - Fall"), so the secondary attack is pressed four times.
constexpr Press kSlamPresses[] = {{0.0, Key::Jump}, {0.3, Key::Weapon}, {0.55, Key::Weapon}, {0.8, Key::Weapon},
                                  {1.05, Key::Weapon}};
constexpr Press kComboJumpPresses[] = {{0.0, Key::Attack}, {0.35, Key::Attack}, {0.7, Key::Jump}};
constexpr Press kWeaponComboJumpPresses[] = {{0.0, Key::Weapon}, {0.45, Key::Weapon}, {0.9, Key::Jump}};
constexpr Press kRollPresses[] = {{0.0, Key::Evade}, {0.9, Key::Evade}};

int g_repeats = 1;
int g_jumpKey = 0, g_attackKey = 0, g_weaponKey = 0, g_evadeKey = 0, g_aimKey = 0;
constexpr int kCmdAimMode = 0x17;  // GAMEPLAY_AIMMODE (held: aim the gear on foot)

// Aim + pause round: the rendered camera (position, yaw, pitch) aiming before the pause, twice while paused, after
// the resume; whether the game was paused in between.
struct AimPauseRun {
    bool aimHeld = false, escPaused = false, escResumed = false, wasPaused = false;
    int samples = 0;
    float pos[4][3] = {}, yaw[4] = {}, pitch[4] = {};
    bool have[4] = {};
} g_ap;
bool g_holdWas = true;

bool IsMouseVk(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2; }

// Same as horsetest's: one key or mouse button event through input::Send.
void SendVk(int vk, bool up) {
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

enum class Step { WaitGameplay, Settle, Run, Paused, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)
double g_t = 0;      // start of the current step
int g_round = 0, g_rounds = kKindCount;
int g_presses = 0;   // attack presses sent this round
bool g_jumped = false;  // the round's jump was pressed
double g_lastPress = 0, g_quietSince = -1;
double g_shotEvery = 0.2;  // flag file "shot=<s>": a SHOT line this often through each round (0 = none)
double g_nextShot = 0;
int g_shot = 0;
bool g_down = false;
int g_downKey = 0;
double g_downAt = 0;
int g_pass = 0, g_fail = 0, g_skip = 0;
std::string g_problems;

Kind KindOf(int round) { return kKinds[round % kKindCount]; }

void Release() {
    if (g_down) SendVk(g_downKey, true);
    g_down = false;
}

// Lets go of the aim key the aim + pause round holds (round dropped or the probe ending).
void ReleaseAim() {
    if (g_ap.aimHeld && g_aimKey) SendVk(g_aimKey, true);
    g_ap.aimHeld = false;
}

void Finish(const char* verdict, const std::string& why) {
    Release();
    ReleaseAim();
    cam::AerialRecord(false);
    cam::SetJumpHold(g_holdWas);
    logger::Info("JumpTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Tap(int vk, double now) {
    if (!vk) return;
    SendVk(vk, false);
    g_down = true;
    g_downKey = vk;
    g_downAt = g_lastPress = now;
}

void LogMoves(const cam::AerialStats& s) {
    for (int i = 0; i < s.moveCount; ++i) {
        const auto& m = s.moves[i];
        logger::Info("JumpTest:   move state {}: {} (flags {:#06x}{}{}, {} frames)", i + 1, m.name, m.flags,
                     (m.flags & 0x1) ? " InAir" : "", (m.flags & 0x800) ? " AirAttack" : "", m.frames);
    }
    if (s.movesDropped) logger::Info("JumpTest:   ... {} more frames in further move states", s.movesDropped);
}

// One round's verdict; counts it and collects the problem text.
void Judge(int round, const cam::AerialStats& s, bool timedOut) {
    Kind kind = KindOf(round);
    float rise = s.holdFrames ? s.holdFocusMax - s.holdFocus0 : s.focusMax - s.focus0;
    logger::Info("JumpTest: round {} ({}): {} camera updates, {} held ({} holds), {} held matrices, air attack {} "
                 "frames, slam {} frames; Death rose {:+.0f}",
                 round + 1, KindName(kind), s.frames, s.holdFrames, s.holds, s.heldMatrices, s.attackFrames,
                 s.slamFrames, rise);
    logger::Info("JumpTest:   while held: the game's camera moved {:.1f} up/down and {:.2f} deg pitch; the rendered "
                 "camera {:.2f} up/down, {:.3f} deg pitch (limits {:.0f} / {:.1f}), {:.0f} sideways; at the end the "
                 "correction is {:.2f} / {:.3f} deg{}",
                 s.gameDz, s.gameDpitch, s.outDz, s.outDpitch, kMaxDz, kMaxDpitch, s.outDxy, s.endDz, s.endDpitch,
                 s.easing ? " (still easing out)" : "");
    if (s.framedMatrices)
        logger::Info("JumpTest:   kept Death in the picture: {} held matrices turned toward him, up to {:.1f} deg",
                     s.framedMatrices, s.maxFrameTurn);
    if (s.landings)
        logger::Info("JumpTest:   0.5 s after landing: the rendered camera moved {:.2f} up/down, {:.3f} deg pitch "
                     "(catching up); the game's own {:.2f} / {:.3f} deg; largest one-frame step in the 1.5 s after "
                     "landing {:.2f} / {:.3f} deg (limits {:.0f} / {:.1f})",
                     s.landDz, s.landDpitch, s.landGameDz, s.landGameDpitch, s.landStepDz, s.landStepDpitch,
                     kMaxStepDz, kMaxStepDpitch);
    LogMoves(s);
    char buf[200];
    auto problem = [&](const char* what) {
        char line[320];
        std::snprintf(line, sizeof line, "; round %d (%s): %s", round + 1, KindName(kind), what);
        g_problems += line;
    };
    if (s.frames == 0) {
        ++g_skip;
        return problem("no platform camera updates (not on foot?)");
    }
    if (kind == Kind::AimPause) {  // the rendered view must not move while the game is paused
        if (!g_aimKey) {
            ++g_skip;
            return problem("no key bound to aim (GAMEPLAY_AIMMODE)");
        }
        if (g_ap.samples < 4 || !g_ap.have[0] || !g_ap.have[1] || !g_ap.have[2]) {
            ++g_skip;
            return problem("not all samples taken (no rendered gameplay camera?)");
        }
        if (!g_ap.wasPaused) {
            ++g_skip;
            return problem("Esc didn't pause the game");
        }
        auto diff = [&](int a, int b, float& dPos, float& dAng) {
            dPos = std::hypot(g_ap.pos[a][0] - g_ap.pos[b][0], g_ap.pos[a][1] - g_ap.pos[b][1],
                              g_ap.pos[a][2] - g_ap.pos[b][2]);
            dAng = std::max(std::fabs(std::remainder(g_ap.yaw[a] - g_ap.yaw[b], 360.0f)),
                            std::fabs(g_ap.pitch[a] - g_ap.pitch[b]));
        };
        float p1, a1, p2, a2, p3, a3;
        diff(1, 0, p1, a1);
        diff(2, 0, p2, a2);
        diff(3, 0, p3, a3);
        logger::Info("JumpTest:   aim view against before the pause: paused {:.2f} units / {:.3f} deg, still paused "
                     "{:.2f} / {:.3f} deg, after the resume {:.2f} / {:.3f} deg (limits 0.5 / 0.1 while paused)",
                     p1, a1, p2, a2, p3, a3);
        if (std::max(p1, p2) > 0.5f || std::max(a1, a2) > 0.1f) {
            std::snprintf(buf, sizeof buf, "the view moved behind the pause menu (%.1f units / %.2f deg)",
                          std::max(p1, p2), std::max(a1, a2));
            problem(buf);
            ++g_fail;
        } else {
            ++g_pass;
        }
        return;
    }
    if (kind == Kind::Roll) {  // a roll never holds the camera
        if (!g_evadeKey) {
            ++g_skip;
            return problem("no key bound to evade");
        }
        bool rolled = false;
        for (int i = 0; i < s.moveCount; ++i) rolled |= jumpcam::IsEvadeName(s.moves[i].name);
        if (!rolled) {
            ++g_skip;
            return problem("no roll / evade move state (the evade key didn't roll; move states logged above)");
        }
        if (s.holds || s.heldMatrices) {
            std::snprintf(buf, sizeof buf, "a roll held the camera (%u holds, %u held matrices)", s.holds,
                          s.heldMatrices);
            problem(buf);
            ++g_fail;
        } else {
            ++g_pass;
        }
        return;
    }
    if ((kind == Kind::WeaponComboJump || kind == Kind::Slam) && !g_weaponKey) {
        ++g_skip;
        return problem("no key bound to the secondary attack");
    }
    if (kind == Kind::Slam && s.slamFrames == 0) {
        bool gun = false;
        for (int i = 0; i < s.moveCount; ++i) gun |= jumpcam::NameHas(s.moves[i].name, "gun");
        if (gun) {
            ++g_skip;
            return problem("the secondary weapon is a gun (no air slam): equip a heavy secondary weapon (hammer, axe, "
                           "mace, polearm) or a light melee one (claws, gauntlets, tonfas) and run again");
        }
    }
    if (rise < kMinRise) {
        ++g_skip;
        std::snprintf(buf, sizeof buf, "Death only rose %+.0f (no jump? run it on open flat ground)", rise);
        return problem(buf);
    }
    if (kind != Kind::Jump && !IsComboJump(kind) && s.attackFrames == 0) {
        ++g_skip;
        return problem("no AirAttack move state (the attack didn't come out in the air; move states logged above)");
    }
    if (kind == Kind::Slam && s.slamFrames == 0) {
        ++g_skip;
        return problem("no slam move state (no secondary attack key, or the secondary weapon has no air slam; "
                       "move states logged above)");
    }
    bool bad = false;
    // A second take-off mid-slam / mid-leap re-holds the camera where it then is.
    if ((kind == Kind::Slam || IsComboJump(kind)) && s.holds != 1) {
        std::snprintf(buf, sizeof buf, "%u holds in one move (the hold started over or ended in the air)", s.holds);
        problem(buf);
        bad = true;
    }
    if (s.holds == 0 || s.heldMatrices < 5) {
        std::snprintf(buf, sizeof buf, "the hold never acted (%u holds, %u held matrices)", s.holds, s.heldMatrices);
        problem(buf);
        bad = true;
    } else {
        if (s.outDz >= kMaxDz) {
            std::snprintf(buf, sizeof buf, "rendered camera moved %.1f up/down while held (game %.1f)", s.outDz,
                          s.gameDz);
            problem(buf);
            bad = true;
        }
        if (s.outDpitch >= kMaxDpitch) {
            std::snprintf(buf, sizeof buf, "rendered pitch changed %.2f deg while held (game %.2f)", s.outDpitch,
                          s.gameDpitch);
            problem(buf);
            bad = true;
        }
    }
    if (s.landings && (s.landStepDz >= kMaxStepDz || s.landStepDpitch >= kMaxStepDpitch)) {
        std::snprintf(buf, sizeof buf, "the catch-up after landing stepped %.1f / %.2f deg in one frame",
                      s.landStepDz, s.landStepDpitch);
        problem(buf);
        bad = true;
    }
    if (timedOut || s.holding) {
        problem("still held at the end (no landing seen)");
        bad = true;
    } else if (std::fabs(s.endDz) > kBackDz || std::fabs(s.endDpitch) > kBackDpitch) {
        std::snprintf(buf, sizeof buf, "camera not back on the game's after landing (%.2f / %.3f deg)", s.endDz,
                      s.endDpitch);
        problem(buf);
        bad = true;
    }
    if (bad) ++g_fail;
    else ++g_pass;
}

// One frame of a round (Step::Run). True when the round is over; `timedOut` set when it ran out of time.
bool RunRound(double now, bool& timedOut) {
    double t = now - g_t;
    if (g_down && now - g_downAt >= kPress) Release();
    if (g_down) return false;
    Kind kind = KindOf(g_round);
    if (kind == Kind::AimPause) {
        // 0 s hold aim; 1.0 s sample; 1.1 s Esc (pause menu); 2.0 s and 2.6 s samples (paused); 2.8 s Esc (resume);
        // 3.6 s sample; let go of aim.
        auto sample = [&](int i, const char* shot) {
            g_ap.have[i] = cam::RenderedCamera(g_ap.pos[i], g_ap.yaw[i], g_ap.pitch[i]);
            logger::Info("JumpTest: SHOT {} (rendered camera {:.1f}, {:.1f}, {:.1f}, yaw {:.2f}, pitch {:.2f}; {})",
                         shot, g_ap.pos[i][0], g_ap.pos[i][1], g_ap.pos[i][2], g_ap.yaw[i], g_ap.pitch[i],
                         fixes::gamestate::InGameplay() ? "gameplay" : fixes::gamestate::Reason());
        };
        if (!g_ap.aimHeld) {
            g_ap = {};
            g_ap.aimHeld = true;
            if (g_aimKey) SendVk(g_aimKey, false);
            return false;
        }
        if (g_ap.samples == 0 && t >= 1.0) {
            sample(0, "aimpause_before");
            ++g_ap.samples;
            return false;
        }
        if (!g_ap.escPaused && t >= 1.1) {
            g_ap.escPaused = true;
            Tap(VK_ESCAPE, now);
            return false;
        }
        if (g_ap.samples == 1 && t >= 2.0) {
            g_ap.wasPaused = !fixes::gamestate::InGameplay();
            sample(1, "aimpause_paused");
            ++g_ap.samples;
            return false;
        }
        if (g_ap.samples == 2 && t >= 2.6) {
            sample(2, "aimpause_paused2");
            ++g_ap.samples;
            return false;
        }
        if (!g_ap.escResumed && t >= 2.8) {
            g_ap.escResumed = true;
            Tap(VK_ESCAPE, now);
            return false;
        }
        if (g_ap.samples == 3 && t >= 3.6) {
            sample(3, "aimpause_resumed");
            ++g_ap.samples;
            if (g_aimKey) SendVk(g_aimKey, true);
            g_ap.aimHeld = false;
            return true;
        }
        if (t >= kTimeout) {
            if (g_aimKey) SendVk(g_aimKey, true);
            g_ap.aimHeld = false;
            timedOut = true;
            return true;
        }
        return false;
    }
    if (kind != Kind::AirCombo) {  // scripted presses
        const Press* list = kJumpPresses;
        int count = 1;
        switch (kind) {
            case Kind::JumpAttack: list = kJumpAttackPresses, count = 2; break;
            case Kind::Slam: list = kSlamPresses, count = 5; break;  // the secondary weapon in the air: Air Slam
            case Kind::ComboJump: list = kComboJumpPresses, count = 3; break;
            case Kind::WeaponComboJump: list = kWeaponComboJumpPresses, count = 3; break;
            case Kind::Roll: list = kRollPresses, count = 2; break;
            default: break;
        }
        if (g_presses < count && t >= list[g_presses].at) {
            Key k = list[g_presses].key;
            Tap(k == Key::Jump ? g_jumpKey : k == Key::Attack ? g_attackKey : k == Key::Weapon ? g_weaponKey
                                                                                              : g_evadeKey,
                now);
            ++g_presses;
            return false;
        }
        if (g_presses < count) return false;
    } else if (!g_jumped) {  // the jump, first frame of the round
        g_jumped = true;
        Tap(g_jumpKey, now);
        return false;
    }
    if (kind == Kind::AirCombo && g_presses < kComboPresses && t >= kComboFrom &&
        (g_presses == 0 || now - g_lastPress >= kComboGap)) {
        // Primary attack, and every third press the secondary weapon (if bound): weapon air attacks too.
        bool weapon = g_weaponKey && g_presses % 3 == 2;
        Tap(weapon ? g_weaponKey : g_attackKey, now);
        ++g_presses;
        return false;
    }
    cam::AerialStats s = cam::AerialResult();
    bool quiet = !s.holding && !s.easing;
    if (!quiet) g_quietSince = -1;
    else if (g_quietSince < 0) g_quietSince = now;
    if (t >= kMinRound && quiet && now - g_quietSince >= kQuiet) return true;
    if (t >= kTimeout) {
        timedOut = true;
        return true;
    }
    return false;
}

void StartSettle(double now) {
    g_step = Step::Settle;
    g_t = now;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    // Keys only reach gameplay: while a game menu, the pause menu, a scene or the F2 menu is up nothing is pressed (the
    // round in progress is dropped and run again once back in gameplay for 2 s).
    bool playing = fixes::gamestate::InGameplay() && !menu::IsOpen();
    bool ownPause = g_step == Step::Run && KindOf(g_round) == Kind::AimPause;  // that round opens the pause menu
    if ((g_step == Step::Settle || g_step == Step::Run) && !playing && !ownPause) {
        Release();
        ReleaseAim();
        if (g_step == Step::Run) cam::AerialRecord(false);
        logger::Info("JumpTest: paused in round {} (not in gameplay: {}); it runs again once back", g_round + 1,
                     menu::IsOpen() ? "DS2Fix menu" : fixes::gamestate::Reason());
        g_step = Step::Paused;
        g_steady = {};
        return;
    }
    switch (g_step) {
        case Step::Paused:
            if (!g_steady.Update(playing && !cam::ScriptedCameraActive(), now, 30, 2.0)) return;
            logger::Info("JumpTest: back in gameplay, round {} again", g_round + 1);
            return StartSettle(now);
        case Step::WaitGameplay:
            if (!g_steady.Update(playing && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay)) return;
            // The gameplay bindings (context 0): Primary Attack is the left mouse button there by default and
            // Enter only in the menus' context, which BoundKey (any context, keyboard only) would pick.
            if (!g_jumpKey) g_jumpKey = fixes::keybinds::GameplayInput(kCmdJump);
            if (!g_attackKey) g_attackKey = fixes::keybinds::GameplayInput(kCmdAttack);
            if (!g_weaponKey) g_weaponKey = fixes::keybinds::GameplayInput(kCmdPower);
            if (!g_evadeKey) g_evadeKey = fixes::keybinds::GameplayInput(kCmdEvade);
            if (!g_aimKey) g_aimKey = fixes::keybinds::GameplayInput(kCmdAimMode);
            logger::Info("JumpTest: keys (VK): jump {:#x}, primary attack {:#x}, secondary {:#x}{}, evade {:#x}; {} "
                         "rounds",
                         g_jumpKey, g_attackKey, g_weaponKey,
                         g_weaponKey ? "" : " (none: the combo uses the primary attack only)", g_evadeKey, g_rounds);
            if (!g_jumpKey || !g_attackKey) return Finish("SKIP", "no key bound to Jump or Primary Attack");
            g_holdWas = cam::JumpHoldEnabled();
            cam::SetJumpHold(true);
            g_round = 0;
            StartSettle(now);
            return;
        case Step::Settle: {
            if (now - g_t < kSettle) return;
            cam::AerialStats s = cam::AerialResult();
            if (s.holding || s.easing) return;  // still landing from the last round
            cam::AerialRecord(true);
            g_step = Step::Run;
            g_t = now;
            g_presses = 0;
            g_jumped = false;
            g_lastPress = 0;
            g_quietSince = -1;
            g_shot = 0;
            g_nextShot = now;
            logger::Info("JumpTest: round {}: {}", g_round + 1, KindName(KindOf(g_round)));
            return;
        }
        case Step::Run: {
            if (g_shotEvery > 0 && now >= g_nextShot) {  // steady screenshot cues for the test driver
                g_nextShot += g_shotEvery;
                if (g_nextShot < now) g_nextShot = now + g_shotEvery;
                cam::AerialStats s = cam::AerialResult();
                logger::Info("JumpTest: SHOT r{}_{:02} t={:.2f} {}", g_round + 1, g_shot++, now - g_t,
                             s.holding ? "held" : s.easing ? "easing" : "free");
            }
            bool timedOut = false;
            if (!RunRound(now, timedOut)) return;
            Release();
            cam::AerialStats s = cam::AerialResult();
            cam::AerialRecord(false);
            Judge(g_round, s, timedOut);
            if (++g_round < g_rounds) return StartSettle(now);
            std::string sum = std::format("{} of {} rounds passed, {} failed, {} skipped", g_pass, g_rounds, g_fail,
                                          g_skip);
            if (g_fail) return Finish("FAIL", sum + g_problems);
            if (g_skip) return Finish("SKIP", sum + g_problems);
            return Finish("PASS", sum + std::format(" (rendered camera within {:.0f} units / {:.1f} deg of take-off "
                                                    "while airborne)",
                                                    kMaxDz, kMaxDpitch));
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_jumptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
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
    if (const char* s = std::strstr(buf, "rounds=")) {
        int n = std::atoi(s + 7);
        if (n >= 1 && n <= 4) g_repeats = n;
    }
    g_rounds = kKindCount * g_repeats;
    if (const char* s = std::strstr(buf, "jumpkey=")) g_jumpKey = static_cast<int>(std::strtol(s + 8, nullptr, 0));
    if (const char* s = std::strstr(buf, "attackkey=")) g_attackKey = static_cast<int>(std::strtol(s + 10, nullptr, 0));
    if (const char* s = std::strstr(buf, "weaponkey=")) g_weaponKey = static_cast<int>(std::strtol(s + 10, nullptr, 0));
    if (const char* s = std::strstr(buf, "evadekey=")) g_evadeKey = static_cast<int>(std::strtol(s + 9, nullptr, 0));
    if (const char* s = std::strstr(buf, "shot=")) {
        double d = std::atof(s + 5);
        if (d >= 0 && d <= 5) g_shotEvery = d;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("JumpTest: probe on, {} rounds (Space jump, Space jump attack, weapon air combo, slam, primary / "
                 "secondary combo ending in a jump, rolls, aim + pause)",
                 g_rounds);
}
}  // namespace jumptest
