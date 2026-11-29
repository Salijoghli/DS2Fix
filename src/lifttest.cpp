// Moving-platform camera test probe (see lifttest.h).

#include "lifttest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace lifttest {
namespace {
namespace cam = fixes::camera;

constexpr float kMinRise = 50.0f;      // Death's height must change this much for a ride to count
constexpr double kLogEvery = 0.5;      // log mode: sample interval during a ride (s)

enum class Step { WaitGameplay, Wait, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_timeout = 900, g_start = 0;
bool g_logOnly = false;
int g_wantRides = 1;
float g_tolerance = 6.0f;

struct Ride {
    bool active = false;
    double t0 = 0, lastLog = 0;
    unsigned frames = 0;
    float rel0 = 0, relMin = 0, relMax = 0, relEnd = 0;  // camera height - focus height
    float pitch0 = 0, pitchMin = 0, pitchMax = 0;
    float focus0 = 0, focusEnd = 0;
    float carried = 0;
};
Ride g_ride;
int g_counted = 0, g_failed = 0, g_seen = 0;
std::string g_problems;

void Finish(const char* verdict, const std::string& why) {
    logger::Info("LiftTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Sample(double now) {
    float camZ, focusZ, yaw = 0, pitch = 0;
    if (!cam::CameraAndFocusHeight(camZ, focusZ)) return;
    cam::GameView(yaw, pitch);
    float rel = camZ - focusZ;
    Ride& r = g_ride;
    if (r.frames++ == 0) {
        r.t0 = r.lastLog = now;
        r.rel0 = r.relMin = r.relMax = rel;
        r.pitch0 = r.pitchMin = r.pitchMax = pitch;
        r.focus0 = focusZ;
        logger::Info("LiftTest: ride {} started: camera {:+.1f} above Death's focus, pitch {:.1f}", g_seen, rel, pitch);
    }
    r.relMin = std::min(r.relMin, rel);
    r.relMax = std::max(r.relMax, rel);
    r.pitchMin = std::min(r.pitchMin, pitch);
    r.pitchMax = std::max(r.pitchMax, pitch);
    r.relEnd = rel;
    r.focusEnd = focusZ;
    if (g_logOnly && now - r.lastLog >= kLogEvery) {
        r.lastLog = now;
        logger::Info("LiftTest:   t {:.1f} s: Death {:+.0f}, camera above focus {:+.1f} (start {:+.1f}), pitch {:.1f}",
                     now - r.t0, focusZ - r.focus0, rel, r.rel0, pitch);
    }
}

void EndRide() {
    Ride& r = g_ride;
    r.active = false;
    float rise = r.focusEnd - r.focus0;
    float dev = std::max(std::fabs(r.relMax - r.rel0), std::fabs(r.relMin - r.rel0));
    float pdev = std::max(std::fabs(r.pitchMax - r.pitch0), std::fabs(r.pitchMin - r.pitch0));
    bool counts = r.frames && std::fabs(rise) >= kMinRise;
    bool ok = dev <= g_tolerance;
    logger::Info("LiftTest: ride {} ended after {:.1f} s ({} frames): Death {:+.0f}, camera carried {:+.0f}; camera "
                 "above focus {:+.1f} at the start, {:+.1f}..{:+.1f} during, {:+.1f} at the end (max deviation {:.1f}, "
                 "tolerance {:.0f}); pitch deviation {:.1f} deg{}",
                 g_seen, timing::Seconds() - r.t0, r.frames, rise, r.carried, r.rel0, r.relMin, r.relMax, r.relEnd,
                 dev, g_tolerance, pdev,
                 counts ? (ok ? "" : " -> too far off") : " (not counted: Death moved less than 50 units)");
    if (!counts) return;
    ++g_counted;
    if (!ok) {
        ++g_failed;
        g_problems += std::format("; ride {}: camera-to-Death height off by {:.1f}", g_seen, dev);
    }
    if (g_counted < g_wantRides) return;
    if (g_logOnly) return Finish("LOGGED", std::format("{} ride(s) logged", g_counted));
    Finish(g_failed ? "FAIL" : "PASS",
           std::format("{} ride(s), camera height relative to Death kept within {:.0f} units{}", g_counted,
                       g_tolerance, g_problems));
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && !cam::ScriptedCameraActive(), now, 30,
                                 2.0 + g_delay))
                return;
            g_start = now;
            g_step = Step::Wait;
            logger::Info("LiftTest: waiting for a moving platform ride (ride a lift and stand still on it; {} ride(s), "
                         "timeout {:.0f} s{})",
                         g_wantRides, g_timeout, g_logOnly ? ", log only" : "");
            return;
        case Step::Wait: {
            cam::RideState rs = cam::Ride();
            if (rs.riding) {
                if (!g_ride.active) {
                    g_ride = Ride{};
                    g_ride.active = true;
                    ++g_seen;
                }
                g_ride.carried = rs.carried;
                Sample(now);
                return;
            }
            if (g_ride.active) {
                g_ride.carried = rs.carried;
                EndRide();
                return;
            }
            if (now - g_start > g_timeout)
                Finish("SKIP", std::format("no moving platform ride within {:.0f} s ({} counted)", g_timeout,
                                           g_counted));
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_lifttest";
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
    if (const char* s = std::strstr(buf, "timeout=")) {
        double d = std::atof(s + 8);
        if (d >= 10 && d <= 7200) g_timeout = d;
    }
    if (const char* s = std::strstr(buf, "rides=")) {
        int n = std::atoi(s + 6);
        if (n >= 1 && n <= 10) g_wantRides = n;
    }
    if (const char* s = std::strstr(buf, "tolerance=")) {
        float t = static_cast<float>(std::atof(s + 10));
        if (t > 0 && t <= 100) g_tolerance = t;
    }
    // "log" as a word of its own (not part of another key).
    for (const char* s = buf; (s = std::strstr(s, "log")) != nullptr; s += 3) {
        bool start = s == buf || !std::isalnum(static_cast<unsigned char>(s[-1]));
        bool end = !std::isalnum(static_cast<unsigned char>(s[3]));
        if (start && end) g_logOnly = true;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("LiftTest: probe on ({}; {} ride(s), tolerance {:.0f} units, delay {:.0f} s)",
                 g_logOnly ? "log only" : "check", g_wantRides, g_tolerance, g_delay);
}
}  // namespace lifttest
