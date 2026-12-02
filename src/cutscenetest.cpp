// In-game scene skip test probe (see cutscenetest.h).
//
// Keys are sent with SendInput like a real keyboard, on the game thread, so they reach the game through its raw input
// (the game's skip prompt reads its keyboard device) and DS2Fix's skip key check (GetAsyncKeyState) alike.

#include "cutscenetest.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "config.h"
#include "fixes/camera.h"
#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "timing.h"

namespace cutscenetest {
namespace {
namespace cs = fixes::cutsceneskip;

constexpr double kPress = 0.1;     // key held
constexpr double kAfter = 5.0;     // wait for the stop / module / camera after the skip
constexpr double kAfterWatch = 45.0;  // ... and for the control-back watch (until the scene's natural end + 1 s)
constexpr float kKeyAt = 1.2f;     // scene time of the skip key press
constexpr float kPromptAt = 2.4f;  // scene time of the first prompt press (the game shows the prompt after 2 s)
constexpr double kPromptGap = 0.6;

enum class Mode { Key, Prompt, Esc, Request, EscPrompt };
enum class Step { Wait, Run, After, Done };

int g_scenes = 3;
int g_first = 0;  // mode of the first scene (flag file first=<n>)
int g_index = 0;  // scene being tested (0-based)
int g_passed = 0, g_failed = 0;
Step g_step = Step::Wait;
unsigned g_serial = 0;  // scene in Run
double g_t = 0;         // Run: when the last press started; After: when the skip happened
int g_presses = 0;
bool g_down = false;
int g_downKey = 0;
double g_hold = kPress;  // how long the key in g_downKey is held
std::string g_name;
float g_skipFrom = 0;  // the scene holds a skip asked for earlier until this scene time (cutscenetimed.h)
bool g_loggedWait = false;

// What happened to the scene under test (filled by the listener).
bool g_skipped = false, g_reachedEnd = false, g_stopped = false, g_moduleSeen = false, g_moduleSkipped = false;
int g_fired = 0, g_muted = 0;
std::string g_reason, g_module;
double g_stopAt = 0;
bool g_cameraBack = false;
bool g_paused = false;     // the pause menu opened after the skip
double g_skipT = 0;        // After: when the skip was seen
int g_escAgain = 0;        // Esc mode: 1 = second Esc sent inside the post-skip guard
unsigned g_keptBefore = 0;  // EscPrompt mode: cutsceneskip::EndGuardKept() at the scene start
cs::AfterSkipInfo g_afterBefore;  // control-back counters at the scene start

Mode ModeOf(int i) {
    i += g_first;
    return i == 0 ? Mode::Key : i == 1 ? Mode::Prompt : i == 2 ? Mode::Esc : i == 3 ? Mode::Request : Mode::EscPrompt;
}
const char* ModeName(Mode m) {
    return m == Mode::Key      ? "skip key"
           : m == Mode::Prompt ? "game's skip prompt"
           : m == Mode::Esc    ? "Esc"
           : m == Mode::Request ? "skip request"
                                : "game's skip prompt confirmed with Esc, let go after the scene";
}

bool PauseMenuUp() {
    return std::strstr(fixes::gamestate::ActiveWindowName(), "pausemenu") != nullptr ||
           std::strncmp(fixes::gamestate::Reason(), "paused", 6) == 0;
}

void SendVk(int vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void Release() {
    if (g_down) SendVk(g_downKey, true);
    g_down = false;
}

void Press(int vk, double now, double hold = kPress) {
    SendVk(vk, false);
    g_down = true;
    g_downKey = vk;
    g_hold = hold;
    g_t = now;
    ++g_presses;
}

void OnEvent(const cs::Event& e) {
    if (g_step != Step::Run && g_step != Step::After) return;
    switch (e.kind) {
        case cs::Event::Skipped:
            g_skipped = true;
            g_reachedEnd = e.reachedEnd;
            g_fired = e.fired;
            g_muted = e.muted;
            g_reason = e.reason;
            break;
        case cs::Event::Stopped:
            g_stopped = true;
            g_stopAt = timing::Seconds();
            break;
        case cs::Event::ModuleDone:
            g_moduleSeen = true;
            g_moduleSkipped = e.skipped;
            g_module = e.name;
            break;
    }
}

// The F2 menu blocks the game's input and DS2Fix's skip keys: closed before the probe presses anything.
void CloseMenu() {
    if (!menu::IsOpen()) return;
    menu::Close();
    logger::Write("CutsceneTest: F2 menu was open; closed it before pressing");
}

void StartScene(const cs::Current& c) {
    g_serial = c.serial;
    g_name = c.name[0] ? c.name : "(unnamed)";
    g_step = Step::Run;
    g_presses = 0;
    g_skipped = g_reachedEnd = g_stopped = g_moduleSeen = g_moduleSkipped = g_cameraBack = g_paused = false;
    g_escAgain = 0;
    g_keptBefore = cs::EndGuardKept();
    g_afterBefore = cs::AfterSkipNow();
    g_fired = g_muted = 0;
    g_reason.clear();
    g_module.clear();
    g_skipFrom = c.skipFrom;
    logger::Info("CutsceneTest: scene {} {} ({:.1f} s) seen at {:.1f} s, testing the {}; skip point {:.1f} s{}",
                 g_index + 1, g_name, c.length, c.time, ModeName(ModeOf(g_index)), c.skipFrom,
                 c.noSkip ? " (not skippable)" : c.skipFrom > 0 ? " (an earlier skip is held until then)" : "");
    CloseMenu();
}

void Verdict() {
    Release();
    std::string why;
    bool ok = true;
    auto need = [&](bool cond, const char* text) {
        if (!cond) {
            ok = false;
            why += why.empty() ? "" : "; ";
            why += text;
        }
    };
    need(g_skipped, "not skipped");
    need(!g_skipped || g_reachedEnd, "fast-forward did not reach the end");
    need(!g_skipped || g_stopped, "instance never stopped");
    need(!g_moduleSeen || !g_moduleSkipped, "the CinematicModule was told 'skipped' (onSkipped, not onCinematicComplete)");
    need(!g_stopped || g_cameraBack, "camera still cinematic 5 s after the stop");
    need(!g_paused, "the pause menu opened after the skip (the skipping press reached the game)");
    bool escPrompt = ModeOf(g_index) == Mode::EscPrompt;
    unsigned kept = cs::EndGuardKept() - g_keptBefore;
    // Control back: nothing of the scene's script holds Death after its natural end (Z4_LD_08 Intro_Cine: a late
    // scripted walk). The watch's own ends are counted; a hold still there at its end is a failure.
    auto after = cs::AfterSkipNow();
    unsigned resets = after.resets - g_afterBefore.resets, given = after.controlGiven - g_afterBefore.controlGiven;
    if (cs::ControlBack())
        need(!g_skipped || !after.held, "Death still in a scripted walk / cinematic idle after the scene's end");
    if (escPrompt) {
        cs::SetEscToGame(false);
        need(!g_skipped || g_reason == "skip prompt", "not skipped by the game's prompt (the Esc didn't confirm it)");
        need(!g_skipped || kept > 0, "the Esc release after the scene was not kept from the game");
    }
    if (ok) ++g_passed;
    else ++g_failed;
    logger::Info("CutsceneTest: scene {} {} via {} ({}): control back after the skip: {} scripted move state(s) "
                 "ended, control given back {}x{}",
                 g_index + 1, g_name, ModeName(ModeOf(g_index)), g_reason.empty() ? "-" : g_reason, resets, given,
                 cs::ControlBack() ? "" : " (switched off in F2 Dev > Testing)");
    logger::Info("CutsceneTest: scene {} {} via {} ({}): {} timed events fired, {} muted, stopped {}, module {}, "
                 "camera back {}, pause menu {}{}{} -> {}{}",
                 g_index + 1, g_name, ModeName(ModeOf(g_index)), g_reason.empty() ? "-" : g_reason, g_fired, g_muted,
                 g_stopped ? 1 : 0,
                 g_moduleSeen ? (g_module + (g_moduleSkipped ? " told skipped" : " told finished (onCinematicComplete)"))
                              : std::string("none (scene not played by a CinematicModule)"),
                 g_cameraBack ? 1 : 0, g_paused ? "OPENED" : "not opened",
                 g_escAgain ? " (a second Esc right after the skip too)" : "",
                 escPrompt ? std::string(", Esc kept after the scene ") + std::to_string(kept) + "x" : std::string(),
                 ok ? "ok" : "WRONG: ", why);
    ++g_index;
    g_step = g_index >= g_scenes ? Step::Done : Step::Wait;
    g_loggedWait = false;
    if (g_step == Step::Done)
        logger::Info("CutsceneTest: RESULT {} {} of {} scenes skipped with their end events", g_failed ? "FAIL" : "PASS",
                     g_passed, g_scenes);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_down && now - g_t >= g_hold) Release();
    auto c = cs::Now();
    switch (g_step) {
        case Step::Wait:
            if (!g_loggedWait) {
                g_loggedWait = true;
                logger::Info("CutsceneTest: waiting for scene {} of {} (any in-engine scene without a game skip)",
                             g_index + 1, g_scenes);
            }
            if (c.active && c.serial != g_serial) StartScene(c);
            return;
        case Step::Run: {
            if (g_skipped) {
                if (ModeOf(g_index) != Mode::EscPrompt) Release();  // EscPrompt: held on past the scene's end
                g_step = Step::After;
                g_skipT = now;
                return;
            }
            if (!c.active || c.serial != g_serial) {  // ended by itself before the press got through
                Release();
                cs::SetEscToGame(false);
                logger::Info("CutsceneTest: scene {} ended before the skip ({} presses sent); waiting for a longer one",
                             g_name, g_presses);
                g_step = Step::Wait;
                g_loggedWait = false;
                return;
            }
            Mode m = ModeOf(g_index);
            CloseMenu();
            if (m == Mode::Key && g_presses == 0 && c.time >= kKeyAt) {
                int key = config::GetKey(L"CutsceneSkip", L"Key", VK_SPACE);
                logger::Info("CutsceneTest: pressing the skip key {:#x} at {:.1f} s", key, c.time);
                Press(key, now);
            } else if (m == Mode::EscPrompt && g_presses == 0 && c.time >= kPromptAt) {
                logger::Info("CutsceneTest: pressing Enter (shows the game's prompt) at {:.1f} s", c.time);
                Press(VK_RETURN, now);
            } else if (m == Mode::EscPrompt && g_presses == 1 && !g_down && now - g_t >= kPromptGap) {
                // As in the game's own cutscenes: the Esc reaches the game, confirms its prompt, and is let go only
                // after the scene has ended (held 0.3 s). Its release must not open the pause menu.
                cs::SetEscToGame(true);
                logger::Info("CutsceneTest: pressing Esc (to the game, confirms its prompt; held 0.3 s) at {:.1f} s",
                             c.time);
                Press(VK_ESCAPE, now, 0.3);
            } else if (m == Mode::Prompt && ((g_presses == 0 && c.time >= kPromptAt) ||
                                             (g_presses == 1 && !g_down && now - g_t >= kPromptGap))) {
                logger::Info("CutsceneTest: pressing Enter ({} of 2) at {:.1f} s", g_presses + 1, c.time);
                Press(VK_RETURN, now);
            } else if (m == Mode::Esc && g_presses == 0 && c.time >= kKeyAt) {
                logger::Info("CutsceneTest: pressing Esc at {:.1f} s", c.time);
                Press(VK_ESCAPE, now);
            } else if (m == Mode::Request && g_presses == 0 && c.time >= kKeyAt) {
                ++g_presses;
                g_t = now;
                logger::Info("CutsceneTest: requesting the skip at {:.1f} s", c.time);
                cs::RequestSkip();
            }
            // A press before the scene's skip point waits for it (the scene's script runs timed steps until then):
            // not skipped = 3 s after the last press and 1 s past that point.
            if (g_presses > 0 && !g_down && now - g_t > 3.0 && c.time >= g_skipFrom + 1.0f &&
                ((m != Mode::Prompt && m != Mode::EscPrompt) || g_presses >= 2)) {
                logger::Info("CutsceneTest: scene {} not skipped 3 s after the last press (skip point {:.1f} s, now "
                             "{:.1f} s)",
                             g_name, g_skipFrom, c.time);
                Verdict();
            }
            return;
        }
        case Step::After:
            if (!g_paused && PauseMenuUp()) {
                g_paused = true;
                logger::Info("CutsceneTest: pause menu opened {:.2f} s after the skip", now - g_skipT);
            }
            // Esc mode: a second Esc right after the first one's release, inside the post-skip guard.
            if (ModeOf(g_index) == Mode::Esc && g_escAgain == 0 && !g_down && now - g_skipT >= 0.08) {
                g_escAgain = 1;
                logger::Write("CutsceneTest: pressing Esc again right after the skip");
                Press(VK_ESCAPE, now);
            }
            if (g_stopped && !g_cameraBack && now - g_stopAt > 0.2 && !fixes::camera::ScriptedCameraActive())
                g_cameraBack = true;
            // At least 1.5 s after the skip: the pause menu came ~0.1 s after the skip when the press got through.
            // And the control-back watch has ended (the scene's natural end + 1 s), so a late scripted step is seen.
            if ((g_stopped && g_cameraBack && (g_moduleSeen || now - g_stopAt > 2.0) && now - g_stopAt > 1.5 &&
                 !cs::AfterSkipNow().watching) ||
                (now - g_skipT > kAfter && !cs::AfterSkipNow().watching) || now - g_skipT > kAfterWatch)
                Verdict();
            return;
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_cutscenetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "first=")) {
        int n = std::atoi(s + 6);
        if (n >= 1 && n <= 5) g_first = n - 1;
    }
    if (const char* s = std::strstr(buf, "scenes=")) {
        int n = std::atoi(s + 7);
        if (n >= 1 && n <= 5) g_scenes = n;
    }
    g_scenes = std::min(g_scenes, 5 - g_first);
    cs::SetListener(&OnEvent);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("CutsceneTest: probe on, {} scenes from mode {} (skip key, game's skip prompt, Esc, skip request, Esc "
                 "confirming the game's prompt)",
                 g_scenes, g_first + 1);
}
}  // namespace cutscenetest
