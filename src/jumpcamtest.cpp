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
constexpr double kPress = 0.08, kSettle = 2.0, kShotsFor = 3.5;
constexpr float kFallHeight = 600.0f;

enum class Key { Jump, Attack, Weapon, Evade, ForwardDown, ForwardUp, Fall };
struct Press {
    double at;
    Key key;
};
struct Case {
    const char* name;
    double length;  // s recorded
    std::vector<Press> presses;
};
const std::vector<Case> kCases = {
    {"stand", 4.5, {{0.0, Key::Jump}}},
    {"run", 5.0, {{0.0, Key::ForwardDown}, {0.7, Key::Jump}, {1.6, Key::ForwardUp}}},
    {"double", 5.0, {{0.0, Key::Jump}, {0.35, Key::Jump}}},
    {"aircombo", 5.5, {{0.0, Key::Jump}, {0.3, Key::Attack}, {0.55, Key::Attack}, {0.8, Key::Attack}, {1.05, Key::Attack}}},
    {"slam", 5.5, {{0.0, Key::Jump}, {0.3, Key::Weapon}, {0.55, Key::Weapon}, {0.8, Key::Weapon}, {1.05, Key::Weapon}}},
    {"dodge", 4.0, {{0.0, Key::Evade}}},
    {"airdodge", 5.0, {{0.0, Key::Jump}, {0.3, Key::Evade}}},
    {"fall", 6.0, {{0.0, Key::Fall}}},
};
const char* kModes[] = {"off", "hold", "shake"};

enum class Step { WaitGameplay, Settle, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_t = 0, g_shotEvery = 0.25, g_nextShot = 0;
int g_repeats = 1, g_rep = 0, g_mode = 0, g_case = 0, g_press = 0, g_shot = 0;
std::vector<int> g_caseList;
int g_jumpKey = 0, g_attackKey = 0, g_weaponKey = 0, g_evadeKey = 0;
constexpr int kForwardKey = 'W';
bool g_forwardDown = false, g_down = false, g_wasHold = false, g_wasShake = false;
int g_downKey = 0;
double g_downAt = 0;
float g_home[3] = {};
std::wstring g_csvPath;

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

void ReleaseAll() {
    if (g_down) SendVk(g_downKey, true);
    g_down = false;
    if (g_forwardDown) SendVk(kForwardKey, true);
    g_forwardDown = false;
}

void Tap(int vk, double now) {
    if (!vk) return;
    SendVk(vk, false);
    g_down = true;
    g_downKey = vk;
    g_downAt = now;
}

void SetMode(int mode) {
    cam::SetJumpHold(mode >= 1);
    cam::SetLandingShakeSkip(mode >= 2);
}

void Finish(const char* why) {
    ReleaseAll();
    g_tracing.store(false);
    cam::SetTrace(nullptr);
    cam::AerialRecord(false);
    cam::SetJumpHold(g_wasHold);
    cam::SetLandingShakeSkip(g_wasShake);
    {
        std::lock_guard lock(g_csvMx);
        if (g_csv) std::fclose(g_csv);
        g_csv = nullptr;
    }
    logger::Info("JumpCamTest: RESULT {} ({} camera rows in DS2Fix_jumpcam.csv)", why, g_rows.load());
    g_step = Step::Done;
}

const Case& Cur() { return kCases[g_caseList[g_case]]; }

void StartSettle(double now) {
    g_step = Step::Settle;
    g_t = now;
    SetMode(g_mode);
    fixes::devtools::Queue(std::format("pos={:.0f},{:.0f},{:.0f}", g_home[0], g_home[1], g_home[2]));
}

// Next case / mode / repetition; false when all ran.
bool Advance() {
    if (++g_case < static_cast<int>(g_caseList.size())) return true;
    g_case = 0;
    if (++g_mode < 3) return true;
    g_mode = 0;
    return ++g_rep < g_repeats;
}

void EndCase(bool dropped) {
    ReleaseAll();
    g_tracing.store(false);
    cam::AerialStats s = cam::AerialResult();
    cam::AerialRecord(false);
    logger::Info("JumpCamTest: case {} {} {} {}: {} held updates, {} holds, {} landings, {} landing shakes skipped",
                 g_rep + 1, kModes[g_mode], Cur().name, dropped ? "DROPPED (left gameplay), runs again" : "done",
                 s.holdFrames, s.holds, s.landings, s.landShakesSkipped);
    for (int i = 0; i < s.moveCount; ++i)
        logger::Info("JumpCamTest:   move {}: {} (flags {:#06x}, {} frames)", i, s.moves[i].name, s.moves[i].flags,
                     s.moves[i].frames);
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
            bool idle = !fixes::devtools::ProbeRunning() && !fixes::devtools::Pending() &&
                        fixes::devtools::Busy().empty();  // the launch's goto etc. done
            if (!g_steady.Update(playing && idle && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay)) return;
            std::string world;
            if (!fixes::devtools::Where(world, g_home)) return;
            g_jumpKey = fixes::keybinds::GameplayInput(kCmdJump);
            g_attackKey = fixes::keybinds::GameplayInput(kCmdAttack);
            if (!g_weaponKey) g_weaponKey = fixes::keybinds::GameplayInput(kCmdPower);
            if (!g_evadeKey) g_evadeKey = fixes::keybinds::GameplayInput(kCmdEvade);
            logger::Info("JumpCamTest: keys (VK) jump {:#x}, attack {:#x}, secondary {:#x}, evade {:#x}; home {} "
                         "{:.0f},{:.0f},{:.0f}; {} cases x 3 modes x {}",
                         g_jumpKey, g_attackKey, g_weaponKey, g_evadeKey, world, g_home[0], g_home[1], g_home[2],
                         g_caseList.size(), g_repeats);
            if (!g_jumpKey) return Finish("SKIP no jump key");
            g_wasHold = cam::JumpHoldEnabled();
            g_wasShake = cam::LandingShakeSkip();
            {
                std::lock_guard lock(g_csvMx);
                g_csv = _wfopen(g_csvPath.c_str(), L"w");
                if (g_csv)
                    std::fputs("rep,mode,case,t,gx,gy,gz,gpitch,hx,hy,hz,hpitch,yaw,fx,fy,fz,holding,releasing,move\n",
                               g_csv);
            }
            if (!g_csv) return Finish("SKIP could not write DS2Fix_jumpcam.csv");
            cam::SetTrace(&OnTrace);
            StartSettle(now);
            return;
        }
        case Step::Settle:
            if (!playing) {
                g_t = now;
                return;
            }
            if (now - g_t < kSettle || fixes::devtools::Pending() || !fixes::devtools::Busy().empty()) return;
            std::snprintf(g_tag, sizeof g_tag, "%d,%s,%s", g_rep + 1, kModes[g_mode], Cur().name);
            cam::AerialRecord(true);
            g_caseT0.store(now);
            g_t = now;
            g_press = 0;
            g_shot = 0;
            g_nextShot = now;
            g_move.store(-1);
            g_tracing.store(true);
            g_step = Step::Run;
            logger::Info("JumpCamTest: case {} {} {} starts", g_rep + 1, kModes[g_mode], Cur().name);
            return;
        case Step::Run: {
            double t = now - g_t;
            if (!playing) {
                EndCase(true);
                return StartSettle(now);
            }
            g_move.store(cam::AerialResult().current, std::memory_order_relaxed);
            if (g_rep == 0 && g_shotEvery > 0 && t <= kShotsFor && now >= g_nextShot) {
                g_nextShot += g_shotEvery;
                logger::Info("JumpCamTest: SHOT {}_{}_{}_{:02} t={:.2f}", g_rep + 1, kModes[g_mode], Cur().name,
                             g_shot++, t);
            }
            const auto& presses = Cur().presses;
            if (g_press < static_cast<int>(presses.size()) && t >= presses[g_press].at && !g_down) {
                switch (presses[g_press].key) {
                    case Key::Jump: Tap(g_jumpKey, now); break;
                    case Key::Attack: Tap(g_attackKey, now); break;
                    case Key::Weapon: Tap(g_weaponKey, now); break;
                    case Key::Evade: Tap(g_evadeKey, now); break;
                    case Key::ForwardDown:
                        SendVk(kForwardKey, false);
                        g_forwardDown = true;
                        break;
                    case Key::ForwardUp:
                        SendVk(kForwardKey, true);
                        g_forwardDown = false;
                        break;
                    case Key::Fall:
                        fixes::devtools::Queue(std::format("pos={:.0f},{:.0f},{:.0f}", g_home[0], g_home[1],
                                                           g_home[2] + kFallHeight));
                        break;
                }
                ++g_press;
            }
            if (t < Cur().length) return;
            EndCase(false);
            if (!Advance()) return Finish("DONE");
            return StartSettle(now);
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_jumpcamtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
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
    const char* list = std::strstr(buf, "cases=");
    for (int i = 0; i < static_cast<int>(kCases.size()); ++i) {
        if (list) {
            const char* e = list + 6;
            size_t len = std::strcspn(e, "\r\n ");
            std::string cases(e, len);
            if (("," + cases + ",").find("," + std::string(kCases[i].name) + ",") == std::string::npos) continue;
        }
        g_caseList.push_back(i);
    }
    if (g_caseList.empty()) return;
    g_csvPath = gameDir + L"DS2Fix_jumpcam.csv";
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("JumpCamTest: probe on, {} cases x 3 modes (off, hold, hold + skip landing shake) x {}",
                 g_caseList.size(), g_repeats);
}
}  // namespace jumpcamtest
