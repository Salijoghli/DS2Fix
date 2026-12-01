// Ride skip test probe (see ridetest.h).

#include "ridetest.h"

#include <windows.h>
#include <cstdio>
#include <cstring>

#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace ridetest {
namespace {
namespace cs = fixes::cutsceneskip;

constexpr double kPressAfter = 3.0;  // on board this long before the press
constexpr double kPress = 0.1;
constexpr double kTimeout = 60.0;    // after the skip, for the dismount

enum class Step { Wait, Ride, After, Done };
Step g_step = Step::Wait;
bool g_manual = false;
unsigned g_serial = 0;
double g_boarded = 0, g_t = 0, g_skipT = 0, g_lastLog = 0;
bool g_down = false, g_pressed = false;
float g_landedAt = 0;  // distance right after the jump

void SendVk(int vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void Status(const cs::Ride& r, double now) {
    if (now - g_lastLog < 2.0) return;
    g_lastLog = now;
    auto c = cs::Now();
    logger::Info("RideTest: {} at {:.0f} of {:.0f} (skip lands at {:.0f}), rider {}, scene {}", r.name, r.dist, r.length,
                 r.skipTo, r.rider ? "on board" : "off", c.active ? c.name : "-");
}

void Finish(bool ok, const char* why) {
    g_step = Step::Done;
    logger::Info("RideTest: RESULT {} {}", ok ? "PASS" : "FAIL", why);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_down && now - g_t >= kPress) {
        SendVk(VK_SPACE, true);
        g_down = false;
    }
    auto r = cs::RideNow();
    switch (g_step) {
        case Step::Wait:
            if (r.active && r.serial != g_serial && r.rider) {
                g_serial = r.serial;
                g_boarded = now;
                g_pressed = false;
                g_step = Step::Ride;
                logger::Info("RideTest: ride {} with the player on board at {:.0f} of {:.0f}{}", r.name, r.dist, r.length,
                             g_manual ? "; press Space or Esc" : "; pressing Space in 3 s");
            }
            return;
        case Step::Ride:
            if (!r.active || r.serial != g_serial) {
                Finish(false, "the ride ended before it was skipped");
                return;
            }
            Status(r, now);
            if (r.skipped) {
                g_skipT = now;
                g_landedAt = r.dist;
                g_step = Step::After;
                logger::Info("RideTest: skipped at {:.0f}, flight now at {:.0f} (skipTo {:.0f})", r.skippedFrom, r.dist,
                             r.skipTo);
                return;
            }
            if (!g_manual && !g_pressed && now - g_boarded >= kPressAfter) {
                g_pressed = true;
                g_down = true;
                g_t = now;
                logger::Info("RideTest: pressing Space at {:.0f}", r.dist);
                SendVk(VK_SPACE, false);
            }
            if (!g_manual && g_pressed && !g_down && now - g_t > 3.0) Finish(false, "Space did not skip the ride");
            return;
        case Step::After: {
            Status(r, now);
            if (g_landedAt + 1.0f < r.skipTo && r.dist + 1.0f < r.skipTo) {
                Finish(false, "the flight did not move to skipTo");
                return;
            }
            if (!r.rider || !r.active) {
                char why[200];
                std::snprintf(why, sizeof why,
                              "player off the ride %.1f s after the skip, at %.0f of %.0f (dismount through the level "
                              "script; check that Death landed and the level goes on)",
                              now - g_skipT, r.dist, r.length);
                Finish(true, why);
                return;
            }
            if (now - g_skipT > kTimeout) Finish(false, "still on the ride 60 s after the skip");
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_ridetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_manual = std::strstr(buf, "manual") != nullptr;
    cs::EnableRideSkip(true);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("RideTest: probe on ({}), ride skip on; waiting for a ride", g_manual ? "manual" : "auto Space");
}
}  // namespace ridetest
