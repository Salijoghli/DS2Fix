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

constexpr int kSetPosSlot = 0x68, kGetPosSlot = 0x70;           // WorldObject vtable
constexpr int kGetHeadingSlot = 0x268, kSetHeadingSlot = 0x270;  // Character vtable
constexpr int kRecordOff = 0x4A0;  // Deathgrip gear: target record (type first)
constexpr int kCmdForward = 0x00, kCmdGearUse = 0x1B;
constexpr int kMaxCaps = 6, kMaxNubs = 16;

HeadingOf_t g_headingOf = nullptr;
TargetPos_t g_targetPos = nullptr;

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
        float buf[4] = {};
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

// ---- run state (game thread)
enum class Step { Wait, Align, Run, Done };
Step g_step = Step::Wait;
int g_cap = 0, g_run = 0, g_gearKey = 0, g_fwdKey = 0;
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

void ApplyCap() {
    double c = g_caps[g_cap];
    if (c < 0) fixes::framelimiter::SetTestGameplayCap(g_altHighNow ? g_altHigh : g_altLow);
    else fixes::framelimiter::SetTestGameplayCap(c);
}

float FaceYaw() {
    const float* f = g_haveFace ? g_face : (g_numNubs ? g_nubs[0] : g_place);
    return std::atan2(f[1] - g_place[1], f[0] - g_place[0]) * 57.29578f;
}

void StartRun(void* chr) {
    g_t = 0, g_lastClick = -10, g_clickFrames = 0, g_frames = 0;
    g_state[0] = 0;
    g_chain.clear();
    g_clicks = g_zips = g_grabs = g_zipOther = g_wallRuns = 0;
    std::memset(g_grabbed, 0, sizeof g_grabbed);
    g_minDist = 1e9f;
    g_altHighNow = false;
    ApplyCap();
    bool placed = SetPos(chr, g_place);
    float h = Face(chr, g_place, g_haveFace ? g_face : (g_numNubs ? g_nubs[0] : g_place));
    g_forward = g_forwardMode == 1 || (g_forwardMode == 2 && g_run >= g_runs / 2);
    if (g_forward) SendVk(g_fwdKey, false);
    logger::Info("SwingTest: try {} of {} at {}: Death put at ({:.0f}, {:.0f}, {:.0f}) {}, heading {:.1f}, camera yaw "
                 "{:.0f} (along the swing {:.0f}){}",
                 g_run + 1, g_runs, CapName(g_caps[g_cap]), g_place[0], g_place[1], g_place[2],
                 placed ? "" : "(setPosition FAILED)", h, CamYaw(), FaceYaw(), g_forward ? ", holding Forward" : "");
}

void Finish() {
    fixes::framelimiter::SetTestGameplayCap(-1);
    if (g_clickFrames > 0) SendVk(g_gearKey, true);
    g_step = Step::Done;
    std::string why;
    bool ok = true;
    for (int i = 0; i < g_numCaps; ++i) {
        char b[200];
        std::snprintf(b, sizeof b, "%s%s: %d nub grab(s) in %d tries, %d zip(s), %d wall run(s)", i ? "; " : "",
                      CapName(g_caps[i]).c_str(), g_capGrabs[i], g_capTries[i], g_capZips[i], g_capWall[i]);
        why += b;
        if (i && g_capGrabs[i] < g_capGrabs[0]) ok = false;
    }
    for (int i = 0; i < g_numCaps; ++i)
        logger::Info("SwingTest: chains at {}: {}", CapName(g_caps[i]), g_capChains[i]);
    if (!g_capGrabs[0]) logger::Info("SwingTest: RESULT SKIP no nub grabbed at the first cap ({})", why);
    else logger::Info("SwingTest: RESULT {} {}", ok ? "PASS" : "FAIL", why);
}

void EndRun(const char* why, const float p[3]) {
    if (g_forward) SendVk(g_fwdKey, true);
    if (g_clickFrames > 0) SendVk(g_gearKey, true), g_clickFrames = 0;
    std::string grabbed;
    for (int i = 0; i < g_numNubs; ++i)
        if (g_grabbed[i]) grabbed += (grabbed.empty() ? "" : ",") + std::to_string(i + 1);
    logger::Info("SwingTest: try {} at {} ended ({}) at ({:.0f}, {:.0f}, {:.0f}) after {:.2f} s, {} frames: {} click(s), "
                 "{} zip(s), {} nub grab(s) [nubs {}], {} zip(s) ended without a grab, {} wall run(s), closest to a "
                 "nub {:.0f}; states: {}",
                 g_run + 1, CapName(g_caps[g_cap]), why, p[0], p[1], p[2], g_t, g_frames, g_clicks, g_zips, g_grabs,
                 grabbed.empty() ? "none" : grabbed, g_zipOther, g_wallRuns, g_minDist, g_chain);
    g_capGrabs[g_cap] += g_grabs;
    g_capZips[g_cap] += g_zips;
    g_capWall[g_cap] += g_wallRuns;
    ++g_capTries[g_cap];
    g_capChains[g_cap] += (g_capChains[g_cap].empty() ? "" : " || ") + g_chain;
    if (++g_run >= g_runs) {
        g_run = 0;
        if (++g_cap >= g_numCaps) return Finish();
    }
    void* chr = fixes::cheats::dev::Player();
    if (g_align) {
        g_step = Step::Align;
        g_alignT = 0, g_alignLast = NAN;
        fixes::framelimiter::SetTestGameplayCap(60);
        if (chr) SetPos(chr, g_place);
    } else if (chr) {
        StartRun(chr);
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (!gameplay) return;
    void* chr = fixes::cheats::dev::Player();
    if (!chr) return;
    if (g_step == Step::Wait) {
        g_played += dt;
        if (g_played < g_delay) return;
        g_gearKey = fixes::keybinds::GameplayInput(kCmdGearUse);
        g_fwdKey = fixes::keybinds::GameplayInput(kCmdForward);
        logger::Info("SwingTest: starting; gear key (VK) {:#x}, forward {:#x}; heading helper {}, target helper {}",
                     g_gearKey, g_fwdKey, g_headingOf ? "found" : "MISSING", g_targetPos ? "found" : "MISSING");
        if (!g_gearKey) {
            g_step = Step::Done;
            logger::Info("SwingTest: RESULT SKIP no key bound to the gear button");
            return;
        }
        g_cap = g_run = 0;
        if (g_align) {
            g_step = Step::Align;
            g_alignT = 0, g_alignLast = NAN;
            SetPos(chr, g_place);
        } else {
            g_step = Step::Run;
            StartRun(chr);
        }
        return;
    }
    if (g_step == Step::Align) {
        // Turn the camera with the mouse until it looks along the swing (place -> face) plus `camoff`, then start the
        // try. The first move (40 counts right) learns which way the mouse turns the yaw.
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
                if (input::IsGameActive()) MouseMoveX(40);
                return;
            }
            float ch = AngleDiff(yaw, g_alignLast);
            if (std::fabs(ch) < 0.5f) {
                if (g_alignT > 3) g_alignLast = NAN;  // nothing happened: try again
                return;
            }
            g_alignDir = ch > 0 ? 1 : -1;
            g_alignKnown = true;
            logger::Info("SwingTest: 40 mouse counts turn the camera yaw by {:.1f} degrees", ch);
        }
        if (std::fabs(d) < 3.f || g_alignT > 10) {
            logger::Info("SwingTest: camera yaw {:.0f}, wanted {:.0f} ({}, {:.1f} s)", yaw, want,
                         std::fabs(d) < 3.f ? "aligned" : "NOT aligned", g_alignT);
            g_step = Step::Run;
            StartRun(chr);
            return;
        }
        if (input::IsGameActive()) MouseMoveX(g_alignDir * std::clamp(static_cast<long>(std::fabs(d) * 2), 1L, 80L) * (d > 0 ? 1 : -1));
        return;
    }
    // Step::Run
    g_t += dt;
    ++g_frames;
    if (g_caps[g_cap] < 0 && g_frames % static_cast<uint64_t>(g_altFrames) == 0) {
        g_altHighNow = !g_altHighNow;
        ApplyCap();
    }
    if (g_clickFrames > 0 && --g_clickFrames == 0) SendVk(g_gearKey, true);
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
    if (std::strcmp(st, g_state) != 0) {
        logger::Info("SwingTest: +{:.3f} s (frame {}, dt {:.4f}) state '{}' -> '{}' at ({:.0f}, {:.0f}, {:.0f}) heading "
                     "{:.0f} camera {:.0f}; nearest nub {} at {:.0f}; target type {} valid {} at ({:.0f}, {:.0f}, {:.0f})",
                     g_t, g_frames, dt, g_state, st, p[0], p[1], p[2], Heading(chr), CamYaw(), nub + 1, nd, ttype,
                     tvalid ? 1 : 0, tpos[0], tpos[1], tpos[2]);
        g_chain += (g_chain.empty() ? "" : " > ") + std::string(st);
        if (StartsWith(st, "GhostHook - Zip")) ++g_zips;
        if (g_clicks && (std::strstr(st, "Grab Ceiling") || std::strstr(st, "BeamNub Grab"))) {
            ++g_grabs;
            if (nub >= 0) g_grabbed[nub] = true;
        }
        if (std::strstr(st, "WallRun") && !StartsWith(st, "GhostHook")) ++g_wallRuns;
        if (StartsWith(g_state, "GhostHook - Zip") && !std::strstr(st, "BeamNub") && !StartsWith(st, "GhostHook - Zip"))
            ++g_zipOther;
        strncpy_s(g_state, st, _TRUNCATE);
    }
    if (HookState(st))
        logger::Info("SwingTest:   f{} dt {:.4f} '{}' pos ({:.0f}, {:.0f}, {:.0f}) heading {:.0f} camera {:.0f} target {:.0f}",
                     g_frames, dt, st, p[0], p[1], p[2], Heading(chr), CamYaw(),
                     std::isfinite(tpos[0]) ? Dist(p, tpos) : -1.f);
    // Press the gear button when a target is in reach.
    if (g_t >= g_click && g_clickFrames == 0 && (g_mash || (tvalid && ttype)) && !BusyState(st) && g_t - g_lastClick > 0.35 &&
        input::IsGameActive()) {
        SendVk(g_gearKey, false);
        g_clickFrames = 3;
        g_lastClick = g_t;
        ++g_clicks;
        logger::Info("SwingTest: +{:.3f} s gear button in state '{}' (target type {} at {:.0f})", g_t, st, ttype,
                     std::isfinite(tpos[0]) ? Dist(p, tpos) : -1.f);
    }
    if (g_t >= g_runtime) return EndRun("time", p);
    if (p[2] < g_place[2] - 1500) return EndRun("fell", p);
}

bool ParseVec(const char* s, float v[3]) {
    return std::sscanf(s, "%f,%f,%f", &v[0], &v[1], &v[2]) == 3;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_swingtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[1024]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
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
    if (!placeOk) {
        logger::Info("SwingTest: RESULT SKIP no place=x,y,z in DS2Fix_swingtest");
        return;
    }
    g_headingOf = reinterpret_cast<HeadingOf_t>(memory::Resolve(patches::kHeadingOfDir));
    g_targetPos = reinterpret_cast<TargetPos_t>(memory::Resolve(patches::kHookTargetPos));
    fixes::framelimiter::AddTickListener(&OnTick);
    std::string caps;
    for (int i = 0; i < g_numCaps; ++i) caps += (i ? ", " : "") + CapName(g_caps[i]);
    logger::Info("SwingTest: probe on (caps {}; {} tries each, {:.1f} s per try; {} nub(s); place ({:.0f}, {:.0f}, {:.0f}))",
                 caps, g_runs, g_runtime, g_numNubs, g_place[0], g_place[1], g_place[2]);
}
}  // namespace swingtest
