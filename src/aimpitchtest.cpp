// Aim pitch probe (see aimpitchtest.h). Input goes in through input::Send like a real mouse / keyboard, on the game
// thread at the start of a frame (framelimiter tick), so the game reads it through its normal raw input path.

#include "aimpitchtest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "aimpitchlogic.h"
#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace aimpitchtest {
namespace {
namespace cam = fixes::camera;

// GameplayCommandId (sequential ids, names from the game's table 0x1402685F8). The gear button is GAMEPLAY_POWERATTACK
// (0x1B; middle mouse by default): it uses the active gear, and fires it (Redemption shot, Deathgrip, Voidwalker portal)
// while AIMMODE is held. Primary attack (left mouse) ends the aim with a scythe attack. With a pickup gun in hand the
// input context is 6 and its fire is GAMEPLAY_FIRE_WEAPON there.
constexpr int kCmdGunAim = 0x13, kCmdAimMode = 0x17, kCmdGearUse = 0x1B, kCmdFire = 0x20, kCmdFire2 = 0x21;
constexpr int kGunContext = 6;                                         // input context with a pickup gun in hand
constexpr long kStep = 25;                                             // mouse counts per frame while moving

enum class Step { WaitGameplay, Aim, Settle, Up, Top, Fire, Down, Bottom, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_secs = 3, g_t0 = 0, g_lastLog = 0;
bool g_off = false, g_fire = true, g_shot1 = false, g_shot2 = false;
float g_up = aimpitch::kDefaultUp;
int g_aimKey = 0, g_fireKey = 0;
bool g_aimDown = false, g_fireDown = false;
bool g_prevOn = true;  // aim higher as it was before the run (put back at the end)
float g_prevUp = aimpitch::kDefaultUp;
unsigned g_updates0 = 0, g_kept0 = 0;

// What the run saw.
float g_maxPitch = -1e9f, g_minPitch = 1e9f, g_minAboveFeet = 1e9f, g_minAboveKept = 1e9f, g_minDist = 1e9f;
float g_topRayDiff = NAN, g_bottomRayDiff = NAN;
cam::AimPitchSample g_top{}, g_bottom{};
float g_fireYawDiff = NAN, g_firePitchDiff = NAN;  // player aim angles (+0xA70 / +0xA74) - view, at the shot
unsigned g_seenUpdates = 0;                          // aim camera updates as of the last tick they grew
double g_seenT = 0;
bool g_aimLost = false;                              // the aim camera stopped (aim ended) during the run
unsigned g_reaims = 0;

template <class T>
T Rd(uintptr_t p, T fallback) {
    if (!p) return fallback;
    __try {
        return *reinterpret_cast<const T*>(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}
// The player's aim yaw / pitch (+0xA70 / +0xA74): the aim camera copies its aim ray there each update; the gear and
// weapon code builds its fire direction from them.
bool PlayerAim(float& yaw, float& pitch) {
    auto p = reinterpret_cast<uintptr_t>(fixes::gun::test::Player());
    yaw = Rd<float>(p ? p + 0xA70 : 0, NAN);
    pitch = Rd<float>(p ? p + 0xA74 : 0, NAN);
    return std::isfinite(yaw) && std::isfinite(pitch);
}
float AngleDiff(float a, float b) {
    float d = std::fmod(a - b, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}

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

void MouseMove(long dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    in.mi.dy = dy;
    input::Send(in);
}

float AboveFeet(const cam::AimPitchSample& s) { return s.cam[2] - (s.focus[2] - s.focusAbove); }
float FocusDist(const cam::AimPitchSample& s) {
    float dx = s.cam[0] - s.focus[0], dy = s.cam[1] - s.focus[1], dz = s.cam[2] - s.focus[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// The aim ray against the view: the ray's pitch is above the horizon, the view's in game units (90 = level).
float RayDiff(const cam::AimPitchSample& s) { return s.rayPitch - (s.viewPitch - aimpitch::kLevel); }

std::string SampleText(const cam::AimPitchSample& s) {
    return std::format("pitch {:.1f} (view {:.1f}, {:+.1f} from level), aim ray pitch {:+.1f} yaw {:.1f} (ray - view "
                       "{:+.2f}), view yaw {:.1f}; limits: desc {:.0f} / {:.0f}, used up {:.0f}, orbit {:.1f}; camera {:.0f} above "
                       "Death's feet, {:.0f} from the focus point (focus {:.0f} above the feet); view only turned in "
                       "{} of {} updates, last move ({:.0f}, {:.0f}, {:.0f})",
                       s.pitch, s.viewPitch, s.viewPitch - aimpitch::kLevel, s.rayPitch, s.rayYaw, RayDiff(s), s.viewYaw,
                       s.gameMin, s.gameMax, s.max, s.orbitMax, AboveFeet(s), FocusDist(s), s.focusAbove,
                       s.kept - g_kept0, s.updates - g_updates0, s.moved[0], s.moved[1], s.moved[2]);
}

void Track(const cam::AimPitchSample& s, unsigned keptBefore) {
    g_maxPitch = std::max(g_maxPitch, s.pitch);
    g_minPitch = std::min(g_minPitch, s.pitch);
    g_minAboveFeet = std::min(g_minAboveFeet, AboveFeet(s));
    g_minDist = std::min(g_minDist, FocusDist(s));
    if (s.kept != keptBefore) g_minAboveKept = std::min(g_minAboveKept, AboveFeet(s));
}

void ReleaseKeys() {
    if (g_fireDown) SendVk(g_fireKey, true);
    if (g_aimDown) SendVk(g_aimKey, true);
    g_fireDown = g_aimDown = false;
}

void Finish(const char* verdict, const std::string& why) {
    ReleaseKeys();
    cam::SetAimHigh(g_prevOn, g_prevUp);
    logger::Info("AimPitchTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Go(Step s, double now) {
    g_step = s;
    g_t0 = now;
    g_lastLog = 0;
}

unsigned g_lastKept = 0;

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    bool play = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (g_step == Step::WaitGameplay) {
        if (!g_steady.Update(play, now, 10, 2.0 + g_delay)) return;
        g_prevOn = cam::AimHighEnabled();
        g_prevUp = cam::AimHighDegrees();
        cam::SetAimHigh(!g_off, g_up);
        bool gun = fixes::gun::test::InputContextNow() == kGunContext;
        g_aimKey = gun ? fixes::keybinds::ContextInput(kCmdGunAim, kGunContext) : fixes::keybinds::GameplayInput(kCmdAimMode);
        if (!g_aimKey) g_aimKey = VK_RBUTTON;
        logger::Info("AimPitchTest: input map (VK): aim mode {:#x}, gear button {:#x}, fire {:#x} / {:#x} (context 6: "
                     "{:#x} / {:#x}), gun aim (context 6) {:#x}",
                     fixes::keybinds::GameplayInput(kCmdAimMode), fixes::keybinds::GameplayInput(kCmdGearUse),
                     fixes::keybinds::GameplayInput(kCmdFire), fixes::keybinds::GameplayInput(kCmdFire2),
                     fixes::keybinds::ContextInput(kCmdFire, kGunContext),
                     fixes::keybinds::ContextInput(kCmdFire2, kGunContext),
                     fixes::keybinds::ContextInput(kCmdGunAim, kGunContext));
        cam::AimPitchSample s = cam::AimPitch();
        g_updates0 = s.updates;
        g_kept0 = s.kept;
        logger::Info("AimPitchTest: start ({}; aim higher {}, up to {:.0f} degrees), aim key {:#x}, mouse {} counts per "
                     "frame for {:.1f} s",
                     gun ? "pickup gun" : "gear", g_off ? "off" : "on", g_up, g_aimKey, kStep, g_secs);
        SendVk(g_aimKey, false);
        g_aimDown = true;
        return Go(Step::Aim, now);
    }
    if (!play) {
        if (now - g_t0 > 30) Finish("SKIP", "left gameplay");
        return;
    }
    cam::AimPitchSample s = cam::AimPitch();
    double t = now - g_t0;
    bool logNow = t - g_lastLog >= 0.25;
    if (logNow) g_lastLog = t;
    if (s.updates != g_seenUpdates) {
        g_seenUpdates = s.updates;
        g_seenT = now;
    }
    // The aim camera stopped running (the aim ended): samples from here on would be stale. Log it and aim again.
    const bool aiming = now - g_seenT < 0.3;
    if (!aiming && g_step != Step::Aim) {
        if (!g_aimLost) logger::Info("AimPitchTest: the aim camera stopped (aim ended) at step {}", static_cast<int>(g_step));
        g_aimLost = true;
        if (g_aimDown && g_reaims < 3 && now - g_seenT > 0.5) {
            ++g_reaims;
            SendVk(g_aimKey, true);
            SendVk(g_aimKey, false);
            g_seenT = now;  // give it time to come back
            logger::Write("AimPitchTest: aim key pressed again");
        }
    }
    if (g_step != Step::Aim && aiming && s.updates > g_updates0) Track(s, g_lastKept);
    g_lastKept = s.kept;
    switch (g_step) {
        case Step::Aim:
            if (s.updates > g_updates0 + 5) {
                logger::Info("AimPitchTest: aiming: {}", SampleText(s));
                return Go(Step::Settle, now);
            }
            if (t > 3) Finish("SKIP", "the aim camera never ran (no aimable gear selected?)");
            return;
        case Step::Settle:
            if (t < 0.7) return;
            logger::Info("AimPitchTest: at rest: {}", SampleText(s));
            logger::Write("AimPitchTest: SHOT aimpitch_start");
            return Go(Step::Up, now);
        case Step::Up:
            MouseMove(-kStep);
            if (logNow) logger::Info("AimPitchTest: up {:.2f} s: {}", t, SampleText(s));
            if (t >= g_secs) Go(Step::Top, now);
            return;
        case Step::Top:
            if (t < 0.6) return;
            g_top = s;
            g_topRayDiff = RayDiff(s);
            logger::Info("AimPitchTest: top: {}", SampleText(s));
            logger::Write("AimPitchTest: SHOT aimpitch_top");
            return Go(g_fire ? Step::Fire : Step::Down, now);
        case Step::Fire:
            if (!g_fireDown && t < 0.1) {
                // The fire input as it applies now, while aiming: the gun's fire in context 6, else the gear button.
                int ctx = fixes::gun::test::InputContextNow();
                g_fireKey = ctx == kGunContext ? fixes::keybinds::ContextInput(kCmdFire, kGunContext)
                                               : fixes::keybinds::GameplayInput(kCmdGearUse);
                if (!g_fireKey) g_fireKey = VK_MBUTTON;
                float py = NAN, pp = NAN;
                PlayerAim(py, pp);
                g_fireYawDiff = AngleDiff(py, s.rayYaw);
                g_firePitchDiff = pp - (s.viewPitch - aimpitch::kLevel);
                logger::Info("AimPitchTest: fire (input context {}, key {:#x}) at: {}; player aim yaw {:.1f} pitch {:+.1f} "
                             "(pitch - view {:+.2f}, yaw - aim ray yaw {:+.2f})",
                             ctx, g_fireKey, SampleText(s), py, pp, g_firePitchDiff, g_fireYawDiff);
                SendVk(g_fireKey, false);
                g_fireDown = true;
                g_shot1 = g_shot2 = false;
            } else if (g_fireDown && t >= 0.1) {
                SendVk(g_fireKey, true);
                g_fireDown = false;
            }
            if (!g_shot1 && t >= 0.25) {
                g_shot1 = true;
                logger::Write("AimPitchTest: SHOT aimpitch_fire1");
            }
            if (!g_shot2 && t >= 0.6) {
                g_shot2 = true;
                logger::Info("AimPitchTest: after the shot ({}): {}", aiming ? "still aiming" : "aim ENDED",
                             SampleText(s));
                logger::Write("AimPitchTest: SHOT aimpitch_fire2");
            }
            if (t >= 1.5) Go(Step::Down, now);
            return;
        case Step::Down:
            MouseMove(kStep);
            if (logNow) logger::Info("AimPitchTest: down {:.2f} s: {}", t, SampleText(s));
            if (t >= g_secs * 1.5) Go(Step::Bottom, now);
            return;
        case Step::Bottom: {
            if (t < 0.6) return;
            g_bottom = s;
            g_bottomRayDiff = RayDiff(s);
            logger::Info("AimPitchTest: bottom: {}", SampleText(s));
            logger::Write("AimPitchTest: SHOT aimpitch_bottom");
            std::string why = std::format(
                "aim higher {}: top pitch {:.1f} ({:+.1f} from level; limit used {:.0f}, game {:.0f}), bottom {:.1f} "
                "({:+.1f}; game {:.0f}); aim ray - view at rest: top {:+.2f}, bottom {:+.2f}; camera lowest {:.0f} above "
                "Death's feet ({:.0f} while only the view turned), nearest {:.0f} to the focus point; view only turned "
                "in {} updates; at the shot player aim - view: pitch {:+.2f}, yaw - aim ray {:+.2f}; aim ended during the "
                "run: {}",
                g_top.on ? "on" : "off", g_maxPitch, g_maxPitch - aimpitch::kLevel, g_top.max, g_top.gameMax,
                g_minPitch, g_minPitch - aimpitch::kLevel, g_top.gameMin, g_topRayDiff, g_bottomRayDiff,
                g_minAboveFeet, g_minAboveKept > 1e8f ? NAN : g_minAboveKept, g_minDist, s.kept - g_kept0,
                g_firePitchDiff, g_fireYawDiff, g_aimLost ? "YES" : "no");
            bool reached = g_maxPitch >= g_top.max - 1.0f && g_maxPitch <= g_top.max + 0.5f;
            bool ray = std::fabs(g_topRayDiff) <= 1.5f && std::fabs(g_bottomRayDiff) <= 1.5f;
            bool floor = g_minAboveKept > 1e8f || g_minAboveKept >= aimpitch::kFloor - 5.0f;
            bool shot = !g_fire || (std::fabs(g_firePitchDiff) <= 1.5f && std::fabs(g_fireYawDiff) <= 1.5f);
            bool live = aiming && g_minPitch < g_top.max - 5.0f;  // the bottom sample is a live one
            Finish(reached && ray && floor && shot && live && !g_aimLost ? "PASS" : "FAIL", why);
            return;
        }
        default:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_aimpitchtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) g_delay = std::clamp(std::atof(s + 6), 0.0, 3600.0);
    if (const char* s = std::strstr(buf, "secs=")) g_secs = std::clamp(std::atof(s + 5), 0.5, 30.0);
    if (const char* s = std::strstr(buf, "up=")) g_up = static_cast<float>(std::atof(s + 3));
    g_up = std::clamp(g_up, aimpitch::kMinUp, aimpitch::kMaxUp);
    g_off = std::strstr(buf, "off") != nullptr;
    g_fire = std::strstr(buf, "fire=0") == nullptr;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("AimPitchTest: probe on (aim higher {} for the session, up {:.0f}; mouse up {:.1f} s{})",
                 g_off ? "off" : "on", g_up, g_secs, g_fire ? ", one shot at the top" : "");
}
}  // namespace aimpitchtest
