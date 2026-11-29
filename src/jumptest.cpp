// Aerial attack camera test probe (see jumptest.h).
//
// Heights come from fixes::camera's recorder (the platform camera's focus and look-at points, sampled in its update,
// and the rendered camera position). Input is sent with SendInput like a real keyboard / mouse, from the frame tick on
// the game thread, so the game sees it through its normal raw input path.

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
#include "log.h"
#include "timing.h"

namespace jumptest {
namespace {
namespace cam = fixes::camera;

// GameplayCommandId values (table at 0x1402685F8: GAMEPLAY_JUMP 4, GAMEPLAY_PRIMARY_ATTACK 0x12).
constexpr int kCmdJump = 0x04, kCmdAttack = 0x12;
// Jump; one air attack early (the hold starts low, near the ground); Jump again every kJumpRetry until the game shows a
// double jump move state (it ignores the press in some phases of the jump and the attack, so it is repeated); at the
// double jump's top the attack button mashed (each press within the previous hit's input window continues the air
// combo). The hold lasts as long as Death is in the air after an air attack, so the double jump carries him well past
// the game's 95-unit air margin above the held height.
constexpr double kPress = 0.08, kSettle = 1.0, kFirstAttack = 0.2, kJumpFrom = 0.35, kJumpRetry = 0.15,
                 kJumpUntil = 1.4, kApexWait = 0.8, kAttackGap = 0.25, kAfter = 3.0;
constexpr int kAttacks = 6;
constexpr float kMinGain = 10.0f;  // the hold must keep the look-at at least this much lower than the game does
constexpr float kBackOnDeath = 20.0f;
constexpr float kSteady = 3.0f;    // held rounds: the look-at may rise at most this much above take-off while held
constexpr float kAirMargin = 95.0f;  // the game's air rule follows past this rise (CameraAirTiltUpOffset default)

int g_pairs = 2;
int g_jumpKey = 0, g_attackKey = 0;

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

// A round's phases (Step::Run).
enum class Phase { Jump, FirstAttack, DoubleJump, Apex, Combo, Wait };

enum class Step { WaitGameplay, Settle, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)
double g_t = 0;  // start of the current step
int g_round = 0;
Phase g_phase = Phase::Jump;
double g_lastPress = 0, g_phaseAt = 0, g_doubleAt = -1;
int g_jumps = 0, g_comboPresses = 0;
float g_peak = 0;
bool g_down = false;
int g_downKey = 0;
double g_downAt = 0;

struct RoundResult {
    bool follow;
    bool doubleJump;
    cam::AerialStats s;
};
RoundResult g_results[8];

bool FollowFor(int round) { return round % 2 == 0; }  // game behaviour first, then the hold, alternating

void Finish(const char* verdict, const std::string& why) {
    if (g_down) SendVk(g_downKey, true);
    g_down = false;
    cam::AerialRecord(false);
    cam::Reload();  // AerialFollow back to the ini value
    logger::Info("JumpTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void LogRound(int round, const cam::AerialStats& s, bool follow) {
    logger::Info("JumpTest: round {} ({}): {} camera frames, air attack {} frames, held {} frames / {} steps",
                 round + 1, follow ? "camera follows" : "height held", s.frames, s.attackFrames, s.holdFrames,
                 s.heldSteps);
    // The move states Death went through, so a round without an AirAttack state shows what the game did instead.
    for (int i = 0; i < s.moveCount; ++i) {
        const auto& m = s.moves[i];
        logger::Info("JumpTest:   move state {}: {} (flags {:#06x}{}{}, {} frames)", i + 1, m.name, m.flags,
                     (m.flags & 0x1) ? " InAir" : "", (m.flags & 0x800) ? " AirAttack" : "", m.frames);
    }
    if (s.movesDropped) logger::Info("JumpTest:   ... {} more frames in further move states", s.movesDropped);
    logger::Info("JumpTest:   Death (focus) {:+.0f}..{:+.0f}, look-at {:+.0f}..{:+.0f}, camera {:+.0f}..{:+.0f} "
                 "(relative to the start); at the end look-at {:+.0f} vs focus {:+.0f}, camera {:+.0f}",
                 s.focusMin - s.focus0, s.focusMax - s.focus0, s.lookMin - s.look0, s.lookMax - s.look0,
                 s.camMin - s.cam0, s.camMax - s.cam0, s.lookEnd - s.look0, s.focusEnd - s.focus0, s.camEnd - s.cam0);
    logger::Info("JumpTest:   Death's max rise {:+.0f} over the round{}", s.focusMax - s.focus0,
                 s.holdFrames ? std::format(", {:+.0f} above take-off while held; look-at {:+.0f} above take-off while "
                                            "held",
                                            s.holdFocusMax - s.holdLook0, s.holdLookMax - s.holdLook0)
                              : std::string());
}

void Verdict() {
    int rounds = 2 * g_pairs;
    float riseFollow = 0, riseHeld = 0;
    int nFollow = 0, nHeld = 0;
    float maxHeldDeathRise = 0, maxHeldLookRise = 0;
    int doubles = 0;
    std::string problems;
    for (int i = 0; i < rounds; ++i) {
        const auto& r = g_results[i];
        doubles += r.doubleJump;
        char buf[160];
        if (r.s.frames == 0) {
            std::snprintf(buf, sizeof buf, "; round %d: no platform camera updates", i + 1);
            problems += buf;
            continue;
        }
        if (r.s.attackFrames == 0) {
            std::snprintf(buf, sizeof buf, "; round %d: no aerial attack move state seen (move states logged above)",
                          i + 1);
            problems += buf;
        }
        if (!r.follow && (r.s.holdFrames == 0 || r.s.heldSteps == 0)) {
            std::snprintf(buf, sizeof buf, "; round %d: hold never acted (%u frames, %u steps)", i + 1, r.s.holdFrames,
                          r.s.heldSteps);
            problems += buf;
        }
        if (r.follow && r.s.heldSteps != 0) {
            std::snprintf(buf, sizeof buf, "; round %d: held %u steps with the game behaviour on", i + 1, r.s.heldSteps);
            problems += buf;
        }
        if (std::fabs(r.s.lookEnd - r.s.focusEnd) > kBackOnDeath) {
            std::snprintf(buf, sizeof buf, "; round %d: camera not back on Death at the end (look-at %+.0f vs focus %+.0f)",
                          i + 1, r.s.lookEnd - r.s.look0, r.s.focusEnd - r.s.focus0);
            problems += buf;
        }
        if (!r.follow && r.s.holdFrames && r.s.holdLookMax - r.s.holdLook0 > kSteady) {
            std::snprintf(buf, sizeof buf, "; round %d: look-at rose %+.0f above take-off while held (Death %+.0f)",
                          i + 1, r.s.holdLookMax - r.s.holdLook0, r.s.holdFocusMax - r.s.holdLook0);
            problems += buf;
        }
        if (!r.follow && r.s.holdFrames) {
            maxHeldDeathRise = std::max(maxHeldDeathRise, r.s.holdFocusMax - r.s.holdLook0);
            maxHeldLookRise = std::max(maxHeldLookRise, r.s.holdLookMax - r.s.holdLook0);
        }
        float rise = r.s.lookMax - r.s.look0;
        if (r.follow) {
            riseFollow += rise;
            ++nFollow;
        } else {
            riseHeld += rise;
            ++nHeld;
        }
    }
    if (nFollow) riseFollow /= nFollow;
    if (nHeld) riseHeld /= nHeld;
    // The case the first version missed: Death more than the air margin above the held look-at.
    bool covered = maxHeldDeathRise > kAirMargin;
    char sum[720];
    std::snprintf(sum, sizeof sum,
                  "look-at rise: camera follows %.0f, height held %.0f (average of %d / %d rounds); double jump in %d "
                  "of %d rounds; while held Death rose up to %+.0f above take-off, the look-at %+.0f; above-95 case %s",
                  riseFollow, riseHeld, nFollow, nHeld, doubles, rounds, maxHeldDeathRise, maxHeldLookRise,
                  covered ? "PASS (Death past the game's 95-unit air margin, look-at kept)"
                          : "SKIP (Death never passed the 95-unit air margin while held, so that case is not covered; "
                            "the move states above show whether the double jump came: run it again on open flat "
                            "ground with headroom, no low ceiling or slope, game window in front)");
    if (covered)
        logger::Info("JumpTest: above-95 case covered: Death {:+.0f} above the held height, look-at {:+.0f}",
                     maxHeldDeathRise, maxHeldLookRise);
    else
        logger::Info("JumpTest: above-95 case SKIP: Death only {:+.0f} above the held height (double jump in {} of {} "
                     "rounds)",
                     maxHeldDeathRise, doubles, rounds);
    if (problems.empty() && nFollow && nHeld && riseFollow - riseHeld < kMinGain) {
        if (riseFollow < kMinGain)
            return Finish("SKIP", std::string(sum) + "; the game's camera hardly rose either (combo stayed low?)");
        problems = "; the hold did not lower the look-at enough";
    }
    Finish(problems.empty() ? "PASS" : "FAIL", std::string(sum) + problems);
}

void StartRound(double now) {
    bool follow = FollowFor(g_round);
    cam::SetAerialFollowForTest(follow);
    g_step = Step::Settle;
    g_t = now;
}

void Tap(int vk, double now) {
    SendVk(vk, false);
    g_down = true;
    g_downKey = vk;
    g_downAt = g_lastPress = now;
}

void NextPhase(Phase p, double now) {
    g_phase = p;
    g_phaseAt = now;
}

bool IContains(const char* s, const char* what) {
    size_t n = std::strlen(what);
    for (; *s; ++s)
        if (_strnicmp(s, what, n) == 0) return true;
    return false;
}

// One frame of a round (Step::Run). True when the round is over.
bool RunRound(double now) {
    double t = now - g_t;
    if (g_down && now - g_downAt >= kPress) {
        SendVk(g_downKey, true);
        g_down = false;
    }
    if (g_down) return false;
    cam::AerialStats s = cam::AerialResult();
    const char* move = s.current >= 0 ? s.moves[s.current].name : "";
    float focus = s.frames ? s.focusEnd - s.focus0 : 0;
    switch (g_phase) {
        case Phase::Jump:
            Tap(g_jumpKey, now);
            ++g_jumps;
            NextPhase(Phase::FirstAttack, now);
            return false;
        case Phase::FirstAttack:
            if (t < kFirstAttack) return false;
            Tap(g_attackKey, now);
            NextPhase(Phase::DoubleJump, now);
            return false;
        case Phase::DoubleJump:
            if (IContains(move, "Double")) {
                g_doubleAt = t;
                g_peak = focus;
                logger::Info("JumpTest:   double jump at {:.2f} s after {} Jump presses ({}), Death {:+.0f}", t, g_jumps,
                             move, focus);
                NextPhase(Phase::Apex, now);
                return false;
            }
            if (t > kJumpUntil) {
                logger::Info("JumpTest:   no double jump move state by {:.2f} s ({} Jump presses; now in '{}', Death "
                             "{:+.0f})",
                             t, g_jumps, move, focus);
                NextPhase(Phase::Combo, now);
                return false;
            }
            if (t >= kJumpFrom && now - g_lastPress >= kJumpRetry) {
                Tap(g_jumpKey, now);
                ++g_jumps;
            }
            return false;
        case Phase::Apex:  // the top of the double jump: Death stops rising (or it takes too long)
            if (focus > g_peak) g_peak = focus;
            if (focus < g_peak - 2.0f || now - g_phaseAt > kApexWait) {
                logger::Info("JumpTest:   top of the double jump at {:.2f} s, Death {:+.0f} (in '{}')", t, g_peak, move);
                NextPhase(Phase::Combo, now);
            }
            return false;
        case Phase::Combo:
            if (g_comboPresses >= kAttacks) {
                NextPhase(Phase::Wait, now);
                return false;
            }
            if (g_comboPresses == 0 || now - g_lastPress >= kAttackGap) {
                Tap(g_attackKey, now);
                ++g_comboPresses;
            }
            return false;
        case Phase::Wait:
            return now - g_phaseAt >= kAfter;
    }
    return true;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_step != Step::WaitGameplay && !fixes::gamestate::InGameplay()) return Finish("SKIP", "left gameplay");
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay)) return;
            // The gameplay bindings (context 0): Primary Attack is the left mouse button there by default and
            // Enter only in the menus' context, which BoundKey (any context, keyboard only) would pick.
            if (!g_jumpKey) g_jumpKey = fixes::keybinds::GameplayInput(kCmdJump);
            if (!g_attackKey) g_attackKey = fixes::keybinds::GameplayInput(kCmdAttack);
            logger::Info("JumpTest: keys (VK): jump {:#x}, primary attack {:#x}{}; {} round pairs", g_jumpKey,
                         g_attackKey, IsMouseVk(g_attackKey) ? " (mouse button)" : "", g_pairs);
            if (!g_jumpKey || !g_attackKey) return Finish("SKIP", "no key bound to Jump or Primary Attack");
            g_round = 0;
            StartRound(now);
            return;
        case Step::Settle:
            if (now - g_t < kSettle) return;
            cam::AerialRecord(true);
            g_step = Step::Run;
            g_t = now;
            NextPhase(Phase::Jump, now);
            g_jumps = g_comboPresses = 0;
            g_doubleAt = -1;
            g_peak = 0;
            return;
        case Step::Run: {
            if (!RunRound(now)) return;
            cam::AerialRecord(false);
            g_results[g_round] = {FollowFor(g_round), g_doubleAt >= 0, cam::AerialResult()};
            LogRound(g_round, g_results[g_round].s, g_results[g_round].follow);
            if (++g_round < 2 * g_pairs) return StartRound(now);
            return Verdict();
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_jumptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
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
        if (n >= 1 && n <= 4) g_pairs = n;
    }
    if (const char* s = std::strstr(buf, "jumpkey=")) g_jumpKey = static_cast<int>(std::strtol(s + 8, nullptr, 0));
    if (const char* s = std::strstr(buf, "attackkey=")) g_attackKey = static_cast<int>(std::strtol(s + 10, nullptr, 0));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("JumpTest: probe on, {} round pairs (camera follows / height held)", g_pairs);
}
}  // namespace jumptest
