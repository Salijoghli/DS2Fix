// Photo mode check (see phototest.h). Steps run on the game thread's frame tick; each returns how long to wait before
// the next one (or kPoll to run again next frame).

#include "phototest.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "fixes/camera.h"
#include "fixes/appearance.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/hud.h"
#include "fixes/postfx.h"
#include "input.h"
#include "log.h"
#include "menu/native.h"
#include "menu/photomode.h"
#include "timing.h"

namespace phototest {
namespace {
namespace cam = fixes::camera;
namespace pm = menu::photomode;

constexpr double kPoll = -1, kAbort = 1e9;
double g_delay = 0;
std::vector<std::function<double()>> g_steps;
size_t g_step = 0;
double g_next = 0, g_stepStart = 0;
bool g_started = false, g_done = false;
timing::Sustain g_steady;
int g_fails = 0;
std::string g_failText, g_notes;

float g_fov0 = 1, g_rfov0 = 0, g_rfovPhoto = 0;
bool g_hud0 = false;
float g_cam0[3] = {}, g_free0[3] = {}, g_freeMoved[3] = {};
fixes::postfx::PhotoState g_fx0{};
unsigned g_shots0 = 0, g_errors0 = 0, g_applied0 = 0;
unsigned g_timeHeld0 = 0, g_grabs0 = 0, g_inputFrames0 = 0;
float g_freeStill[3] = {};
std::wstring g_testShot;
unsigned g_nearSkips0 = 0;
float g_nearGame = 0;
// Effects on Death: the gear to select for the effects part (option gear=deathgrip,voidwalker,...), and the effects
// he had (and of those, not drawn by the game itself) when photo mode opened.
struct GearRun {
    const char* name;
    int slot;  // radial slot (gearscroll::TestSelectGear)
};
std::vector<GearRun> g_gears;
size_t g_gearIndex = 0;
int g_gear0 = -1;  // the gear selected when the check started (selected again at the end)
int g_fxTotal0 = 0, g_fxHidden0 = 0;

void Fail(const std::string& what) {
    ++g_fails;
    g_failText += "; " + what;
    logger::Info("PhotoTest:   FAIL {}", what);
}
void Check(bool ok, const std::string& what) {
    if (ok) logger::Info("PhotoTest:   ok   {}", what);
    else Fail(what);
}
void Note(const std::string& what) {
    g_notes += "; " + what;
    logger::Info("PhotoTest:   note {}", what);
}
std::string F(const char* fmt, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, fmt, a, b, c, d);
    return buf;
}

// Death's mesh parts (and his weapons') read back from the scene pointers of their render objects.
void CheckDeathHidden(const char* what) {
    auto h = fixes::appearance::GetHideState();
    Check(h.bodyParts > 0 && h.drawn == 0,
          std::string(what) + F(": not drawn (%.0f mesh parts of his and %.0f of his weapons out of the scene, "
                                "%.0f in one)", h.bodyParts, h.weaponParts, h.drawn));
    if (h.weaponParts == 0) Note("no weapon mesh parts hidden (none equipped, or they are among his own parts)");
    if (h.gunParts > 0) logger::Info("PhotoTest:   a held pickup gun hidden too ({} mesh parts)", h.gunParts);
    logger::Info("PhotoTest:   {} bod{}{}; {} mesh parts of his gear and other items ({} items with parts), {} of {} "
                 "object(s) hanging on him", h.bodies, h.bodies == 1 ? "y" : "ies",
                 h.split ? " (split by Soul Splitter)" : "", h.itemParts, h.items, h.attachedParts, h.attached);
    if (h.retaken) logger::Info("PhotoTest:   the game put {} part(s) back meanwhile; taken out again", h.retaken);
    Check(h.walkFaults == 0, std::string(what) + F(": no guarded faults while looking through his visuals (%.0f)",
                                                    h.walkFaults));
}
void CheckDeathBack(const char* what) {
    auto h = fixes::appearance::GetHideState();
    Check(h.bodyParts + h.weaponParts + h.itemParts + h.attachedParts + h.gunParts == 0 && h.restoredParts > 0 &&
              h.restored == h.restoredParts && h.backInOwnScene == h.restoredParts,
          std::string(what) + F(": drawn again (%.0f of %.0f parts back in their own scene)", h.backInOwnScene,
                                h.restoredParts));
    int hidden = 0, total = fixes::appearance::DeathEffects(hidden);
    if (total >= 0)
        Check(h.effects == 0 && hidden == g_fxHidden0,
              std::string(what) + F(": his effects drawn as before (%.0f of %.0f not drawn, %.0f when photo mode "
                                    "opened; %.0f put back)",
                                    hidden, total, g_fxHidden0, h.effectsRestored));
}

// Photo mode just opened: the effects on Death as the game has them.
void NoteEffects0() {
    g_fxTotal0 = fixes::appearance::DeathEffects(g_fxHidden0);
    if (g_fxTotal0 < 0) Note("effects on Death can't be read (effect set not found)");
    else logger::Info("PhotoTest:   {} effects on Death ({} of them not drawn by the game)", g_fxTotal0, g_fxHidden0);
}

// Death hidden: every effect on him not drawn (read back from the effects themselves, and DS2Fix's own list).
void CheckEffectsHidden(const std::string& what) {
    auto h = fixes::appearance::GetHideState();
    int hidden = 0, total = fixes::appearance::DeathEffects(hidden);
    if (total < 0) return Fail(what + ": effects on Death can't be read");
    Check(h.effectsDrawn == 0 && hidden == total,
          what + F(": his effects not drawn (%.0f of %.0f; %.0f hidden by photo mode, %.0f of them drawn)", hidden, total,
                   h.effects, h.effectsDrawn));
    if (total == 0) Note(what + ": no effects on Death to hide");
    if (h.effectsRetaken) logger::Info("PhotoTest:   the game showed {} effect(s) again meanwhile; hidden again",
                                       h.effectsRetaken);
}

float Dist(const float* a, const float* b) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}
// Esc goes down now and up kEscHold later (OnTick): the game reads the key state once a frame, so a down and up sent
// together could fall between two reads and never be seen.
constexpr double kEscHold = 0.1;
bool g_escDown = false;
double g_escUpAt = 0;
void SendEsc(bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}
void TapEsc() {
    SendEsc(false);
    g_escDown = true;
    g_escUpAt = timing::Seconds() + kEscHold;
}
void ReleaseEsc(double now, bool force = false) {
    if (g_escDown && (force || now >= g_escUpAt)) {
        SendEsc(true);
        g_escDown = false;
    }
}
bool Waited(double s) { return timing::Seconds() - g_stepStart >= s; }

void AddGearSteps();

void BuildSteps() {
    g_steps.push_back([] {
        g_fov0 = fixes::fov::Scale();
        g_rfov0 = fixes::fov::RenderedFov();
        g_hud0 = fixes::hud::HiddenNow();
        float y, p;
        if (!cam::RenderedCamera(g_cam0, y, p)) Note("rendered camera not seen yet");
        logger::Info("PhotoTest: start: FOV x{:.2f} (rendered {:.2f} deg), HUD hidden by DS2Fix {}, camera ({:.0f}, {:.0f}, {:.0f})",
                     g_fov0, g_rfov0, g_hud0 ? 1 : 0, g_cam0[0], g_cam0[1], g_cam0[2]);
        TapEsc();
        return 0.0;
    });
    g_steps.push_back([] {
        if (!fixes::framelimiter::Paused()) return Waited(5.0) ? (Fail("the pause menu did not open"), kAbort) : kPoll;
        return 1.0;
    });
    g_steps.push_back([] {
        Check(menu::native::PhotoRowShown(), "the pause menu offers 'Photo mode'");
        menu::native::TestChoosePhotoRow();  // the row itself: the game resumes, photo mode opens
        return 0.0;
    });
    g_steps.push_back([] {
        if (!pm::Active()) return Waited(15.0) ? (Fail("photo mode did not open within 15 s"), kAbort) : kPoll;
        NoteEffects0();
        cam::SetProbe(true);
        g_applied0 = cam::FreeCamApplied();
        g_timeHeld0 = fixes::framelimiter::TimeHeldFrames();
        return 0.6;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        std::memcpy(g_free0, st.pos, sizeof g_free0);
        Check(fixes::framelimiter::Frozen(), "world frozen");
        Check(fixes::hud::HiddenNow(), "HUD hidden");
        Check(input::Blocked(), "game input blocked");
        Check(cam::FreeCamApplied() > g_applied0, F("free camera renders (%.0f frames)", cam::FreeCamApplied() - g_applied0));
        auto p = cam::Probe();
        Check(Dist(p.outPos, st.pos) < 1.0f, F("rendered camera = free camera (%.1f apart)", Dist(p.outPos, st.pos)));
        Check(Dist(st.pos, g_cam0) < 50.0f, F("free camera starts where the game camera was (%.1f apart)", Dist(st.pos, g_cam0)));
        Check(fixes::framelimiter::TimeHeldFrames() > g_timeHeld0,
              F("shader time held (%.0f frames)", fixes::framelimiter::TimeHeldFrames() - g_timeHeld0));
        g_grabs0 = st.grabs;
        pm::TestGrab();  // the still picture, now and 0.5 s later
        return 0.5;
    });
    g_steps.push_back([] {
        pm::TestGrab();
        return 0.0;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        if (st.grabs < g_grabs0 + 2) return Waited(3.0) ? (Fail("the frames were not read"), 0.0) : kPoll;
        pm::FrameDiff d;
        if (!pm::TestFrameDiff(d)) {
            Fail("the two frames could not be compared");
            return 0.0;
        }
        double changedPct = d.pixels ? 100.0 * d.changed / d.pixels : 100.0;
        double over8Pct = d.pixels ? 100.0 * d.over8 / d.pixels : 100.0;
        logger::Info("PhotoTest:   frames 0.5 s apart ({}x{}): {:.3f}% of pixels differ ({:.3f}% by more than 8), "
                     "largest {}, mean {:.3f}",
                     d.w, d.h, changedPct, over8Pct, d.maxDiff, d.meanAbs);
        Check(over8Pct < 0.05 && d.meanAbs < 0.1,
              F("frozen picture: frames 0.5 s apart the same (%.3f%% of pixels differ, %.3f%% by more than 8)", changedPct,
                over8Pct));
        if (d.changed && over8Pct < 0.05) Note(F("%.3f%% of pixels differ slightly between still frames", changedPct));
        // Focus loss: photo mode stays, input is not read.
        std::memcpy(g_freeStill, st.pos, sizeof g_freeStill);
        pm::TestFocusLoss(true);
        return 0.2;
    });
    g_steps.push_back([] {
        g_inputFrames0 = pm::GetStatus().inputFrames;
        return 0.5;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        Check(st.active && st.unfocused, "window not active: photo mode stays up, input paused");
        Check(st.inputFrames == g_inputFrames0, F("no input read while away (%.0f frames read)",
                                                  st.inputFrames - g_inputFrames0));
        Check(fixes::framelimiter::Frozen() && Dist(st.pos, g_freeStill) < 0.01f, "still frozen, camera where it was");
        pm::TestFocusLoss(false);
        return 0.3;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        Check(st.active && !st.unfocused && st.inputFrames > g_inputFrames0, "window back: input read again");
        g_fx0 = fixes::postfx::GetPhotoState();
        pm::TestMove(200, 60, 40, 30, -10, 8);
        pm::TestSetLook(std::fmin(g_fov0 + 0.3f, 2.5f), 2, 0.7f, true);
        return 1.0;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        std::memcpy(g_freeMoved, st.pos, sizeof g_freeMoved);
        auto p = cam::Probe();
        Check(Dist(p.outPos, st.pos) < 1.0f && Dist(st.pos, g_free0) > 150.0f,
              F("camera moved %.0f units, rendered there (%.1f apart)", Dist(st.pos, g_free0), Dist(p.outPos, st.pos)));
        float back[3] = {p.outBack[0], p.outBack[1], p.outBack[2]};
        float yaw = std::atan2(-back[1], -back[0]) * 57.29578f;
        Check(std::fabs(std::remainder(yaw - st.yaw, 360.0f)) < 1.0f,
              F("rendered view yaw %.1f = free camera yaw %.1f", yaw, st.yaw));
        g_rfovPhoto = fixes::fov::RenderedFov();
        Check(std::fabs(g_rfovPhoto - g_rfov0) > 0.5f, F("rendered FOV %.2f deg (was %.2f)", g_rfovPhoto, g_rfov0));
        auto fx = fixes::postfx::GetPhotoState();
        Check(fx.filterRuns > g_fx0.filterRuns, F("filter pass drawn (%.0f times)", fx.filterRuns - g_fx0.filterRuns));
        if (!st.deathVisualFound) Fail("Death's visual not found (or the scene calls)");
        else {
            CheckDeathHidden("Death hidden");
            CheckEffectsHidden("Death hidden");
        }
        pm::TestSetLook(std::fmin(g_fov0 + 0.3f, 2.5f), 8, 0.7f, false);  // G: shown; teal and orange
        pm::TestSetAdjust(1.2f, 1.1f, 1.3f, 3);
        g_fx0 = fixes::postfx::GetPhotoState();
        return 0.4;
    });
    g_steps.push_back([] {
        CheckDeathBack("G: Death shown");
        auto st = pm::GetStatus();
        Check(st.filter == 8 && st.brightness > 1.15f && st.grain > 0.4f &&
                  fixes::postfx::GetPhotoState().filterRuns > g_fx0.filterRuns,
              F("teal and orange, brightness %.0f%%, medium grain: look pass drawn", st.brightness * 100.0f));
        pm::TestSetAdjust(1, 1, 1, 0);
        pm::TestSetLook(std::fmin(g_fov0 + 0.3f, 2.5f), 2, 0.7f, true);  // G: hidden again
        return 0.4;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        CheckDeathHidden("G again: Death hidden again");
        CheckEffectsHidden("G again");
        g_shots0 = st.shots;
        g_errors0 = st.shotErrors;
        pm::TestShot();
        return 0.0;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        if (st.shots == g_shots0 && st.shotErrors == g_errors0)
            return Waited(8.0) ? (Fail("no screenshot within 8 s"), 0.0) : kPoll;
        if (st.shotErrors != g_errors0) {
            Fail("the screenshot failed (see PhotoMode line)");
            return 0.0;
        }
        std::string path = st.lastShot;
        unsigned char sig[8] = {};
        long size = 0;
        std::wstring wpath(path.size() + 1, L'\0');
        wpath.resize(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath.data(), static_cast<int>(wpath.size())));
        if (!wpath.empty()) wpath.pop_back();  // the terminator
        if (FILE* f = _wfopen(wpath.c_str(), L"rb")) {
            std::fread(sig, 1, 8, f);
            std::fseek(f, 0, SEEK_END);
            size = std::ftell(f);
            std::fclose(f);
        }
        static const unsigned char kPng[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        Check(std::memcmp(sig, kPng, 8) == 0 && size > 10000, "screenshot " + path + F(" is a PNG (%.0f bytes)", size));
        std::string steam = st.lastSteam;
        logger::Info("PhotoTest:   Steam: {}", steam);
        g_testShot = wpath;
        // Steam reads the file in the background: give it a moment before the test shot is deleted.
        return steam.rfind("added", 0) == 0 ? 3.0 : 0.3;
    });
    g_steps.push_back([] {
        if (DeleteFileW(g_testShot.c_str())) logger::Info("PhotoTest:   test screenshot deleted");
        return 0.0;
    });
    // Close-up: Death 40 units in front of the camera, no filter. The game's near fade (switch off) against photo
    // mode's (on): the frames are compared, and the near plane must be at most 3 while the switch is on.
    g_steps.push_back([] {
        pm::TestSetAdjust(1, 1, 1, 1);
        pm::TestSetLook(1.0f, 0, 0.0f, false);
        pm::TestCloseUp(40.0f);
        pm::SetKeepUnfaded(false);
        pm::SetCloseNear(false);
        g_nearSkips0 = pm::GetStatus().nearFadeSkips;
        return 0.5;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        g_nearGame = st.nearPlane;
        Check(st.nearFadeSkips == g_nearSkips0, "switches off: the game's near fade runs (none kept off)");
        g_grabs0 = st.grabs;
        pm::TestGrab();
        return 0.0;
    });
    g_steps.push_back([] {
        if (pm::GetStatus().grabs < g_grabs0 + 1) return Waited(3.0) ? (Fail("close-up frame not read"), 0.0) : kPoll;
        pm::SetKeepUnfaded(true);
        pm::SetCloseNear(true);
        pm::TestMove(0, 0, 0, 0, 0, 0);  // applies the switches
        return 0.5;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        g_grabs0 = st.grabs;
        pm::TestGrab();
        return 0.0;
    });
    g_steps.push_back([] {
        auto st = pm::GetStatus();
        if (st.grabs < g_grabs0 + 1) return Waited(3.0) ? (Fail("close-up frame not read"), 0.0) : kPoll;
        Check(fixes::fov::NearHooked() && st.nearPlane > 0.0f && st.nearPlane <= 3.01f,
              F("near plane %.2f with the switch on (the game's %.2f)", st.nearPlane, g_nearGame));
        if (st.nearFadeSkips > g_nearSkips0)
            Note(F("character near fade kept off at 40 units (%.0f draws, largest NearFadeStart %.0f)",
                   st.nearFadeSkips - g_nearSkips0, st.nearFadeMaxStart));
        else
            Note("no character near fade at 40 units (Death has none there, or it is not this path)");
        pm::FrameDiff d;
        if (pm::TestFrameDiff(d))
            Note(F("close-up, game's fade + near plane vs photo mode's: %.2f%% of pixels differ by more than 8, mean %.2f",
                   d.pixels ? 100.0 * d.over8 / d.pixels : 0.0, d.meanAbs));
        return 0.0;
    });
    g_steps.push_back([] {
        logger::Write("PhotoTest: exit (as Esc)");
        pm::TestExit();
        return 0.0;
    });
    g_steps.push_back([] {
        if (pm::Busy()) return Waited(10.0) ? (Fail("photo mode did not finish closing within 10 s"), 0.0) : kPoll;
        return 0.5;
    });
    g_steps.push_back([] {
        Check(fixes::framelimiter::Paused(), "the pause menu is back");
        Check(!fixes::framelimiter::Frozen(), "no freeze held");
        g_timeHeld0 = fixes::framelimiter::TimeHeldFrames();
        Check(fixes::hud::HiddenNow() == g_hud0, "HUD back to its own setting");
        Check(fixes::fov::Scale() == g_fov0, F("FOV scale back (x%.2f)", fixes::fov::Scale()));
        g_fx0 = fixes::postfx::GetPhotoState();
        g_applied0 = cam::FreeCamApplied();
        return 0.5;
    });
    g_steps.push_back([] {
        auto fx = fixes::postfx::GetPhotoState();
        Check(fx.filterRuns == g_fx0.filterRuns, "no filter any more");
        CheckDeathBack("Death back after leaving");
        Check(fixes::framelimiter::TimeHeldFrames() == g_timeHeld0, "shader time runs again");
        Check(cam::FreeCamApplied() == g_applied0, "free camera off");
        cam::SetProbe(false);
        TapEsc();
        return 0.0;
    });
    g_steps.push_back([] {
        if (!fixes::gamestate::InGameplay()) return Waited(6.0) ? (Fail("did not get back to gameplay"), kAbort) : kPoll;
        return 0.8;
    });
    g_steps.push_back([] {
        Check(!input::Blocked(), "game input no longer blocked");
        Check(std::fabs(fixes::fov::RenderedFov() - g_rfov0) < 0.05f,
              F("rendered FOV back (%.2f, was %.2f)", fixes::fov::RenderedFov(), g_rfov0));
        float now[3], y, p;
        cam::RenderedCamera(now, y, p);
        Check(Dist(now, g_cam0) < 60.0f && Dist(now, g_freeMoved) > 100.0f,
              F("rendered camera back at the game's (%.0f from the start, %.0f from the photo camera)", Dist(now, g_cam0),
                Dist(now, g_freeMoved)));
        return 0.0;
    });
    for (size_t i = 0; i < g_gears.size(); ++i) AddGearSteps();
}

// The effects part, once per gear of the gear= option: the gear selected in gameplay, photo mode opened from the pause
// menu, Death hidden (his effects not drawn), the F2 switch off (effects drawn again) and on, a focus loss, and leaving
// (effects exactly as before). Screenshots without the prompts at each stage (SHOT lines; 3 s each for the session).
constexpr double kShotWait = 3.0;  // s the session gets for each SHOT screenshot

void AddGearSteps() {
    auto shot = [](const char* stage) {
        logger::Info("PhotoTest: SHOT photo_{}_{}", g_gears[g_gearIndex].name, stage);
        return kShotWait;
    };
    g_steps.push_back([] {
        const GearRun& g = g_gears[g_gearIndex];
        logger::Info("PhotoTest: effects with {} selected", g.name);
        if (!fixes::gearscroll::TestSelectGear(g.slot)) Note(std::string(g.name) + " could not be selected (not owned?)");
        return 2.0;  // its hand effect starts
    });
    g_steps.push_back([] {
        TapEsc();
        return 0.0;
    });
    g_steps.push_back([] {
        if (!fixes::framelimiter::Paused()) return Waited(5.0) ? (Fail("the pause menu did not open"), kAbort) : kPoll;
        return 1.0;
    });
    g_steps.push_back([] {
        menu::native::TestChoosePhotoRow();
        return 0.0;
    });
    g_steps.push_back([] {
        if (!pm::Active()) return Waited(15.0) ? (Fail("photo mode did not open within 15 s"), kAbort) : kPoll;
        NoteEffects0();
        pm::TestShowControls(false);
        return 1.0;
    });
    g_steps.push_back([shot] { return shot("shown"); });
    g_steps.push_back([] {
        pm::TestSetLook(pm::GetStatus().fovScale, 0, 0.0f, true);  // G
        return 0.5;
    });
    g_steps.push_back([shot] {
        std::string what = std::string(g_gears[g_gearIndex].name) + ": Death hidden";
        CheckDeathHidden(what.c_str());
        CheckEffectsHidden(what);
        return shot("hidden");
    });
    g_steps.push_back([] {
        pm::SetHideEffects(false);  // the F2 switch
        return 0.4;
    });
    g_steps.push_back([shot] {
        int hidden = 0, total = fixes::appearance::DeathEffects(hidden);
        Check(hidden == g_fxHidden0 && fixes::appearance::GetHideState().effects == 0,
              F("switch off: his effects drawn again while he stays hidden (%.0f of %.0f not drawn, %.0f before)", hidden,
                total, g_fxHidden0));
        return shot("effects_only");
    });
    g_steps.push_back([] {
        pm::SetHideEffects(true);
        return 0.4;
    });
    g_steps.push_back([] {
        CheckEffectsHidden("switch on again");
        pm::TestFocusLoss(true);  // as alt-tab
        return 0.6;
    });
    g_steps.push_back([] {
        CheckEffectsHidden("window not active");
        pm::TestFocusLoss(false);
        return 0.4;
    });
    g_steps.push_back([] {
        CheckEffectsHidden("window back");
        pm::TestShowControls(true);
        pm::TestExit();
        return 0.0;
    });
    g_steps.push_back([] {
        if (pm::Busy()) return Waited(10.0) ? (Fail("photo mode did not finish closing within 10 s"), 0.0) : kPoll;
        return 0.5;
    });
    g_steps.push_back([] {
        CheckDeathBack((std::string(g_gears[g_gearIndex].name) + ": Death back after leaving").c_str());
        TapEsc();
        return 0.0;
    });
    g_steps.push_back([shot] {
        if (!fixes::gamestate::InGameplay()) return Waited(6.0) ? (Fail("did not get back to gameplay"), kAbort) : kPoll;
        double w = shot("back");
        ++g_gearIndex;
        return w;
    });
}

void Finish(const char* verdict, const std::string& why) {
    ReleaseEsc(0, true);
    if (pm::Active()) pm::TestExit();
    if (!g_gears.empty() && g_gear0 >= 0) fixes::gearscroll::TestSelectGear(g_gear0);  // the player's gear back
    cam::SetProbe(false);
    logger::Info("PhotoTest: RESULT {} {}", verdict, why);
    g_done = true;
}

void OnTick() {
    if (g_done) return;
    double now = timing::Seconds();
    ReleaseEsc(now);
    if (g_escDown) return;  // the next step once Esc is up again
    if (!g_started) {
        if (!g_steady.Update(fixes::gamestate::InGameplay() && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay))
            return;
        g_started = true;
        g_gear0 = fixes::gearscroll::ActiveRadialSlot();
        BuildSteps();
        g_next = g_stepStart = now;
    }
    if (fixes::framelimiter::Loading()) return Finish("SKIP", "a loading screen started" + g_failText);
    if (now < g_next) return;
    if (g_step >= g_steps.size()) {
        if (g_fails) return Finish("FAIL", std::to_string(g_fails) + " check(s) failed" + g_failText + g_notes);
        return Finish("PASS", "entered from the pause menu, frozen picture still, focus loss kept it, camera / look / "
                              "screenshot worked, everything restored" + g_notes);
    }
    double wait = g_steps[g_step]();
    if (wait == kPoll) return;
    if (wait >= kAbort) return Finish("FAIL", std::to_string(g_fails) + " check(s) failed" + g_failText + g_notes);
    ++g_step;
    g_next = now + wait;
    g_stepStart = g_next;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_phototest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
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
    // gear=<deathgrip|voidwalker|redemption|interdiction>[,...]: the effects part, once per gear (radial slots).
    std::string gears;
    if (const char* s = std::strstr(buf, "gear=")) {
        static const GearRun kKnown[] = {{"redemption", 0}, {"deathgrip", 1}, {"interdiction", 2}, {"voidwalker", 3}};
        std::string list(s + 5, std::strcspn(s + 5, "\r\n \t"));
        for (const GearRun& g : kKnown)
            if (list.find(g.name) != std::string::npos) g_gears.push_back(g);
        for (const GearRun& g : g_gears) gears += std::string(gears.empty() ? "" : ", ") + g.name;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("PhotoTest: probe on (delay {:.0f} s{}{})", g_delay, gears.empty() ? "" : "; effects with ", gears);
}
}  // namespace phototest
