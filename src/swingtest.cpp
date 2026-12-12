// Deathgrip swing probe (see swingtest.h).
#include "swingtest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "fixes/camera.h"
#include "fixes/cheats.h"
#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace swingtest {
namespace {
using HeadingOf_t = float(__fastcall*)(const float* dir);
using TargetPos_t = float*(__fastcall*)(const void* record, float* out);
using SetPos_t = void(__fastcall*)(void*, const float*);
using GetPos_t = float*(__fastcall*)(void*, float*);
using SetHeading_t = void(__fastcall*)(void*, float);
using GetHeading_t = float(__fastcall*)(void*);
using LayerOverlap_t = int(__fastcall*)(void* world, int layer, float radius, const float* centre, void* out, int max,
                                        bool flag);

constexpr int kSetPosSlot = 0x68, kGetPosSlot = 0x70;           // WorldObject vtable
constexpr int kGetHeadingSlot = 0x268, kSetHeadingSlot = 0x270;  // Character vtable
constexpr int kRecordOff = 0x4A0;  // Deathgrip gear: target record (type first)
constexpr int kCmdForward = 0x00, kCmdBack = 0x01, kCmdJump = 0x04, kCmdGearUse = 0x1B;
constexpr int kMaxCaps = 6, kMaxNubs = 16;

HeadingOf_t g_headingOf = nullptr;
TargetPos_t g_targetPos = nullptr;
LayerOverlap_t g_overlap = nullptr;

template <class T>
T Read(const void* base, int off, T fallback = T{}) {
    if (!base) return fallback;
    __try {
        return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}
bool Pos(void* obj, float out[3]) {
    if (!obj) return false;
    float buf[4] = {};
    __try {
        float* p = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(obj))[kGetPosSlot / 8])(obj, buf);
        if (!p) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool SetPos(void* obj, const float p[3]) {
    float v[4] = {p[0], p[1], p[2], 0};
    __try {
        reinterpret_cast<SetPos_t>((*reinterpret_cast<void***>(obj))[kSetPosSlot / 8])(obj, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Turns the character to face (x, y) of `to` from `from`; returns the heading set (NAN if not).
float Face(void* chr, const float from[3], const float to[3]) {
    if (!g_headingOf) return NAN;
    float dir[4] = {to[0] - from[0], to[1] - from[1], 0, 0};
    __try {
        float h = g_headingOf(dir);
        reinterpret_cast<SetHeading_t>((*reinterpret_cast<void***>(chr))[kSetHeadingSlot / 8])(chr, h);
        return reinterpret_cast<GetHeading_t>((*reinterpret_cast<void***>(chr))[kGetHeadingSlot / 8])(chr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}
float Heading(void* chr) {
    __try {
        return reinterpret_cast<GetHeading_t>((*reinterpret_cast<void***>(chr))[kGetHeadingSlot / 8])(chr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}
// The Deathgrip target: type, valid, position (false: no gear).
bool Target(int& type, bool& valid, float pos[3]) {
    void* gear = nullptr;
    if (!fixes::gearscroll::DeathgripTarget(&gear, &type, &valid) || !gear) return false;
    pos[0] = pos[1] = pos[2] = NAN;
    if (type && g_targetPos) {
        alignas(16) float buf[4] = {};  // the game stores it with movdqa (a misaligned buffer faults)
        __try {
            float* p = g_targetPos(static_cast<char*>(gear) + kRecordOff, buf);
            if (p) pos[0] = p[0], pos[1] = p[1], pos[2] = p[2];
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return true;
}
float Dist(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
bool StartsWith(const char* s, const char* p) { return std::strncmp(s, p, std::strlen(p)) == 0; }
bool HookState(const char* s) {
    return StartsWith(s, "GhostHook") || StartsWith(s, "Ghosthook") || std::strstr(s, "BeamNub") != nullptr;
}
bool BusyState(const char* s) {  // zipping / grabbing: no new click
    return StartsWith(s, "GhostHook - Zip") || StartsWith(s, "GhostHook - Grab") || std::strstr(s, "Grab Ceiling");
}

float CamYaw() {
    float y = NAN, pitch = 0;
    if (!fixes::camera::GameView(y, pitch)) return NAN;
    return y;
}
float AngleDiff(float a, float b) {
    float d = std::fmod(a - b, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}
void MouseMoveX(long dx) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    in.mi.dx = dx;
    input::Send(in);
}

void SendVk(int vk, bool up) {
    if (!vk) return;
    INPUT in{};
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) {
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

// ---- options
double g_delay = 3, g_click = 0.3, g_runtime = 6;
double g_caps[kMaxCaps] = {60, 20, -1};  // -1 = alternating
int g_numCaps = 3, g_runs = 2, g_altFrames = 3;
double g_altLow = 20, g_altHigh = 40;
float g_place[3] = {}, g_face[3] = {};
bool g_haveFace = false, g_mash = false;
int g_forwardMode = 0;  // 0 never, 1 always, 2 each cap without then with
bool g_forward = false;  // this try
float g_nubs[kMaxNubs][3] = {};
int g_numNubs = 0;
// `hitch=<ms>[,<ms>...]` + `hitchat=zip|pregrab|grab|jump|wallrun[,...]`: one long frame (a Sleep on the game thread)
// per try, at the first frame that matches the try's moment; try n uses hitch n % count and moment (n / count) % count.
constexpr int kMaxHitch = 8;
enum class Moment { Zip, PreGrab, Grab, Jump, WallRun, Air, Fall };
int g_hitchMs[kMaxHitch] = {}, g_numHitch = 0;
Moment g_moments[kMaxHitch] = {}, g_moment = Moment::Zip;
int g_numMoments = 0;
float g_preGrab = 220;   // `pregrab=<units>`: the "pregrab" moment = zipping with the target this close
int g_tryHitch = 0;      // this try's hitch (ms; 0 = none) and whether it happened
bool g_hitchDone = false;
int g_hitchNth = 1, g_hitchSeen = 0;  // `hitchnth=<n>`: at the n-th occurrence (e.g. 3 = the third hook's jump)
int g_momentFrames = 0;  // frames in the current state (for "3rd frame of" moments)
// `pad=1`: a virtual XInput pad (input::SetFakePad) instead of the keyboard / mouse: left stick for Forward
// (`padstick=<0..1>`, default 1) and `padgear=rt|lt|rb|lb|a|b|x|y` (default rt, the game's) for the gear button.
bool g_pad = false;
float g_padStick = 1;
WORD g_padButton = XINPUT_GAMEPAD_RIGHT_SHOULDER;
int g_padTrigger = 0;  // 1 = left trigger, 2 = right trigger as the gear button
bool g_padFwd = false, g_padGear = false;
SHORT g_padRX = 0;  // right stick X: turns the camera in pad mode (the game ignores the mouse then)
std::wstring g_flagPath;
double g_rearmT = 0;
// `jumpat=<s>[,<s>..]`: press Jump that long into each try (run at a wall: a wall run; a second time: double jump)
constexpr int kMaxJumps = 4;
double g_jumpAts[kMaxJumps] = {};
int g_numJumps = 0, g_jumpKey = 0, g_jumpFrames = 0;
bool g_logAll = false;
// `stopafter=<n>`: no more gear presses once n hooks were grabbed (a press with no hook in reach halts Death in the
// air: `GhostHook - Grab Air` -> `Grab Air Miss` -> Fall, so mashing past the last hook drops him).
int g_stopAfter = 0;
// `polejump=<s>`: press Jump once that long after Death got onto a climbable pole / pillar (RN02a: the pillars between
// hooks 3 and 4 and after hook 7); Forward stays as the try has it. Between tries Death is taken off a pole with Jump
// presses before the teleport (a teleport while on a pole leaves him in `PoleClimb Idle` in mid air, deaf to Jump).
double g_poleJump = 0, g_poleT = 0;
bool g_poleJumped = false;
int g_poles = 0, g_capPoles[kMaxCaps] = {};
int g_grabsSincePole = 0;
// `rest=x,y,z`: before each try Death is put there (on the ground) and the try waits until he has stood out of every
// jump / fall / hook / traversal state for 0.5 s, so no state of the last try carries over into the teleport to `place`.
float g_rest[3] = {};
bool g_haveRest = false, g_restPlaced = false, g_restDone = false;
double g_restT = 0, g_restOk = 0;  // `stopafter` counts the hooks since the last pole catch (presses go on after a pillar)  // `logall=1`: a line per frame in every state (jumps, falls, ledges), not only traversal ones
// `scan=<radius>` (+ `scanlayer=<n>[,..]`, default 0x16 = the wall-run query's layer; `scanat=x,y,z`, default Death's
// position): one overlap query per layer when the round starts; logs every object found (type, point, normal).
float g_scanRadius = 0, g_scanAt[3] = {}, g_scanStep = 0, g_scanZ[8] = {0, 300, 600};
int g_numScanZ = 3;
bool g_haveScanAt = false;
int g_scanLayers[8] = {}, g_numScanLayers = 0;
// Per-try movement measures (jumps, wall runs, ledges) for rounds without hooks.
struct Measure {
    bool takeoff = false, landed = false, wall = false, wallDone = false;
    float t0[3] = {}, land[3] = {}, apexZ = -1e9f, wallIn[3] = {}, wallOut[3] = {}, wallMaxZ = -1e9f;
    double takeoffT = 0, landT = 0, wallT = 0;
    int ledges = 0, wallRuns = 0;
    std::string wallExit;
};
Measure g_m;
struct CapSum {
    int n = 0, jumps = 0, walls = 0, ledges = 0;
    double rise = 0, dist = 0, air = 0, wallRise = 0, wallTime = 0, wallDist = 0;
};
CapSum g_sums[kMaxCaps];
double g_settleT = 0;     // time spent waiting for Death to leave a hook / wall run state before a try

const char* MomentName(Moment m) {
    switch (m) {
        case Moment::Zip: return "mid-zip";
        case Moment::PreGrab: return "before the grab switch";
        case Moment::Grab: return "at the hook grab";
        case Moment::Jump: return "in the ceiling jump";
        case Moment::WallRun: return "in the wall run";
        case Moment::Air: return "in the jump";
        case Moment::Fall: return "in the fall";
    }
    return "?";
}
void PushPad() {
    XINPUT_GAMEPAD g{};
    g.sThumbLY = g_padFwd ? static_cast<SHORT>(32767 * g_padStick) : 0;
    g.sThumbRX = g_padRX;
    if (g_padGear) {
        if (g_padTrigger == 1) g.bLeftTrigger = 255;
        else if (g_padTrigger == 2) g.bRightTrigger = 255;
        else g.wButtons = g_padButton;
    }
    input::SetFakePad(&g);
}

// Turns the camera by `v` mouse counts (keyboard / mouse), or holds the pad's right stick that way (pad: |v| 1..80
// -> just past the dead zone .. full); 0 lets the stick go.
void TurnCamera(long v) {
    if (!g_pad) {
        if (v && input::IsGameActive()) MouseMoveX(v);
        return;
    }
    long rx = v == 0 ? 0 : (v > 0 ? 1 : -1) * std::min(32767L, 9000L + std::labs(v) * 300L);
    if (rx != g_padRX) g_padRX = static_cast<SHORT>(rx), PushPad();
}

// ---- run state (game thread)
enum class Step { Wait, Align, Run, Done };
Step g_step = Step::Wait;
int g_cap = 0, g_run = 0, g_gearKey = 0, g_fwdKey = 0, g_backKey = 0;
bool g_tap = false;     // `tap=1`: the gear button pressed and let go in the same frame (short-press checks)
int g_poleStick = 0;    // `polestick=back|fwd` (1 / 2): that key held with the pole jump (keyboard only)
bool g_poleStickHeld = false;
int PoleKey() { return g_poleStick == 1 ? g_backKey : g_fwdKey; }
double g_played = 0, g_t = 0, g_last = 0, g_lastClick = -10;
int g_clickFrames = 0;  // > 0: gear key held for that many more frames
double g_alignT = 0;     // camera alignment: time spent, last yaw and the mouse step sign learned
float g_alignLast = NAN;
long g_alignDir = 1;
bool g_alignKnown = false;
float g_camOff = 0;      // `camoff=<deg>`: the camera that many degrees off the swing direction
bool g_align = false;    // `camera=1`: turn the camera along place -> face before each try (mouse)
uint64_t g_frames = 0;
bool g_altHighNow = false;
char g_state[96] = "";
std::string g_chain;
int g_clicks = 0, g_zips = 0, g_grabs = 0, g_zipOther = 0, g_wallRuns = 0;
bool g_grabbed[kMaxNubs] = {};
float g_minDist = 1e9f;
int g_capGrabs[kMaxCaps] = {}, g_capTries[kMaxCaps] = {}, g_capZips[kMaxCaps] = {}, g_capWall[kMaxCaps] = {};
std::string g_capChains[kMaxCaps];
float g_prev[3] = {};  // last frame's position (per-frame move and speed)
bool g_prevOk = false;
char g_lastBuf[1024] = "";  // the round's options (scan-only rounds have no place=)
bool Parse(const char* buf);
bool ReadFlag(char* buf, size_t size);

std::string CapName(double c) {
    char b[48];
    if (c < 0) std::snprintf(b, sizeof b, "alternating %.0f/%.0f fps", g_altLow, g_altHigh);
    else if (c == 0) std::snprintf(b, sizeof b, "uncapped");
    else std::snprintf(b, sizeof b, "%.0f fps", c);
    return b;
}
int NearestNub(const float p[3], float& d) {
    int best = -1;
    d = 1e9f;
    for (int i = 0; i < g_numNubs; ++i) {
        float x = Dist(p, g_nubs[i]);
        if (x < d) d = x, best = i;
    }
    return best;
}

void Forward(bool down);
void Gear(bool down);
void MeasureEnd(const float p[3]);
void ApplyCap() {
    double c = g_caps[g_cap];
    if (c < 0) fixes::framelimiter::SetTestGameplayCap(g_altHighNow ? g_altHigh : g_altLow);
    else fixes::framelimiter::SetTestGameplayCap(c);
}

float FaceYaw() {
    const float* f = g_haveFace ? g_face : (g_numNubs ? g_nubs[0] : g_place);
    return std::atan2(f[1] - g_place[1], f[0] - g_place[0]) * 57.29578f;
}

void Forward(bool down) {
    if (g_pad) g_padFwd = down, PushPad();
    else SendVk(g_fwdKey, !down);
}
void Gear(bool down) {
    if (g_pad) g_padGear = down, PushPad();
    else SendVk(g_gearKey, !down);
}
void Jump(bool down) {
    if (g_pad) {
        XINPUT_GAMEPAD g{};
        g.sThumbLY = g_padFwd ? static_cast<SHORT>(32767 * g_padStick) : 0;
        g.wButtons = static_cast<WORD>((down ? XINPUT_GAMEPAD_A : 0) | (g_padGear && !g_padTrigger ? g_padButton : 0));
        input::SetFakePad(&g);
    } else {
        SendVk(g_jumpKey, !down);
    }
}

void StartRun(void* chr) {
    g_t = 0, g_lastClick = -10, g_clickFrames = 0, g_frames = 0;
    g_state[0] = 0;
    g_chain.clear();
    g_clicks = g_zips = g_grabs = g_zipOther = g_wallRuns = 0;
    std::memset(g_grabbed, 0, sizeof g_grabbed);
    g_minDist = 1e9f;
    g_altHighNow = false;
    g_hitchDone = false, g_momentFrames = 0, g_prevOk = false, g_jumpFrames = 0, g_hitchSeen = 0;
    g_poleT = 0, g_poleJumped = false, g_poles = 0, g_grabsSincePole = 0;
    g_m = Measure{};
    g_tryHitch = g_numHitch ? g_hitchMs[g_run % g_numHitch] : 0;
    if (g_numMoments) g_moment = g_moments[(g_numHitch ? g_run / g_numHitch : g_run) % g_numMoments];
    ApplyCap();
    bool placed = SetPos(chr, g_place);
    float h = Face(chr, g_place, g_haveFace ? g_face : (g_numNubs ? g_nubs[0] : g_place));
    g_forward = g_forwardMode == 1 || (g_forwardMode == 2 && g_run >= g_runs / 2);
    if (g_forward) Forward(true);
    logger::Info("SwingTest: try {} of {} at {}: Death put at ({:.0f}, {:.0f}, {:.0f}) {}, heading {:.1f}, camera yaw "
                 "{:.0f} (along the swing {:.0f}){}{}{}",
                 g_run + 1, g_runs, CapName(g_caps[g_cap]), g_place[0], g_place[1], g_place[2],
                 placed ? "" : "(setPosition FAILED)", h, CamYaw(), FaceYaw(), g_forward ? ", holding Forward" : "",
                 g_pad ? " (virtual pad)" : "",
                 g_tryHitch ? std::format(", one {} ms frame {}", g_tryHitch, MomentName(g_moment)) : std::string());
}

void Finish() {
    fixes::framelimiter::SetTestGameplayCap(-1);
    if (g_clickFrames > 0) Gear(false);
    if (g_pad) g_padFwd = g_padGear = false, PushPad();  // stays plugged in (the game only sees pads it found at start)
    g_step = Step::Done;
    g_rearmT = 0;
    std::string why;
    bool ok = true;
    for (int i = 0; i < g_numCaps; ++i) {
        char b[200];
        std::snprintf(b, sizeof b, "%s%s: %d nub grab(s) in %d tries, %d zip(s), %d wall run(s), %d pole catch(es)",
                      i ? "; " : "", CapName(g_caps[i]).c_str(), g_capGrabs[i], g_capTries[i], g_capZips[i],
                      g_capWall[i], g_capPoles[i]);
        why += b;
        if (i && g_capGrabs[i] < g_capGrabs[0]) ok = false;
    }
    for (int i = 0; i < g_numCaps; ++i)
        logger::Info("SwingTest: chains at {}: {}", CapName(g_caps[i]), g_capChains[i]);
    if (!g_numNubs) {  // a movement round (jumps, wall runs, ledges): compare the measures between the caps
        std::string mw;
        bool same = true, any = false;
        auto avg = [](double v, int n) { return n ? v / n : 0.0; };
        const CapSum& a = g_sums[0];
        for (int i = 0; i < g_numCaps; ++i) {
            const CapSum& c = g_sums[i];
            logger::Info("SwingTest: measures at {}: {} tries; {} jump(s) landed: apex {:.0f}, distance {:.0f}, air "
                         "{:.2f} s (averages); {} wall run(s): up {:.0f}, along {:.0f}, {:.2f} s; {} ledge grab state(s)",
                         CapName(g_caps[i]), c.n, c.jumps, avg(c.rise, c.jumps), avg(c.dist, c.jumps),
                         avg(c.air, c.jumps), c.walls, avg(c.wallRise, c.walls), avg(c.wallDist, c.walls),
                         avg(c.wallTime, c.walls), c.ledges);
            any = any || c.jumps || c.walls || c.ledges;
            if (!i) continue;
            auto off = [](double x, double ref) { return std::fabs(x - ref) > 0.1 * std::fabs(ref) + 10; };
            if (c.jumps != a.jumps || c.walls != a.walls || c.ledges != a.ledges) same = false;
            if (c.jumps && a.jumps && (off(avg(c.rise, c.jumps), avg(a.rise, a.jumps)) ||
                                       off(avg(c.dist, c.jumps), avg(a.dist, a.jumps))))
                same = false;
            if (c.walls && a.walls && (off(avg(c.wallRise, c.walls), avg(a.wallRise, a.walls)) ||
                                       off(avg(c.wallDist, c.walls), avg(a.wallDist, a.walls))))
                same = false;
        }
        if (!any) logger::Info("SwingTest: RESULT SKIP no jump, wall run or ledge grab in any try");
        else logger::Info("SwingTest: RESULT {} movement {} at every cap (counts equal, averages within 10%)",
                          same ? "PASS" : "FAIL", same ? "the same" : "NOT the same");
        return;
    }
    if (!g_capGrabs[0]) logger::Info("SwingTest: RESULT SKIP no nub grabbed at the first cap ({})", why);
    else logger::Info("SwingTest: RESULT {} {}", ok ? "PASS" : "FAIL", why);
}

void EndRun(const char* why, const float p[3]) {
    if (g_forward) Forward(false);
    if (g_clickFrames > 0) Gear(false), g_clickFrames = 0;
    if (g_jumpFrames > 0) Jump(false), g_jumpFrames = 0;
    if (g_poleStickHeld) SendVk(PoleKey(), true), g_poleStickHeld = false;
    std::string grabbed;
    for (int i = 0; i < g_numNubs; ++i)
        if (g_grabbed[i]) grabbed += (grabbed.empty() ? "" : ",") + std::to_string(i + 1);
    logger::Info("SwingTest: try {} at {} ended ({}) at ({:.0f}, {:.0f}, {:.0f}) after {:.2f} s, {} frames: {} click(s), "
                 "{} zip(s), {} nub grab(s) [nubs {}], {} zip(s) ended without a grab, {} wall run(s), {} pole "
                 "catch(es), closest to a nub {:.0f}; states: {}",
                 g_run + 1, CapName(g_caps[g_cap]), why, p[0], p[1], p[2], g_t, g_frames, g_clicks, g_zips, g_grabs,
                 grabbed.empty() ? "none" : grabbed, g_zipOther, g_wallRuns, g_poles, g_minDist, g_chain);
    MeasureEnd(p);
    if (g_tryHitch)
        logger::Info("SwingTest: try {} at {}: {} ms frame {} {}", g_run + 1, CapName(g_caps[g_cap]), g_tryHitch,
                     MomentName(g_moment), g_hitchDone ? "injected" : "NOT injected (the moment never came)");
    g_capGrabs[g_cap] += g_grabs;
    g_capZips[g_cap] += g_zips;
    g_capWall[g_cap] += g_wallRuns;
    g_capPoles[g_cap] += g_poles;
    ++g_capTries[g_cap];
    g_capChains[g_cap] += (g_capChains[g_cap].empty() ? "" : " || ") + g_chain;
    if (++g_run >= g_runs) {
        g_run = 0;
        if (++g_cap >= g_numCaps) return Finish();
    }
    void* chr = fixes::cheats::dev::Player();
    g_step = Step::Align;  // settles (and turns the camera with camera=1) before the next try
    g_alignT = 0, g_alignLast = NAN, g_settleT = 0;
    g_restPlaced = g_restDone = false, g_restT = g_restOk = 0;
    fixes::framelimiter::SetTestGameplayCap(60);
    char cur[96] = "";
    if (chr) fixes::cutsceneskip::MoveStateNameOf(chr, cur, sizeof cur);
    if (chr && !std::strstr(cur, "Pole")) SetPos(chr, g_place);  // on a pole: Align jumps him off first
}

// `scan=`: what the wall-run query (layer 0x16) and other layers find around a spot. Logs each object once: its type
// word (+0x50; the wall run accepts 0 and 5), byte +0x53, the result's point (+0x20) and normal (+0x40). A wall the
// wall run takes has a normal with z in (-0.05, 0.25) (0x1404B9B78).
struct ScanRec {
    uint8_t raw[0x50];
};
int ScanLayer(void* world, int layer, float radius, const float c[3], ScanRec* out, int max) {
    float centre[4] = {c[0], c[1], c[2], 0};
    __try {
        return g_overlap(world, layer, radius, centre, out, max, false);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
void Scan(void* chr) {
    float c[3] = {};
    if (g_haveScanAt) c[0] = g_scanAt[0], c[1] = g_scanAt[1], c[2] = g_scanAt[2];
    else if (!Pos(chr, c)) return;
    void* world = Read<void*>(chr, 0x58);
    if (!g_overlap || !world) {
        logger::Info("SwingTest: scan: {} (world {})", g_overlap ? "no world" : "query helper MISSING", world);
        return;
    }
    constexpr int kMax = 40, kObjs = 96;
    static ScanRec recs[kMax];
    struct Obj {
        void* p;
        int hits, walls;
        float lo[3], hi[3], wallPt[3], wallN[3];
    };
    static Obj objs[kObjs];
    for (int li = 0; li < g_numScanLayers; ++li) {
        int nObj = 0, queries = 0, total = 0;
        // `scanstep=<units>`: a grid of small spheres (radius 0.75 step) over the square +-radius around the centre at
        // `scanz` heights (default 0, 300, 600 above it); without it one sphere of the whole radius (40 hits at most).
        float step = g_scanStep > 0 ? g_scanStep : g_scanRadius * 2;
        float r = g_scanStep > 0 ? g_scanStep * 0.75f : g_scanRadius;
        int half = g_scanStep > 0 ? static_cast<int>(g_scanRadius / step) : 0;
        for (int zi = 0; zi < g_numScanZ; ++zi)
            for (int ix = -half; ix <= half; ++ix)
                for (int iy = -half; iy <= half; ++iy) {
                    float q[3] = {c[0] + ix * step, c[1] + iy * step, c[2] + g_scanZ[zi]};
                    std::memset(recs, 0, sizeof recs);
                    int n = ScanLayer(world, g_scanLayers[li], r, q, recs, kMax);
                    ++queries;
                    for (int i = 0; i < n && i < kMax; ++i) {
                        const uint8_t* rr = recs[i].raw;
                        const float* f = reinterpret_cast<const float*>(rr);
                        void* obj = Read<void*>(rr, 0);
                        ++total;
                        int k = 0;
                        while (k < nObj && objs[k].p != obj) ++k;
                        if (k == nObj) {
                            if (nObj == kObjs) continue;
                            objs[nObj++] = Obj{obj, 0, 0, {f[8], f[9], f[10]}, {f[8], f[9], f[10]}, {}, {}};
                        }
                        Obj& o = objs[k];
                        ++o.hits;
                        for (int j = 0; j < 3; ++j) o.lo[j] = std::min(o.lo[j], f[8 + j]), o.hi[j] = std::max(o.hi[j], f[8 + j]);
                        if (f[18] > -0.05f && f[18] < 0.25f) {  // a wall the wall run takes (0x1404B9B78)
                            if (!o.walls) std::memcpy(o.wallPt, f + 8, 12), std::memcpy(o.wallN, f + 16, 12);
                            ++o.walls;
                        }
                    }
                }
        logger::Info("SwingTest: scan layer {:#x} at ({:.0f}, {:.0f}, {:.0f}): {} queries (radius {:.0f}), {} hit(s), {} "
                     "object(s)", g_scanLayers[li], c[0], c[1], c[2], queries, r, total, nObj);
        for (int k = 0; k < nObj; ++k) {
            const Obj& o = objs[k];
            logger::Info("SwingTest:   obj {} type {} b53 {} +8C {:.2f}: {} hit(s) in ({:.0f}..{:.0f}, {:.0f}..{:.0f}, "
                         "{:.0f}..{:.0f}); {} on steep faces, first at ({:.0f}, {:.0f}, {:.0f}) normal ({:.2f}, {:.2f}, "
                         "{:.2f})",
                         o.p, Read<uint16_t>(o.p, 0x50, 0xFFFF), Read<uint8_t>(o.p, 0x53, 0xFF), Read<float>(o.p, 0x8C, NAN),
                         o.hits, o.lo[0], o.hi[0], o.lo[1], o.hi[1], o.lo[2], o.hi[2], o.walls, o.wallPt[0], o.wallPt[1],
                         o.wallPt[2], o.wallN[0], o.wallN[1], o.wallN[2]);
        }
    }
}

// Per-frame movement measures (takeoff, apex, landing, wall run, ledge grabs).
bool WallState(const char* s) { return std::strstr(s, "WallRun") && !std::strstr(s, "BeamNub"); }
bool AirState(const char* s) {
    return (std::strstr(s, "Jump") || std::strstr(s, "Fall")) && !std::strstr(s, "Land") && !HookState(s);
}
void MeasureFrame(const char* st, bool changed, const float p[3], double gdt) {
    Measure& m = g_m;
    if (changed && std::strstr(st, "Ledge")) ++m.ledges;
    if (!m.takeoff && std::strstr(st, "Jump") && !HookState(st)) {
        m.takeoff = true, m.takeoffT = g_t;
        m.t0[0] = p[0], m.t0[1] = p[1], m.t0[2] = p[2];
    }
    if (m.takeoff && !m.landed) {
        m.apexZ = std::max(m.apexZ, p[2]);
        bool ground = std::strstr(st, "Land") || (!AirState(st) && !WallState(st) && !HookState(st) &&
                                                   !std::strstr(st, "Traversal") && !std::strstr(st, "Ledge") &&
                                                   !std::strstr(st, "Climb") && !std::strstr(st, "Grab"));
        if (changed && ground) {
            m.landed = true, m.landT = g_t;
            m.land[0] = p[0], m.land[1] = p[1], m.land[2] = p[2];
        }
    }
    if (WallState(st)) {
        if (changed && (!m.wall || m.wallDone)) ++m.wallRuns;
        if (!m.wall) {
            m.wall = true;
            m.wallIn[0] = p[0], m.wallIn[1] = p[1], m.wallIn[2] = p[2];
        }
        if (!m.wallDone) m.wallMaxZ = std::max(m.wallMaxZ, p[2]), m.wallT += gdt;
    } else if (m.wall && !m.wallDone) {
        m.wallDone = true;
        m.wallOut[0] = p[0], m.wallOut[1] = p[1], m.wallOut[2] = p[2];
        m.wallExit = st;
    }
}
void MeasureEnd(const float p[3]) {
    Measure& m = g_m;
    CapSum& c = g_sums[g_cap];
    ++c.n;
    std::string line = std::format("SwingTest: measure try {} at {}:", g_run + 1, CapName(g_caps[g_cap]));
    if (m.takeoff) {
        line += std::format(" takeoff +{:.2f} s at ({:.0f}, {:.0f}, {:.0f}), apex +{:.0f}", m.takeoffT, m.t0[0], m.t0[1],
                            m.t0[2], m.apexZ - m.t0[2]);
        if (m.landed) {
            float d = std::hypot(m.land[0] - m.t0[0], m.land[1] - m.t0[1]);
            line += std::format(", landed after {:.2f} s at ({:.0f}, {:.0f}, {:.0f}) {:.0f} away (height {:+.0f})",
                                m.landT - m.takeoffT, m.land[0], m.land[1], m.land[2], d, m.land[2] - m.t0[2]);
            ++c.jumps, c.rise += m.apexZ - m.t0[2], c.dist += d, c.air += m.landT - m.takeoffT;
        } else {
            line += ", not landed";
        }
    } else {
        line += " no jump";
    }
    if (m.wall) {
        const float* out = m.wallDone ? m.wallOut : p;
        float h = std::hypot(out[0] - m.wallIn[0], out[1] - m.wallIn[1]);
        line += std::format("; wall run(s) {}: first in at ({:.0f}, {:.0f}, {:.0f}), up {:.0f} in {:.2f} s, along {:.0f}, "
                            "out to '{}' at ({:.0f}, {:.0f}, {:.0f})",
                            m.wallRuns, m.wallIn[0], m.wallIn[1], m.wallIn[2], m.wallMaxZ - m.wallIn[2], m.wallT, h,
                            m.wallDone ? m.wallExit : std::string("(still on the wall)"), out[0], out[1], out[2]);
        ++c.walls, c.wallRise += m.wallMaxZ - m.wallIn[2], c.wallTime += m.wallT, c.wallDist += h;
    }
    if (m.ledges) line += std::format("; ledge grab state(s) {}", m.ledges);
    c.ledges += m.ledges;
    line += std::format("; end ({:.0f}, {:.0f}, {:.0f})", p[0], p[1], p[2]);
    logger::Info("{}", line);
}

void OnTick() {
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (g_step == Step::Done) {
        // A new DS2Fix_swingtest dropped into the game folder mid-session starts another round with its options.
        g_rearmT += dt;
        if (g_rearmT < 1) return;
        g_rearmT = 0;
        char buf[1024];
        if (!ReadFlag(buf, sizeof buf)) return;
        if (!Parse(buf)) {
            logger::Info("SwingTest: RESULT SKIP no place=x,y,z in DS2Fix_swingtest");
            return;
        }
        g_step = Step::Wait, g_played = 0;
        logger::Info("SwingTest: new round from DS2Fix_swingtest");
        return;
    }
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (!gameplay) return;
    void* chr = fixes::cheats::dev::Player();
    if (!chr) return;
    if (g_step == Step::Wait) {
        g_played += dt;
        if (g_played < g_delay) return;
        g_gearKey = fixes::keybinds::GameplayInput(kCmdGearUse);
        g_fwdKey = fixes::keybinds::GameplayInput(kCmdForward);
        g_backKey = fixes::keybinds::GameplayInput(kCmdBack);
        g_jumpKey = fixes::keybinds::GameplayInput(kCmdJump);
        logger::Info("SwingTest: starting; gear key (VK) {:#x}, forward {:#x}; heading helper {}, target helper {}",
                     g_gearKey, g_fwdKey, g_headingOf ? "found" : "MISSING", g_targetPos ? "found" : "MISSING");
        if (!g_gearKey && !g_pad) {
            g_step = Step::Done;
            logger::Info("SwingTest: RESULT SKIP no key bound to the gear button");
            return;
        }
        g_cap = g_run = 0;
        if (g_scanRadius > 0) Scan(chr);
        if (g_scanRadius > 0 && std::strstr(g_lastBuf, "place=") == nullptr) {
            g_step = Step::Done, g_rearmT = 0;
            logger::Info("SwingTest: RESULT SCAN done");
            return;
        }
        if (g_pad) {
            g_padFwd = g_padGear = false;
            PushPad();  // plugged in now, so the game has seen it by the first press
            logger::Info("SwingTest: virtual pad in slot 0 (gear on {}, stick {:.2f})",
                         g_padTrigger == 1 ? "LT" : g_padTrigger == 2 ? "RT" : std::format("buttons {:#x}", g_padButton),
                         g_padStick);
        }
        g_step = Step::Align;
        g_alignT = 0, g_alignLast = NAN, g_settleT = 0;
        g_restPlaced = g_restDone = false, g_restT = g_restOk = 0;
        SetPos(chr, g_place);
        return;
    }
    if (g_step == Step::Align) {
        // Turn the camera with the mouse until it looks along the swing (place -> face) plus `camoff`, then start the
        // try. The first move (40 counts right) learns which way the mouse turns the yaw.
        // First Death must be out of any hook / traversal state: a try started in one carries the old state's target
        // direction over (the grab turned Death back toward where he was before the move, 2026-12-10).
        char cur[96];
        fixes::cutsceneskip::MoveStateNameOf(chr, cur, sizeof cur);
        if (StartsWith(cur, "KillRegion") && g_settleT < 10) {  // the respawn moves Death: no teleport until it's over
            g_settleT += dt;
            return;
        }
        if (g_haveRest && !g_restDone && !std::strstr(cur, "Pole") && !StartsWith(cur, "KillRegion")) {
            g_restT += dt;
            if (!g_restPlaced) SetPos(chr, g_rest), g_restPlaced = true;
            bool busy = HookState(cur) || std::strstr(cur, "Traversal") || std::strstr(cur, "WallRun") ||
                        std::strstr(cur, "Jump") || std::strstr(cur, "Fall") || std::strstr(cur, "Land");
            g_restOk = busy ? 0 : g_restOk + dt;
            if (g_restOk >= 0.5 || g_restT > 8) {
                g_restDone = true;
                logger::Info("SwingTest: at rest in '{}' after {:.2f} s{}", cur, g_restT, g_restOk >= 0.5 ? "" : " (NOT settled)");
            }
            return;
        }
        if (std::strstr(cur, "Pole") && g_settleT < 6) {  // off the pole with Jump presses, then the teleport
            static double s_lastJump = -1;
            if (g_settleT == 0) s_lastJump = -1;
            g_settleT += dt;
            if (g_jumpFrames > 0 && --g_jumpFrames == 0) Jump(false);
            if (g_jumpFrames == 0 && g_settleT - s_lastJump > 0.6 && input::IsGameActive()) {
                Jump(true), g_jumpFrames = 3, s_lastJump = g_settleT;
                logger::Info("SwingTest: in '{}' between tries: Jump to get off the pole", cur);
            }
            return;
        }
        if (g_jumpFrames > 0) Jump(false), g_jumpFrames = 0;
        if ((HookState(cur) || std::strstr(cur, "Traversal") || std::strstr(cur, "WallRun")) && g_settleT < 4) {
            g_settleT += dt;
            SetPos(chr, g_place);
            return;
        }
        if (!g_align) {
            g_step = Step::Run;
            StartRun(chr);
            return;
        }
        g_alignT += dt;
        float yaw = CamYaw(), want = FaceYaw() + g_camOff;
        if (!std::isfinite(yaw)) {
            if (g_alignT > 10) g_step = Step::Run, StartRun(chr);
            return;
        }
        float d = AngleDiff(want, yaw);
        if (!g_alignKnown) {
            if (!std::isfinite(g_alignLast)) {
                g_alignLast = yaw;
                TurnCamera(40);
                return;
            }
            float ch = AngleDiff(yaw, g_alignLast);
            if (std::fabs(ch) < 0.5f) {
                if (g_pad) TurnCamera(40);  // held until the camera moves
                if (g_alignT > 8) {  // the camera doesn't follow: start unaligned
                    TurnCamera(0);
                    logger::Info("SwingTest: camera yaw {:.0f} does not follow the {}: try NOT aligned", yaw,
                                 g_pad ? "right stick" : "mouse");
                    g_step = Step::Run;
                    StartRun(chr);
                    return;
                }
                if (!g_pad && static_cast<int>(g_alignT) != static_cast<int>(g_alignT - dt)) g_alignLast = NAN;  // again
                return;
            }
            TurnCamera(0);
            g_alignDir = ch > 0 ? 1 : -1;
            g_alignKnown = true;
            logger::Info("SwingTest: {} turn(s) the camera yaw by {:.1f} degrees", g_pad ? "the right stick" : "40 mouse counts", ch);
        }
        if (std::fabs(d) < 3.f || g_alignT > 10) {
            TurnCamera(0);
            logger::Info("SwingTest: camera yaw {:.0f}, wanted {:.0f} ({}, {:.1f} s)", yaw, want,
                         std::fabs(d) < 3.f ? "aligned" : "NOT aligned", g_alignT);
            g_step = Step::Run;
            StartRun(chr);
            return;
        }
        TurnCamera(g_alignDir * std::clamp(static_cast<long>(std::fabs(d) * 2), 1L, 80L) * (d > 0 ? 1 : -1));
        return;
    }
    // Step::Run
    g_t += dt;
    ++g_frames;
    if (g_caps[g_cap] < 0 && g_frames % static_cast<uint64_t>(g_altFrames) == 0) {
        g_altHighNow = !g_altHighNow;
        ApplyCap();
    }
    if (g_clickFrames > 0 && --g_clickFrames == 0) Gear(false);
    float p[3] = {};
    if (!Pos(chr, p)) return;
    char st[96];
    fixes::cutsceneskip::MoveStateNameOf(chr, st, sizeof st);
    int ttype = 0;
    bool tvalid = false;
    float tpos[3] = {NAN, NAN, NAN};
    Target(ttype, tvalid, tpos);
    float nd = 0;
    int nub = NearestNub(p, nd);
    if (nub >= 0) g_minDist = std::min(g_minDist, nd);
    const bool changed = std::strcmp(st, g_state) != 0;
    if (changed) {
        logger::Info("SwingTest: +{:.3f} s (frame {}, dt {:.4f}) state '{}' -> '{}' at ({:.0f}, {:.0f}, {:.0f}) heading "
                     "{:.0f} camera {:.0f}; nearest nub {} at {:.0f}; target type {} valid {} at ({:.0f}, {:.0f}, {:.0f})",
                     g_t, g_frames, dt, g_state, st, p[0], p[1], p[2], Heading(chr), CamYaw(), nub + 1, nd, ttype,
                     tvalid ? 1 : 0, tpos[0], tpos[1], tpos[2]);
        g_chain += (g_chain.empty() ? "" : " > ") + std::string(st);
        if (StartsWith(st, "GhostHook - Zip")) ++g_zips;
        if (g_clicks && (std::strstr(st, "Grab Ceiling") || std::strstr(st, "BeamNub Grab"))) {
            ++g_grabs, ++g_grabsSincePole;
            if (nub >= 0) g_grabbed[nub] = true;
        }
        if (std::strstr(st, "WallRun") && !StartsWith(st, "GhostHook")) ++g_wallRuns;
        if (std::strstr(st, "Pole") && !std::strstr(g_state, "Pole"))
            ++g_poles, g_poleT = 0, g_poleJumped = false, g_grabsSincePole = 0;
        if (StartsWith(g_state, "GhostHook - Zip") && !std::strstr(st, "BeamNub") && !StartsWith(st, "GhostHook - Zip"))
            ++g_zipOther;
        strncpy_s(g_state, st, _TRUNCATE);
        g_momentFrames = 0;
    }
    else
        ++g_momentFrames;
    float moved = g_prevOk ? Dist(p, g_prev) : 0.f;
    float hmoved = g_prevOk ? std::hypot(p[0] - g_prev[0], p[1] - g_prev[1]) : 0.f;
    float dz = g_prevOk ? p[2] - g_prev[2] : 0.f;
    g_prev[0] = p[0], g_prev[1] = p[1], g_prev[2] = p[2], g_prevOk = true;
    double gdt = std::min(dt, 0.1);  // the engine clamps dt to 0.1 s
    MeasureFrame(st, changed, p, gdt);
    if (g_logAll || HookState(st) || std::strstr(st, "WallRun") || std::strstr(st, "Traversal") ||
        (g_zips && (std::strstr(st, "Jump") || std::strstr(st, "Fall"))))
        logger::Info("SwingTest:   f{} dt {:.4f} '{}' pos ({:.0f}, {:.0f}, {:.0f}) moved {:.1f} ({:.0f} u/s, horizontal "
                     "{:.0f}, up {:.0f}) heading {:.0f} camera {:.0f} target {:.0f} (type {} valid {})",
                     g_frames, dt, st, p[0], p[1], p[2], moved, gdt > 0 ? moved / gdt : 0.0,
                     gdt > 0 ? hmoved / gdt : 0.0, gdt > 0 ? dz / gdt : 0.0, Heading(chr), CamYaw(),
                     std::isfinite(tpos[0]) ? Dist(p, tpos) : -1.f, ttype, tvalid ? 1 : 0);
    // One long frame at the try's moment.
    if (g_tryHitch && !g_hitchDone) {
        bool at = false;
        switch (g_moment) {
            case Moment::Zip: at = StartsWith(st, "GhostHook - Zip") && g_momentFrames == 2; break;
            case Moment::PreGrab: {  // the first zip frame within `pregrab` of the target (once per zip)
                static bool s_inside = false;
                bool inside = StartsWith(st, "GhostHook - Zip") && std::isfinite(tpos[0]) && Dist(p, tpos) <= g_preGrab;
                at = inside && !s_inside;
                s_inside = inside;
                break;
            }
            case Moment::Grab: at = std::strstr(st, "BeamNub Grab") != nullptr && g_momentFrames == 0; break;
            case Moment::Jump: at = std::strstr(st, "CeilingJump") != nullptr && g_momentFrames == 2; break;
            case Moment::WallRun:
                at = std::strstr(st, "WallRun") && !std::strstr(st, "Grab") && g_momentFrames == 4;
                break;
            case Moment::Air: at = std::strstr(st, "Jump") && !HookState(st) && g_momentFrames == 2; break;
            case Moment::Fall: at = std::strstr(st, "Fall") && g_momentFrames == 2; break;
        }
        if (at && ++g_hitchSeen < g_hitchNth) at = false;  // `hitchnth=<n>`: the n-th time the moment comes
        if (at) {
            g_hitchDone = true;
            logger::Info("SwingTest: +{:.3f} s HITCH {} ms {} in '{}' at ({:.0f}, {:.0f}, {:.0f}), target {:.0f}", g_t,
                         g_tryHitch, MomentName(g_moment), st, p[0], p[1], p[2],
                         std::isfinite(tpos[0]) ? Dist(p, tpos) : -1.f);
            Sleep(static_cast<DWORD>(g_tryHitch));
        }
    }
    // Press the gear button when a target is in reach.
    if (g_t >= g_click && g_clickFrames == 0 && (g_mash || (tvalid && ttype)) && !BusyState(st) && g_t - g_lastClick > 0.35 &&
        (!g_stopAfter || g_grabsSincePole < g_stopAfter) && input::IsGameActive()) {
        Gear(true);
        if (g_tap) Gear(false);  // down and up before the game's next read
        else g_clickFrames = 3;
        g_lastClick = g_t;
        ++g_clicks;
        logger::Info("SwingTest: +{:.3f} s gear button in state '{}' (target type {} at {:.0f})", g_t, st, ttype,
                     std::isfinite(tpos[0]) ? Dist(p, tpos) : -1.f);
    }
    if (g_jumpFrames > 0 && --g_jumpFrames == 0) {
        Jump(false);
        if (g_poleStickHeld) SendVk(PoleKey(), true), g_poleStickHeld = false;
    }
    if (std::strstr(st, "Pole")) {
        g_poleT += dt;
        if (g_poleJump > 0 && !g_poleJumped && g_poleT >= g_poleJump && g_jumpFrames == 0 && input::IsGameActive()) {
            g_poleJumped = true;
            if (g_poleStick && !g_pad) SendVk(PoleKey(), false), g_poleStickHeld = true;  // same frame as Jump
            Jump(true);
            g_jumpFrames = 3;
            logger::Info("SwingTest: +{:.3f} s pole jump in state '{}' at ({:.0f}, {:.0f}, {:.0f}) heading {:.0f} camera "
                         "{:.0f}", g_t, st, p[0], p[1], p[2], Heading(chr), CamYaw());
        }
    }
    for (int j = 0; j < g_numJumps; ++j)
        if (g_t >= g_jumpAts[j] && g_t - dt < g_jumpAts[j] && input::IsGameActive()) {
            if (g_jumpFrames > 0) Jump(false);
            Jump(true);
            g_jumpFrames = 3;
            logger::Info("SwingTest: +{:.3f} s jump {} in state '{}' at ({:.0f}, {:.0f}, {:.0f})", g_t, j + 1, st, p[0],
                         p[1], p[2]);
        }
    if (g_t >= g_runtime) return EndRun("time", p);
    if (p[2] < g_place[2] - 1500) return EndRun("fell", p);
    if (StartsWith(st, "KillRegion")) return EndRun("fell into a kill region", p);
}

bool ParseVec(const char* s, float v[3]) {
    return std::sscanf(s, "%f,%f,%f", &v[0], &v[1], &v[2]) == 3;
}
bool ReadFlag(char* buf, size_t size) {
    if (GetFileAttributesW(g_flagPath.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    buf[0] = 0;
    if (FILE* f = _wfopen(g_flagPath.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, size - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(g_flagPath.c_str());
    return true;
}

// Options from the flag file; everything not given goes back to its default (a new round starts clean).
bool Parse(const char* buf) {
    strncpy_s(g_lastBuf, buf, _TRUNCATE);
    g_delay = 3, g_click = 0.3, g_runtime = 6, g_runs = 2, g_altFrames = 3, g_altLow = 20, g_altHigh = 40;
    g_caps[0] = 60, g_caps[1] = 20, g_caps[2] = -1, g_numCaps = 3;
    g_haveFace = g_mash = g_align = g_pad = false;
    g_forwardMode = 0, g_camOff = 0, g_numNubs = 0, g_numHitch = 0, g_numMoments = 0, g_preGrab = 220;
    g_alignKnown = false, g_padRX = 0;
    g_padStick = 1, g_padButton = 0, g_padTrigger = 2, g_padFwd = g_padGear = false;  // the game's gear button: RT
    g_cap = g_run = 0;
    for (int i = 0; i < kMaxCaps; ++i)
        g_capGrabs[i] = g_capTries[i] = g_capZips[i] = g_capWall[i] = g_capPoles[i] = 0, g_capChains[i].clear();
    if (const char* s = std::strstr(buf, "delay=")) g_delay = std::clamp(std::atof(s + 6), 0.0, 1200.0);
    if (const char* s = std::strstr(buf, "click=")) g_click = std::clamp(std::atof(s + 6), 0.0, 10.0);
    if (const char* s = std::strstr(buf, "runtime=")) g_runtime = std::clamp(std::atof(s + 8), 1.0, 60.0);
    if (const char* s = std::strstr(buf, "runs=")) g_runs = std::clamp(std::atoi(s + 5), 1, 20);
    if (const char* s = std::strstr(buf, "altframes=")) g_altFrames = std::clamp(std::atoi(s + 10), 1, 120);
    if (const char* s = std::strstr(buf, "alt=")) {
        double lo = 0, hi = 0;
        if (std::sscanf(s + 4, "%lf/%lf", &lo, &hi) == 2) g_altLow = std::clamp(lo, 5.0, 60.0), g_altHigh = std::clamp(hi, 5.0, 60.0);
    }
    if (const char* s = std::strstr(buf, "forward=")) g_forwardMode = std::strncmp(s + 8, "both", 4) == 0 ? 2 : std::atoi(s + 8) != 0;
    if (const char* s = std::strstr(buf, "mash=")) g_mash = std::atoi(s + 5) != 0;
    if (const char* s = std::strstr(buf, "camera=")) g_align = std::atoi(s + 7) != 0;
    if (const char* s = std::strstr(buf, "camoff=")) g_camOff = static_cast<float>(std::clamp(std::atof(s + 7), -180.0, 180.0));
    bool placeOk = false;
    g_haveRest = false;
    if (const char* s = std::strstr(buf, "rest=")) g_haveRest = ParseVec(s + 5, g_rest);
    if (const char* s = std::strstr(buf, "place=")) placeOk = ParseVec(s + 6, g_place);
    if (const char* s = std::strstr(buf, "face=")) g_haveFace = ParseVec(s + 5, g_face);
    if (const char* s = std::strstr(buf, "nubs=")) {
        s += 5;
        while (g_numNubs < kMaxNubs && ParseVec(s, g_nubs[g_numNubs])) {
            ++g_numNubs;
            s = std::strchr(s, ';');
            if (!s) break;
            ++s;
        }
    }
    if (const char* s = std::strstr(buf, "caps=")) {
        s += 5;
        int n = 0;
        while (n < kMaxCaps && *s) {
            if (std::strncmp(s, "alt", 3) == 0 && s[3] != '=') {
                g_caps[n++] = -1;
                s += 3;
            } else {
                char* end = nullptr;
                double v = std::strtod(s, &end);
                if (end == s) break;
                g_caps[n++] = std::clamp(v, 0.0, 60.0);  // tests never above 60 fps
                s = end;
            }
            if (*s != ',') break;
            ++s;
        }
        if (n) g_numCaps = n;
    }
    bool explicitRuns = std::strstr(buf, "runs=") != nullptr;
    if (const char* s = std::strstr(buf, "hitch=")) {
        s += 6;
        while (g_numHitch < kMaxHitch) {
            char* end = nullptr;
            long v = std::strtol(s, &end, 10);
            if (end == s) break;
            g_hitchMs[g_numHitch++] = static_cast<int>(std::clamp(v, 0L, 2000L));
            s = end;
            if (*s != ',') break;
            ++s;
        }
    }
    if (const char* s = std::strstr(buf, "hitchat=")) {
        s += 8;
        static const struct { const char* n; Moment m; } kNames[] = {{"zip", Moment::Zip}, {"pregrab", Moment::PreGrab},
            {"grab", Moment::Grab}, {"jump", Moment::Jump}, {"wallrun", Moment::WallRun}, {"air", Moment::Air},
            {"fall", Moment::Fall}};
        while (g_numMoments < kMaxHitch && *s) {
            bool found = false;
            for (const auto& k : kNames)
                if (std::strncmp(s, k.n, std::strlen(k.n)) == 0) {
                    g_moments[g_numMoments++] = k.m, s += std::strlen(k.n), found = true;
                    break;
                }
            if (!found || *s != ',') break;
            ++s;
        }
    }
    g_hitchNth = 1;
    if (const char* s = std::strstr(buf, "hitchnth=")) g_hitchNth = std::clamp(std::atoi(s + 9), 1, 20);
    if (g_numHitch && !g_numMoments) g_moments[0] = Moment::Zip, g_numMoments = 1;
    if (g_numHitch && !explicitRuns) g_runs = std::min(20, g_numHitch * g_numMoments);
    if (const char* s = std::strstr(buf, "pregrab=")) g_preGrab = static_cast<float>(std::clamp(std::atof(s + 8), 10.0, 2000.0));
    g_numJumps = 0;
    if (const char* s = std::strstr(buf, "jumpat=")) {
        s += 7;
        while (g_numJumps < kMaxJumps) {
            char* end = nullptr;
            double v = std::strtod(s, &end);
            if (end == s) break;
            g_jumpAts[g_numJumps++] = std::clamp(v, 0.0, 60.0);
            s = end;
            if (*s != ',') break;
            ++s;
        }
    }
    g_logAll = false;
    g_stopAfter = 0;
    if (const char* s = std::strstr(buf, "stopafter=")) g_stopAfter = std::clamp(std::atoi(s + 10), 0, 20);
    g_poleJump = 0;
    if (const char* s = std::strstr(buf, "polejump=")) g_poleJump = std::clamp(std::atof(s + 9), 0.0, 30.0);
    g_tap = false;
    if (const char* s = std::strstr(buf, "tap=")) g_tap = std::atoi(s + 4) != 0;
    g_poleStick = 0;
    if (const char* s = std::strstr(buf, "polestick=")) g_poleStick = std::strncmp(s + 10, "back", 4) == 0 ? 1 : std::strncmp(s + 10, "fwd", 3) == 0 ? 2 : 0;
    if (const char* s = std::strstr(buf, "logall=")) g_logAll = std::atoi(s + 7) != 0;
    g_scanRadius = 0, g_haveScanAt = false, g_numScanLayers = 0;
    if (const char* s = std::strstr(buf, "scan=")) g_scanRadius = static_cast<float>(std::clamp(std::atof(s + 5), 0.0, 20000.0));
    if (const char* s = std::strstr(buf, "scanat=")) g_haveScanAt = ParseVec(s + 7, g_scanAt);
    g_scanStep = 0;
    if (const char* s = std::strstr(buf, "scanstep=")) g_scanStep = static_cast<float>(std::clamp(std::atof(s + 9), 0.0, 5000.0));
    g_scanZ[0] = 0, g_scanZ[1] = 300, g_scanZ[2] = 600, g_numScanZ = 3;
    if (const char* s = std::strstr(buf, "scanz=")) {
        s += 6;
        int n = 0;
        while (n < 8) {
            char* end = nullptr;
            double v = std::strtod(s, &end);
            if (end == s) break;
            g_scanZ[n++] = static_cast<float>(v);
            s = end;
            if (*s != ',') break;
            ++s;
        }
        if (n) g_numScanZ = n;
    }
    if (const char* s = std::strstr(buf, "scanlayer=")) {
        s += 10;
        while (g_numScanLayers < 8) {
            char* end = nullptr;
            long v = std::strtol(s, &end, 0);
            if (end == s) break;
            g_scanLayers[g_numScanLayers++] = static_cast<int>(v);
            s = end;
            if (*s != ',') break;
            ++s;
        }
    }
    if (!g_numScanLayers) g_scanLayers[0] = 0x16, g_numScanLayers = 1;
    for (auto& c : g_sums) c = CapSum{};
    if (const char* s = std::strstr(buf, "pad=")) g_pad = std::atoi(s + 4) != 0;
    if (const char* s = std::strstr(buf, "padstick=")) g_padStick = static_cast<float>(std::clamp(std::atof(s + 9), 0.0, 1.0));
    if (const char* s = std::strstr(buf, "padgear=")) {
        static const struct { const char* n; WORD b; int t; } kButtons[] = {
            {"rb", XINPUT_GAMEPAD_RIGHT_SHOULDER, 0}, {"lb", XINPUT_GAMEPAD_LEFT_SHOULDER, 0}, {"rt", 0, 2},
            {"lt", 0, 1}, {"a", XINPUT_GAMEPAD_A, 0}, {"b", XINPUT_GAMEPAD_B, 0}, {"x", XINPUT_GAMEPAD_X, 0},
            {"y", XINPUT_GAMEPAD_Y, 0}};
        for (const auto& k : kButtons)
            if (std::strncmp(s + 8, k.n, std::strlen(k.n)) == 0) {
                g_padButton = k.b, g_padTrigger = k.t;
                break;
            }
    }
    return placeOk || g_scanRadius > 0;
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_swingtest";
    char buf[1024]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    if (const char* s = std::strstr(buf, "pad=")) {
        if (std::atoi(s + 4) == 0) return;
        XINPUT_GAMEPAD g{};
        input::SetFakePad(&g);
        logger::Info("SwingTest: virtual pad plugged in at start (slot 0)");
    }
}

void Install(const std::wstring& gameDir) {
    g_flagPath = gameDir + L"DS2Fix_swingtest";
    char buf[1024]{};
    if (!ReadFlag(buf, sizeof buf)) return;
    if (!Parse(buf)) {
        logger::Info("SwingTest: RESULT SKIP no place=x,y,z in DS2Fix_swingtest");
        return;
    }
    if (g_pad) PushPad();  // plugged in from the start: the game looks for pads only then
    g_headingOf = reinterpret_cast<HeadingOf_t>(memory::Resolve(patches::kHeadingOfDir));
    g_targetPos = reinterpret_cast<TargetPos_t>(memory::Resolve(patches::kHookTargetPos));
    g_overlap = reinterpret_cast<LayerOverlap_t>(memory::Resolve(patches::kLayerOverlap));
    fixes::framelimiter::AddTickListener(&OnTick);
    std::string caps;
    for (int i = 0; i < g_numCaps; ++i) caps += (i ? ", " : "") + CapName(g_caps[i]);
    logger::Info("SwingTest: probe on (caps {}; {} tries each, {:.1f} s per try; {} nub(s); place ({:.0f}, {:.0f}, {:.0f}))",
                 caps, g_runs, g_runtime, g_numNubs, g_place[0], g_place[1], g_place[2]);
}
}  // namespace swingtest
