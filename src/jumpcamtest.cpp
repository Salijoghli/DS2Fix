// Jump camera measuring probe (see jumpcamtest.h). Input goes through input::Send from the frame tick (game thread);
// the camera rows come from fixes::camera's trace callback (every gameplay matrix).

#include "jumpcamtest.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "timing.h"

namespace jumpcamtest {
namespace {
namespace cam = fixes::camera;

constexpr int kCmdJump = 0x04, kCmdEvade = 0x06, kCmdAttack = 0x12, kCmdPower = 0x1B;
constexpr double kPress = 0.08, kSettle = 1.5, kShotsFor = 3.5, kAlignMax = 6.0;
constexpr float kAlignTol = 0.7f;   // degrees
constexpr float kLedgeDrop = 40.0f;  // units below the start: Death walked off the edge, W let go
constexpr double kLedgeWalkMax = 3.0;

enum class Key { Jump, Attack, Weapon, Evade, ForwardDown, ForwardUp, ForwardUntilDrop };
struct Press {
    double at;
    Key key;
};
struct Case {
    const char* name;
    double length;  // s recorded
    std::vector<Press> presses;
    bool ledge = false;
};
const std::vector<Case> kCases = {
    {"stand", 4.0, {{0.0, Key::Jump}}},
    {"run", 4.5, {{0.0, Key::ForwardDown}, {0.7, Key::Jump}, {1.6, Key::ForwardUp}}},
    {"double", 4.0, {{0.0, Key::Jump}, {0.2, Key::Jump}, {0.35, Key::Jump}, {0.5, Key::Jump}}},
    {"aircombo", 5.0, {{0.0, Key::Jump}, {0.3, Key::Attack}, {0.55, Key::Attack}, {0.8, Key::Attack}, {1.05, Key::Attack}}},
    {"slam", 5.0, {{0.0, Key::Jump}, {0.3, Key::Weapon}, {0.45, Key::Weapon}}},
    {"dodge", 3.5, {{0.0, Key::Evade}}},
    {"airdodge", 4.5, {{0.0, Key::Jump}, {0.3, Key::Evade}}},
    {"ledge", 6.0, {{0.0, Key::ForwardUntilDrop}}, true},
};
const char* kModes[] = {"off", "hold"};

struct Run {
    int rep, c, mode;
};
std::vector<Run> g_plan;
size_t g_idx = 0;

enum class Step { WaitGameplay, Travel, Place, Align, Settle, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_t = 0, g_shotEvery = 0.25, g_nextShot = 0;
int g_repeats = 1, g_press = 0, g_shot = 0;
int g_jumpKey = 0, g_attackKey = 0, g_weaponKey = 0, g_evadeKey = 0;
constexpr int kForwardKey = 'W';
bool g_forwardDown = false, g_forwardUntil = false, g_down = false, g_wasHold = false;
int g_downKey = 0;
double g_downAt = 0;
float g_home[3] = {}, g_startFocus = 0;
float g_heading = NAN, g_flagHeading = NAN;  // degrees, world yaw (atan2 y, x)
bool g_inLedge = false;
std::string g_ledgeRegion;
float g_ledgePos[3] = {}, g_ledgeFace[3] = {};
bool g_haveLedge = false;
std::wstring g_csvPath;

// Camera alignment: the mouse's degrees per count (signed), learned once per axis.
float g_wantPitch = NAN;
float g_kYaw = 0, g_kPitch = 0;
int g_learnAxis = 0;  // 0 yaw, 1 pitch, 2 done
int g_learnTries = 0;
float g_learnFrom = 0;
double g_learnAt = -1, g_lastMove = -1, g_alignStart = 0;
int g_alignGood = 0;

// Trace (render thread writes, tick sets the case).
std::mutex g_csvMx;
FILE* g_csv = nullptr;
std::atomic<bool> g_tracing{false};
std::atomic<int> g_move{-1};
std::atomic<double> g_caseT0{0};
std::atomic<unsigned> g_rows{0};
char g_tag[64] = {};  // "rep,mode,case" (set while not tracing)

float PitchOf(const float* m) { return std::asin(std::fmax(-1.0f, std::fmin(1.0f, -m[10]))) * 57.29578f; }
float YawOf(const float* m) { return std::atan2(-m[9], -m[8]) * 57.29578f; }
float AngleDiff(float a, float b) {
    float d = std::fmod(a - b, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}

void OnTrace(const float* game, const float* held, bool holding, bool releasing) {
    if (!g_tracing.load(std::memory_order_relaxed)) return;
    float f[3];
    if (!cam::FocusPoint(f)) return;
    double t = timing::Seconds() - g_caseT0.load(std::memory_order_relaxed);
    std::lock_guard lock(g_csvMx);
    if (!g_csv) return;
    std::fprintf(g_csv, "%s,%.4f,%.2f,%.2f,%.2f,%.3f,%.2f,%.2f,%.2f,%.3f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d\n", g_tag, t,
                 game[12], game[13], game[14], PitchOf(game), held[12], held[13], held[14], PitchOf(held), YawOf(held),
                 f[0], f[1], f[2], holding ? 1 : 0, releasing ? 1 : 0, g_move.load(std::memory_order_relaxed));
    g_rows.fetch_add(1, std::memory_order_relaxed);
}

bool IsMouseVk(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON; }

void SendVk(int vk, bool up) {
    if (!vk) return;
    INPUT in{};
    if (IsMouseVk(vk)) {
        in.type = INPUT_MOUSE;
        if (vk == VK_LBUTTON) in.mi.dwFlags = up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN;
        else if (vk == VK_RBUTTON) in.mi.dwFlags = up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN;
        else in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN;
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}

void MouseMove(long dx, long dy) {
    if (!dx && !dy) return;
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    input::Send(in);
}

void ReleaseAll() {
    if (g_down) SendVk(g_downKey, true);
    g_down = false;
    if (g_forwardDown) SendVk(kForwardKey, true);
    g_forwardDown = g_forwardUntil = false;
}

void Tap(int vk, double now) {
    if (!vk) return;
    SendVk(vk, false);
    g_down = true;
    g_downKey = vk;
    g_downAt = now;
}

void Finish(const char* why) {
    ReleaseAll();
    g_tracing.store(false);
    cam::SetTrace(nullptr);
    cam::AerialRecord(false);
    cam::SetJumpHold(g_wasHold);
    {
        std::lock_guard lock(g_csvMx);
        if (g_csv) std::fclose(g_csv);
        g_csv = nullptr;
    }
    logger::Info("JumpCamTest: RESULT {} ({} camera rows in DS2Fix_jumpcam.csv)", why, g_rows.load());
    g_step = Step::Done;
}

const Run& CurRun() { return g_plan[g_idx]; }
const Case& Cur() { return kCases[CurRun().c]; }

void StartPlace(double now) {
    g_step = Step::Place;
    g_t = now;
    cam::SetJumpHold(CurRun().mode == 1);
    float face[3];
    if (g_inLedge) {
        std::memcpy(face, g_ledgeFace, sizeof face);
    } else {
        face[0] = g_home[0] + 1000.0f * std::cos(g_heading * 0.017453293f);
        face[1] = g_home[1] + 1000.0f * std::sin(g_heading * 0.017453293f);
        face[2] = g_home[2];
    }
    fixes::devtools::Queue(std::format("pos={:.0f},{:.0f},{:.0f}", g_home[0], g_home[1], g_home[2]));
    fixes::devtools::Queue(std::format("face={:.0f},{:.0f},{:.0f}", face[0], face[1], face[2]));
}

bool DevIdle() { return !fixes::devtools::Pending() && fixes::devtools::Busy().empty(); }

void StartTravel(double now) {
    g_step = Step::Travel;
    g_t = now;
    g_steady.Reset();
    cam::SetJumpHold(false);
    fixes::devtools::Queue(std::format("goto={}/{:.0f},{:.0f},{:.0f}", g_ledgeRegion, g_ledgePos[0], g_ledgePos[1],
                                       g_ledgePos[2]));
    logger::Info("JumpCamTest: travelling to the ledge ({}/{:.0f},{:.0f},{:.0f})", g_ledgeRegion, g_ledgePos[0],
                 g_ledgePos[1], g_ledgePos[2]);
}

// Next run, or a travel to the ledge first; the result when all ran.
void Next(double now) {
    if (++g_idx >= g_plan.size()) return Finish("DONE");
    if (Cur().ledge && !g_inLedge) return StartTravel(now);
    StartPlace(now);
}

void EndCase(bool dropped) {
    ReleaseAll();
    g_tracing.store(false);
    cam::AerialStats s = cam::AerialResult();
    cam::AerialRecord(false);
    logger::Info("JumpCamTest: case {} {} {} {}: {} held updates, {} holds, {} landings; 0.5 s after landing moved "
                 "{:.1f} / {:.2f} deg (game {:.1f} / {:.2f}), largest one-frame step in the 1.5 s after landing {:.2f} "
                 "/ {:.2f} deg",
                 CurRun().rep + 1, kModes[CurRun().mode], Cur().name, dropped ? "DROPPED (left gameplay), runs again" : "done",
                 s.holdFrames, s.holds, s.landings, s.landDz, s.landDpitch, s.landGameDz, s.landGameDpitch,
                 s.landStepDz, s.landStepDpitch);
    for (int i = 0; i < s.moveCount; ++i)
        logger::Info("JumpCamTest:   move {}: {} (flags {:#06x}, {} frames)", i, s.moves[i].name, s.moves[i].flags,
                     s.moves[i].frames);
}

// One alignment tick; true when the camera looks along the case heading at the session's pitch (or gave up).
bool AlignTick(double now) {
    float yaw = 0, pitch = 0;
    if (!cam::GameView(yaw, pitch)) return now - g_alignStart > kAlignMax;
    if (!std::isfinite(g_wantPitch)) g_wantPitch = pitch;
    if (g_learnAxis < 2) {  // a 40-count move on one axis, 0.5 s later its change: degrees per count
        float cur = g_learnAxis == 0 ? yaw : pitch;
        if (g_learnAt < 0) {
            g_learnFrom = cur;
            g_learnAt = now;
            MouseMove(g_learnAxis == 0 ? 40 : 0, g_learnAxis == 1 ? 40 : 0);
            return false;
        }
        if (now - g_learnAt < 0.5) return false;
        float ch = g_learnAxis == 0 ? AngleDiff(cur, g_learnFrom) : cur - g_learnFrom;
        g_learnAt = -1;
        if (std::fabs(ch) < 0.3f) {
            if (++g_learnTries < 4) return false;
            logger::Info("JumpCamTest: the camera {} does not follow the mouse: not aligned", g_learnAxis ? "pitch" : "yaw");
            g_learnAxis = 2;
            g_kYaw = g_kPitch = 0;
            return true;
        }
        (g_learnAxis == 0 ? g_kYaw : g_kPitch) = ch / 40.0f;
        logger::Info("JumpCamTest: 40 mouse counts turn the camera {} by {:.2f} deg", g_learnAxis ? "pitch" : "yaw", ch);
        ++g_learnAxis;
        g_learnTries = 0;
        return false;
    }
    if (g_kYaw == 0 || g_kPitch == 0) return true;
    float ey = AngleDiff(g_heading, yaw), ep = g_wantPitch - pitch;
    bool ok = std::fabs(ey) < kAlignTol && std::fabs(ep) < kAlignTol;
    g_alignGood = ok ? g_alignGood + 1 : 0;
    if (g_alignGood >= 10 || now - g_alignStart > kAlignMax) {
        logger::Info("JumpCamTest: camera yaw {:.1f} (want {:.1f}), pitch {:.1f} (want {:.1f}): {} after {:.1f} s", yaw,
                     g_heading, pitch, g_wantPitch, ok ? "aligned" : "NOT aligned", now - g_alignStart);
        return true;
    }
    if (ok || now - g_lastMove < 0.1) return false;
    auto counts = [](float err, float k) {
        return std::clamp(static_cast<long>(std::lround(0.6f * err / k)), -300L, 300L);
    };
    long dx = std::fabs(ey) >= kAlignTol * 0.5f ? counts(ey, g_kYaw) : 0;
    long dy = std::fabs(ep) >= kAlignTol * 0.5f ? counts(ep, g_kPitch) : 0;
    MouseMove(dx, dy);
    g_lastMove = now;
    return false;
}

void StartRun(double now) {
    const Run& r = CurRun();
    std::snprintf(g_tag, sizeof g_tag, "%d,%s,%s", r.rep + 1, kModes[r.mode], Cur().name);
    cam::AerialRecord(true);
    g_caseT0.store(now);
    g_t = now;
    g_press = 0;
    g_shot = 0;
    g_nextShot = now;
    g_move.store(-1);
    float f[3] = {};
    g_startFocus = cam::FocusPoint(f) ? f[2] : g_home[2];
    g_tracing.store(true);
    g_step = Step::Run;
    logger::Info("JumpCamTest: case {} {} {} starts", r.rep + 1, kModes[r.mode], Cur().name);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    bool playing = fixes::gamestate::InGameplay() && !menu::IsOpen();
    if (g_down && now - g_downAt >= kPress) {
        SendVk(g_downKey, true);
        g_down = false;
    }
    switch (g_step) {
        case Step::WaitGameplay: {
            bool idle = !fixes::devtools::ProbeRunning() && DevIdle();  // the launch's goto etc. done
            if (!g_steady.Update(playing && idle && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay)) return;
            std::string world;
            if (!fixes::devtools::Where(world, g_home)) return;
            g_jumpKey = fixes::keybinds::GameplayInput(kCmdJump);
            g_attackKey = fixes::keybinds::GameplayInput(kCmdAttack);
            if (!g_weaponKey) g_weaponKey = fixes::keybinds::GameplayInput(kCmdPower);
            if (!g_evadeKey) g_evadeKey = fixes::keybinds::GameplayInput(kCmdEvade);
            float yaw = 0, pitch = 0;
            g_heading = std::isfinite(g_flagHeading) ? g_flagHeading : cam::GameView(yaw, pitch) ? yaw : 0.0f;
            logger::Info("JumpCamTest: keys (VK) jump {:#x}, attack {:#x}, secondary {:#x}, evade {:#x}; home {} "
                         "{:.0f},{:.0f},{:.0f}, heading {:.1f}; {} runs",
                         g_jumpKey, g_attackKey, g_weaponKey, g_evadeKey, world, g_home[0], g_home[1], g_home[2],
                         g_heading, g_plan.size());
            if (!g_jumpKey) return Finish("SKIP no jump key");
            g_wasHold = cam::JumpHoldEnabled();
            {
                std::lock_guard lock(g_csvMx);
                g_csv = _wfopen(g_csvPath.c_str(), L"w");
                if (g_csv)
                    std::fputs("rep,mode,case,t,gx,gy,gz,gpitch,hx,hy,hz,hpitch,yaw,fx,fy,fz,holding,releasing,move\n",
                               g_csv);
            }
            if (!g_csv) return Finish("SKIP could not write DS2Fix_jumpcam.csv");
            cam::SetTrace(&OnTrace);
            g_idx = 0;
            if (Cur().ledge) return StartTravel(now);
            return StartPlace(now);
        }
        case Step::Travel: {
            if (now - g_t < 1.0) return;
            bool idle = DevIdle();
            if (now - g_t > 120) return Finish("SKIP the travel to the ledge did not end");
            if (!g_steady.Update(playing && idle && !cam::ScriptedCameraActive(), now, 30, 3.0)) return;
            g_inLedge = true;
            std::memcpy(g_home, g_ledgePos, sizeof g_home);
            g_heading = std::atan2(g_ledgeFace[1] - g_ledgePos[1], g_ledgeFace[0] - g_ledgePos[0]) * 57.29578f;
            g_wantPitch = NAN;  // this place's own camera pitch
            logger::Info("JumpCamTest: at the ledge after {:.1f} s, heading {:.1f}", now - g_t, g_heading);
            return StartPlace(now);
        }
        case Step::Place:
            if (!playing || !DevIdle()) {
                if (now - g_t > 30) return Finish("SKIP the dev toolkit did not place Death");
                return;
            }
            if (now - g_t < 0.5) return;
            g_step = Step::Align;
            g_alignStart = now;
            g_alignGood = 0;
            g_lastMove = -1;
            return;
        case Step::Align:
            if (!playing) return;
            if (!AlignTick(now)) return;
            g_step = Step::Settle;
            g_t = now;
            return;
        case Step::Settle:
            if (!playing) {
                g_t = now;
                return;
            }
            if (now - g_t < kSettle || !DevIdle()) return;
            return StartRun(now);
        case Step::Run: {
            double t = now - g_t;
            if (!playing) {
                EndCase(true);
                return StartPlace(now);
            }
            g_move.store(cam::AerialResult().current, std::memory_order_relaxed);
            if (CurRun().rep == 0 && g_shotEvery > 0 && t <= kShotsFor && now >= g_nextShot) {
                g_nextShot += g_shotEvery;
                logger::Info("JumpCamTest: SHOT {}_{}_{}_{:02} t={:.2f}", CurRun().rep + 1, kModes[CurRun().mode],
                             Cur().name, g_shot++, t);
            }
            if (g_forwardUntil) {
                float f[3] = {};
                bool dropped = cam::FocusPoint(f) && f[2] < g_startFocus - kLedgeDrop;
                if (dropped || t > kLedgeWalkMax) {
                    SendVk(kForwardKey, true);
                    g_forwardDown = g_forwardUntil = false;
                    logger::Info("JumpCamTest: W let go at {:.2f} s ({})", t,
                                 dropped ? "Death dropped off the edge" : "no drop: NOT off the edge");
                }
            }
            const auto& presses = Cur().presses;
            if (g_press < static_cast<int>(presses.size()) && t >= presses[g_press].at && !g_down) {
                switch (presses[g_press].key) {
                    case Key::Jump: Tap(g_jumpKey, now); break;
                    case Key::Attack: Tap(g_attackKey, now); break;
                    case Key::Weapon: Tap(g_weaponKey, now); break;
                    case Key::Evade: Tap(g_evadeKey, now); break;
                    case Key::ForwardDown:
                    case Key::ForwardUntilDrop:
                        SendVk(kForwardKey, false);
                        g_forwardDown = true;
                        g_forwardUntil = presses[g_press].key == Key::ForwardUntilDrop;
                        break;
                    case Key::ForwardUp:
                        SendVk(kForwardKey, true);
                        g_forwardDown = false;
                        break;
                }
                ++g_press;
            }
            if (t < Cur().length) return;
            EndCase(false);
            return Next(now);
        }
        case Step::Done:
            return;
    }
}

bool ParseXyz(const char* s, float* out) {
    return std::sscanf(s, "%f,%f,%f", &out[0], &out[1], &out[2]) == 3;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_jumpcamtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[512]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) g_delay = std::fmax(0.0, std::fmin(1200.0, std::atof(s + 6)));
    if (const char* s = std::strstr(buf, "rounds=")) g_repeats = std::max(1, std::min(3, std::atoi(s + 7)));
    if (const char* s = std::strstr(buf, "shot=")) g_shotEvery = std::fmax(0.0, std::fmin(5.0, std::atof(s + 5)));
    if (const char* s = std::strstr(buf, "weaponkey=")) g_weaponKey = static_cast<int>(std::strtol(s + 10, nullptr, 0));
    if (const char* s = std::strstr(buf, "evadekey=")) g_evadeKey = static_cast<int>(std::strtol(s + 9, nullptr, 0));
    if (const char* s = std::strstr(buf, "heading=")) g_flagHeading = static_cast<float>(std::atof(s + 8));
    if (const char* s = std::strstr(buf, "ledge=")) {
        const char* e = s + 6;
        const char* slash = std::strchr(e, '/');
        if (slash && ParseXyz(slash + 1, g_ledgePos)) {
            g_ledgeRegion.assign(e, slash);
            if (const char* fc = std::strstr(buf, "ledgeface=")) g_haveLedge = ParseXyz(fc + 10, g_ledgeFace);
        }
    }
    const char* list = std::strstr(buf, "cases=");
    std::vector<int> cases;
    for (int i = 0; i < static_cast<int>(kCases.size()); ++i) {
        if (kCases[i].ledge && !g_haveLedge) continue;
        if (list) {
            const char* e = list + 6;
            size_t len = std::strcspn(e, "\r\n ");
            std::string names(e, len);
            if (("," + names + ",").find("," + std::string(kCases[i].name) + ",") == std::string::npos) continue;
        }
        cases.push_back(i);
    }
    // Flat-ground cases first (rounds x case x off / hold), then the ledge's (one travel).
    for (int pass = 0; pass < 2; ++pass)
        for (int rep = 0; rep < g_repeats; ++rep)
            for (int c : cases)
                if (kCases[c].ledge == (pass == 1))
                    for (int mode = 0; mode < 2; ++mode) g_plan.push_back({rep, c, mode});
    if (g_plan.empty()) return;
    g_csvPath = gameDir + L"DS2Fix_jumpcam.csv";
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("JumpCamTest: probe on, {} cases x 2 modes (off, hold) x {}{}", cases.size(), g_repeats,
                 g_haveLedge ? std::format(", ledge at {}/{:.0f},{:.0f},{:.0f}", g_ledgeRegion, g_ledgePos[0],
                                           g_ledgePos[1], g_ledgePos[2])
                             : std::string());
}
}  // namespace jumpcamtest
