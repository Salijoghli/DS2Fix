// Climbing frame-rate measurement probe (see climbtest.h).
#include "climbtest.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace climbtest {
namespace {
using Update_t = uintptr_t(__fastcall*)(void* state, float dt);
using GetPos_t = float*(__fastcall*)(void*, float* out);

constexpr int kStateCharacter = 0x18;  // move state: its character
constexpr int kStateSnapped = 0x263;   // PlayerClimb: moved more than 0.5 units this frame
constexpr int kGetPosSlot = 0x70 / 8;
constexpr int kCmdForward = 0x00, kCmdBack = 0x01;
constexpr int kMaxCaps = 8;

SafetyHookInline g_hook;

// ---- written by the hook (game thread)
uint64_t g_updates = 0, g_snaps = 0;
uint64_t g_lastUpdateFrame = 0;
void* g_character = nullptr;
double g_dtSum = 0, g_dtMin = 1e9, g_dtMax = 0;
uint64_t g_dtCount = 0;

uintptr_t __fastcall ClimbDetour(void* state, float dt) {
    uintptr_t r = g_hook.call<uintptr_t>(state, dt);
    ++g_updates;
    g_lastUpdateFrame = fixes::framelimiter::Frame();
    g_dtSum += dt;
    g_dtMin = std::min<double>(g_dtMin, dt);
    g_dtMax = std::max<double>(g_dtMax, dt);
    ++g_dtCount;
    __try {
        g_character = *reinterpret_cast<void**>(static_cast<uint8_t*>(state) + kStateCharacter);
        if (*(static_cast<uint8_t*>(state) + kStateSnapped)) ++g_snaps;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}

bool Pos(void* obj, float out[3]) {
    if (!obj) return false;
    float buf[4] = {};
    __try {
        float* p = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(obj))[kGetPosSlot])(obj, buf);
        if (!p) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- probe (game thread, frame tick)
enum class Step { Wait, Delay, Phase, Done };
Step g_step = Step::Wait;
double g_wait = 900, g_delay = 0, g_stepSec = 2;
double g_caps[kMaxCaps] = {60, 240, 0};
int g_numCaps = 3, g_cap = 0;
double g_played = 0, g_last = 0, g_t = 0, g_climbFor = 0;
int g_fwd = 0, g_back = 0, g_held = 0;
bool g_lastClimbing = false;
float g_lastPos[3] = {};

struct Phase {
    double path = 0, climbTime = 0, dtSum = 0, dtMin = 1e9, dtMax = 0;
    uint64_t dtCount = 0, snaps = 0, frames = 0, climbFrames = 0, exits = 0;
};
Phase g_phase, g_results[kMaxCaps];

std::string CapName(double c) { return c <= 0 ? std::string("uncapped") : std::to_string(static_cast<int>(c)) + " fps"; }

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void Hold(int vk) {
    if (g_held == vk) return;
    if (g_held) SendVk(g_held, true);
    g_held = vk;
    if (vk) SendVk(vk, false);
}

void Finish(const char* verdict, const std::string& why) {
    Hold(0);
    fixes::framelimiter::SetTestGameplayCap(-1);
    logger::Info("ClimbTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void StartPhase() {
    g_phase = Phase{};
    g_dtSum = 0, g_dtMin = 1e9, g_dtMax = 0, g_dtCount = 0;
    g_snaps = 0;
    g_t = 0;
    fixes::framelimiter::SetTestGameplayCap(g_caps[g_cap]);
    Hold(g_fwd);
    logger::Info("ClimbTest: phase {}: cap {}, holding Forward then Back for {:.0f} s each", g_cap + 1, CapName(g_caps[g_cap]),
                 g_stepSec);
}

void EndPhase() {
    Phase& p = g_phase;
    p.dtSum = g_dtSum, p.dtMin = g_dtMin, p.dtMax = g_dtMax, p.dtCount = g_dtCount, p.snaps = g_snaps;
    g_results[g_cap] = p;
    double speed = p.climbTime > 0 ? p.path / p.climbTime : 0;
    logger::Info("ClimbTest: cap {}: {:.0f} units/s climbing over {:.1f} s ({} of {} frames climbing, left the climb {} "
                 "times); climb update dt avg {:.4f} min {:.4f} max {:.4f} s over {} updates; snapped (> 0.5 units in one "
                 "frame) {} times",
                 CapName(g_caps[g_cap]), speed, p.climbTime, p.climbFrames, p.frames, p.exits,
                 p.dtCount ? p.dtSum / p.dtCount : 0.0, p.dtCount ? p.dtMin : 0.0, p.dtMax, p.dtCount, p.snaps);
}

void Verdict() {
    double base = g_results[0].climbTime > 0 ? g_results[0].path / g_results[0].climbTime : 0;
    if (base < 20) return Finish("SKIP", "Death hardly moved at the first cap (" + std::to_string(static_cast<int>(base)) +
                                             " units/s); is he on a climbable wall with room to move?");
    std::string why;
    bool ok = true;
    for (int i = 0; i < g_numCaps; ++i) {
        const Phase& p = g_results[i];
        double s = p.climbTime > 0 ? p.path / p.climbTime : 0;
        char b[96];
        std::snprintf(b, sizeof b, "%s%s %.0f u/s", i ? ", " : "", CapName(g_caps[i]).c_str(), s);
        why += b;
        if (s < base * 0.75 || s > base * 1.25 || p.climbTime < g_stepSec) ok = false;
    }
    Finish(ok ? "PASS" : "FAIL", (ok ? "climb speed is the same at every cap: " : "climb speed depends on the frame rate: ") + why);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    // The climb update ran in the frame that just ended.
    bool climbing = g_lastUpdateFrame + 1 >= fixes::framelimiter::Frame() && g_lastUpdateFrame != 0;
    float pos[3];
    bool havePos = climbing && Pos(g_character, pos);
    if (!gameplay) {
        g_lastClimbing = false;
        return;
    }
    g_played += dt;
    switch (g_step) {
        case Step::Wait:
            g_climbFor = climbing ? g_climbFor + dt : 0;
            if (g_climbFor >= 1.0) {
                g_fwd = fixes::keybinds::BoundKey(kCmdForward);
                g_back = fixes::keybinds::BoundKey(kCmdBack);
                logger::Info("ClimbTest: Death is climbing; keys (VK) forward {:#x}, back {:#x}", g_fwd, g_back);
                if (!g_fwd || !g_back) return Finish("SKIP", "no keyboard key bound to Forward / Back");
                g_step = Step::Delay;
                g_t = 0;
            } else if (g_played >= g_wait) {
                Finish("SKIP", "Death didn't climb within the wait");
            }
            break;
        case Step::Delay:
            g_t += dt;
            if (g_t >= g_delay) {
                g_step = Step::Phase;
                g_cap = 0;
                StartPhase();
            }
            break;
        case Step::Phase: {
            g_t += dt;
            Phase& p = g_phase;
            ++p.frames;
            if (climbing) {
                ++p.climbFrames;
                p.climbTime += dt;
                if (havePos && g_lastClimbing) {
                    float dx = pos[0] - g_lastPos[0], dy = pos[1] - g_lastPos[1], dz = pos[2] - g_lastPos[2];
                    float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (d < 500) p.path += d;  // a jump off the wall isn't climbing
                }
            } else if (g_lastClimbing) {
                ++p.exits;
            }
            if (g_t >= g_stepSec) Hold(g_back);
            if (g_t >= 2 * g_stepSec) {
                Hold(0);
                EndPhase();
                if (++g_cap >= g_numCaps) return Verdict();
                StartPhase();
            }
            break;
        }
        case Step::Done:
            break;
    }
    g_lastClimbing = climbing;
    if (havePos) std::memcpy(g_lastPos, pos, sizeof pos);
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_climbtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[160]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) g_delay = std::clamp(std::atof(s + 6), 0.0, 1200.0);
    if (const char* s = std::strstr(buf, "wait=")) g_wait = std::clamp(std::atof(s + 5), 30.0, 7200.0);
    if (const char* s = std::strstr(buf, "step=")) g_stepSec = std::clamp(std::atof(s + 5), 0.5, 30.0);
    if (const char* s = std::strstr(buf, "fps=")) {
        s += 4;
        int n = 0;
        while (n < kMaxCaps && *s && (std::isdigit(static_cast<unsigned char>(*s)) || *s == '.')) {
            char* end = nullptr;
            double v = std::strtod(s, &end);
            if (end == s) break;
            g_caps[n++] = v < 0 ? 0 : v;
            s = end;
            if (*s != ',') break;
            ++s;
        }
        if (n) g_numCaps = n;
    }
    uintptr_t at = memory::Resolve(patches::kClimbUpdate);
    if (at) g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&ClimbDetour));
    if (!g_hook) {
        logger::Info("ClimbTest: NOT started (climb update {})", at ? "hook failed" : "not found");
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    std::string caps;
    for (int i = 0; i < g_numCaps; ++i) caps += (i ? ", " : "") + CapName(g_caps[i]);
    logger::Info("ClimbTest: probe on (caps {}; {:.1f} s per direction; waits up to {:.0f} s for a climb)", caps, g_stepSec,
                 g_wait);
}
}  // namespace climbtest
