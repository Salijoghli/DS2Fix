#include "scriptfixtest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "fixes/menustuck.h"
#include "input.h"
#include "log.h"
#include "navprompts.h"
#include "probedelay.h"
#include "probelogic.h"
#include "timing.h"

namespace scriptfixtest {
namespace {
namespace gs = fixes::gamestate;

// ---- options
struct Options {
    std::string text;
    double Num(const char* key, double def) const {
        std::string k = std::string(key) + "=";
        size_t p = text.find(k);
        return p == std::string::npos ? def : std::atof(text.c_str() + p + k.size());
    }
    std::string Str(const char* key, const char* def) const {
        std::string k = std::string(key) + "=";
        size_t p = text.find(k);
        if (p == std::string::npos) return def;
        size_t e = text.find_first_of(" \t\r\n;", p + k.size());
        return text.substr(p + k.size(), e == std::string::npos ? std::string::npos : e - p - k.size());
    }
};

bool ReadFlag(const std::wstring& dir, const wchar_t* name, Options& out) {
    std::wstring flag = dir + name;
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    char buf[512]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    out.text = buf;
    return true;
}

void Result(const char* part, const char* r, const std::string& why) {
    logger::Info("ScriptFixTest: RESULT {} {} {}", part, r, why);
}

// ---- gear (#48)
bool g_gearOn = false;
bool g_gearDone = false;
double g_gearWait = 1800, g_gearStart = 0, g_gearLook = 0, g_gearShotAt = 0;
unsigned g_gearSwaps = 0, g_gearRefreshes = 0;
char g_gearLast[512] = "";

void GearTick(double now) {
    if (g_gearDone || now - g_gearLook < 0.5) return;
    g_gearLook = now;
    if (!g_gearStart) g_gearStart = now;
    char line[512];
    int n = fixes::gearscroll::GearSummary(line, sizeof line);
    if (n >= 0 && std::strcmp(line, g_gearLast) != 0) {
        strncpy_s(g_gearLast, line, _TRUNCATE);
        logger::Info("ScriptFixTest: gear now: {}", line[0] ? line : "none");
    }
    auto info = fixes::gearscroll::GearSwapNow();
    if (info.swaps != g_gearSwaps) {
        g_gearSwaps = info.swaps;
        logger::Info("ScriptFixTest: gear swap seen (radial slot {}); refresh {}", info.slot,
                     info.pending ? "waits for 1 s of gameplay" : "not pending (F2 switch off?)");
    }
    if (info.refreshes != g_gearRefreshes) {
        g_gearRefreshes = info.refreshes;
        g_gearShotAt = now + 1.0;
        return;
    }
    if (g_gearShotAt && now >= g_gearShotAt) {
        g_gearShotAt = 0;
        logger::Write("ScriptFixTest: SHOT gearswap_after");
        std::string why = "slot " + std::to_string(info.slot) + ": equipped " + std::to_string(info.equipped) +
                          ", the active gear " + (info.active == 1 ? "yes" : "no") +
                          "; now throw a portal at the next Phasewalker portal";
        Result("gear", info.equipped == 1 ? "PASS" : "FAIL", why);
        g_gearDone = true;
        return;
    }
    if (now - g_gearStart > g_gearWait) {
        Result("gear", "SKIP", "no gear swap within " + std::to_string(static_cast<int>(g_gearWait)) +
                                   " s (Lilith's scene not reached?)");
        g_gearDone = true;
    }
}

// ---- scene (#19)
bool g_sceneOn = false;
int g_sceneStep = 0;  // 0 delay, 1 armed, 2 held, 3 finished (wait for gameplay), 4 done
double g_sceneDelay = 3, g_sceneWait = 600, g_scenePlayed = 0, g_sceneT = 0;
unsigned g_sceneFinished = 0, g_sceneTold = 0;

void SceneTick(double now, double dt) {
    if (g_sceneStep == 4) return;
    auto st = fixes::cutsceneskip::StuckNow();
    switch (g_sceneStep) {
        case 0:
            if (gs::InGameplay()) g_scenePlayed += dt;
            if (g_scenePlayed < g_sceneDelay) return;
            g_sceneFinished = st.finished;
            g_sceneTold = st.told;
            fixes::cutsceneskip::HoldNextSceneAtEnd();
            logger::Write("ScriptFixTest: scene: armed; the next main scene that ends is held at its end as if stuck");
            g_sceneStep = 1;
            g_sceneT = now;
            return;
        case 1:
            if (st.holding) {
                g_sceneStep = 2;
                g_sceneT = now;
                logger::Write("ScriptFixTest: scene: a scene is held at its end; DS2Fix should finish it in about 5 s");
                logger::Write("ScriptFixTest: SHOT scenestuck_held");
            } else if (now - g_sceneT > g_sceneWait) {
                Result("scene", "SKIP", "no main scene ended within " + std::to_string(static_cast<int>(g_sceneWait)) + " s");
                g_sceneStep = 4;
            }
            return;
        case 2:
            if (st.finished != g_sceneFinished) {
                logger::Info("ScriptFixTest: scene: {} finished by DS2Fix after {:.1f} s held", st.name, now - g_sceneT);
                g_sceneStep = 3;
                g_sceneT = now;
            } else if (now - g_sceneT > 15) {
                const char* win = nullptr;
                bool up = gs::MenuWindowUpNow(&win);
                Result("scene", "FAIL", std::string("still held after 15 s") + (up ? std::string(" (window up: ") + win + ")" : ""));
                g_sceneStep = 4;
            }
            return;
        case 3:
            if (gs::InGameplay() && now - g_sceneT > 1.0) {
                bool told = st.told != g_sceneTold;
                logger::Write("ScriptFixTest: SHOT scenestuck_after");
                Result("scene", told ? "PASS" : "FAIL",
                       std::string(st.name) + (told ? ": its CinematicModule got a normal finish (onCinematicComplete)"
                                                    : ": its CinematicModule was NOT told a normal finish") +
                           ", gameplay back after " + std::to_string(now - g_sceneT).substr(0, 4) + " s");
                g_sceneStep = 4;
            } else if (now - g_sceneT > 15) {
                Result("scene", "FAIL", std::string("finished, but no gameplay 15 s later (") + gs::Reason() + ")");
                g_sceneStep = 4;
            }
            return;
    }
}

// ---- menu (#18)
bool g_menuOn = false;
bool g_race = false;
std::vector<int> g_gaps;
int g_menuStep = 0, g_try = 0, g_shots = 0;
double g_menuDelay = 5, g_menuPlayed = 0, g_menuT = 0;
int g_keyA = 0, g_keyB = 0;
unsigned g_closes0 = 0;
bool g_reproduced = false, g_fixed = false, g_failed = false;
int g_escs = 0;
std::string g_menuNotes;
double g_escUpAt = -1;  // a held Esc is released then (a press and release in one frame is never seen)
int g_closeTries = 0;

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void Shot(const char* what) {
    logger::Info("ScriptFixTest: SHOT menustuck_{}_{}", ++g_shots, what);
}

void LogWindows(const char* when) {
    char d[512];
    fixes::menustuck::Describe(d, sizeof d);
    auto i = fixes::menustuck::Now();
    logger::Info("ScriptFixTest: menu {}: {}; hidden {} ({:.1f} s), fix closed {} so far", when, d, i.hidden ? "yes" : "no",
                 i.hiddenFor, i.closes);
}

bool MenuOpen() {
    void* a = gs::ActiveWindowNow();
    return (a && !gs::IsHudWindow(gs::WindowName(a))) || fixes::framelimiter::Paused();
}
bool PauseMenuOpen() {
    const char* w = gs::ActiveWindowName();
    return w && probelogic::SameName(w, "ui_core/pausemenu");
}

// Esc held for 0.15 s (released in EscTick).
void PressEsc(double now) {
    if (g_escUpAt >= 0) return;
    SendVk(VK_ESCAPE, false);
    g_escUpAt = now + 0.15;
}
void EscTick(double now) {
    if (g_escUpAt >= 0 && now >= g_escUpAt) {
        SendVk(VK_ESCAPE, true);
        g_escUpAt = -1;
    }
}

// Done: the result, then step 98 closes whatever menu is still open (Esc, up to 5 times), so the game is never left
// paused behind the probe (run35: 3 min in the pause menu).
void MenuFinish(const char* r, const std::string& why) {
    Result("menu", r, why);
    fixes::menustuck::TestSimulateHidden(false);
    g_menuStep = 98;
    g_closeTries = 0;
}

// Sim: 1 press A, 2 wait for it to draw, 3 simulated, waiting for the fix, 4 gameplay check.
// Race: 10 press A, 11 press B after the gap, 12 release, 13 watch 3 s, 14 Esc out, then the next gap.
void MenuTick(double now, double dt) {
    EscTick(now);
    if (g_menuStep == 99) return;
    auto info = fixes::menustuck::Now();
    switch (g_menuStep) {
        case 98:  // after the result: back to gameplay
            if (g_escUpAt >= 0) return;
            if (!MenuOpen()) {
                g_menuStep = 99;
                return;
            }
            if (now - g_menuT < 1.2) return;
            if (++g_closeTries > 5) {
                const char* w = gs::ActiveWindowName();
                logger::Info("ScriptFixTest: menu: still in a menu after 5 Esc presses ({}): close it by hand",
                             w ? w : "?");
                g_menuStep = 99;
                return;
            }
            PressEsc(now);
            g_menuT = now;
            return;
        case 0: {
            if (gs::InGameplay() && input::IsGameActive()) g_menuPlayed += dt;
            if (g_menuPlayed < g_menuDelay) return;
            // A: the menu with the character tabs, from the input map's Chronicle command (0x10, "O"); never the key
            // of command 0x11 ("I" opens the pause menu on PC). B (race only): a second menu key right after it.
            int chron = fixes::keybinds::BoundKey(navprompts::kCmdChronicleMenu);
            g_keyA = probelogic::MenuKey(chron, navprompts::IsMouseVk(chron));
            g_keyB = fixes::keybinds::BoundKey(navprompts::kCmdCharacterMenu);
            if (!g_keyB || navprompts::IsMouseVk(g_keyB) || g_keyB == g_keyA) g_keyB = VK_ESCAPE;
            g_closes0 = info.closes;
            logger::Info("ScriptFixTest: menu: {} (keys {:#x} then {:#x})", g_race ? "race" : "sim", g_keyA, g_keyB);
            LogWindows("before");
            g_menuStep = g_race ? 10 : 1;
            g_menuT = now;
            return;
        }
        case 1:
            SendVk(g_keyA, false);
            g_menuStep = 101;
            g_menuT = now;
            return;
        case 101:
            if (now - g_menuT < 0.1) return;
            SendVk(g_keyA, true);
            g_menuStep = 2;
            g_menuT = now;
            return;
        case 2:
            if (now - g_menuT < 2.0) return;
            if (!MenuOpen()) return MenuFinish("SKIP", "the character menu key opened nothing");
            LogWindows("menu open");
            Shot("menu_open");
            if (PauseMenuOpen())
                return MenuFinish("SKIP", "the key opened the PAUSE menu, not the character menu (check the input map's "
                                          "Chronicle menu key)");
            if (info.movies <= 0) {
                return MenuFinish("FAIL", "no movie control found under the open menu window: the fix can't see it");
            }
            if (!info.drawn) {
                return MenuFinish("FAIL", std::string("the open menu's movies were not seen drawing: the fix would take "
                                                      "it for hidden") + (info.hudShown ? " (and the HUD draws under it)" : ""));
            }
            logger::Info("ScriptFixTest: menu: the open menu draws ({} movie control(s)); the HUD {} under it", info.movies,
                         info.hudShown ? "draws too" : "does not draw");
            fixes::menustuck::TestSimulateHidden(true);
            g_menuStep = 3;
            g_menuT = now;
            return;
        case 3:
            if (info.closes != g_closes0) {
                g_menuStep = 4;
                g_menuT = now;
                return;
            }
            if (now - g_menuT > 4.0) {
                LogWindows("not closed");
                return MenuFinish("FAIL", "the simulated hidden menu was not closed within 4 s");
            }
            return;
        case 4:
            if (!MenuOpen() && gs::InGameplay()) {
                LogWindows("after");
                Shot("after");
                return MenuFinish("PASS", std::string("the fix closed the menu (") + info.lastWay +
                                              ") and gameplay came back after " +
                                              std::to_string(now - g_menuT).substr(0, 4) + " s");
            }
            // onExit closes through the game's transition screen, which loads the HUD's UI category back first.
            if (now - g_menuT > 8.0) {
                LogWindows("after");
                Shot("after");
                return MenuFinish("FAIL", std::string("closed (") + info.lastWay + "), but no gameplay 8 s later (" +
                                              gs::Reason() + ")");
            }
            return;
        // ---- race
        case 10:
            if (g_try >= static_cast<int>(g_gaps.size())) {
                if (g_failed) return MenuFinish("FAIL", g_menuNotes);
                if (g_fixed) return MenuFinish("PASS", g_menuNotes);
                return MenuFinish("SKIP", "not reproduced in " + std::to_string(g_gaps.size()) + " tries" + g_menuNotes);
            }
            if (!gs::InGameplay()) return;
            g_closes0 = info.closes;
            g_reproduced = false;
            logger::Info("ScriptFixTest: menu try {}: key {:#x}, then {:#x} {} ms later", g_try + 1, g_keyA, g_keyB,
                         g_gaps[g_try]);
            SendVk(g_keyA, false);
            g_menuStep = 11;
            g_menuT = now;
            return;
        case 11:
            if ((now - g_menuT) * 1000 < g_gaps[g_try]) return;
            SendVk(g_keyB, false);
            g_menuStep = 12;
            return;
        case 12:
            if ((now - g_menuT) * 1000 < g_gaps[g_try] + 100) return;
            SendVk(g_keyA, true);
            SendVk(g_keyB, true);
            g_menuStep = 13;
            g_menuT = now;
            return;
        case 13:
            if (info.hidden) g_reproduced = true;
            if (now - g_menuT < 3.0) return;
            LogWindows("3 s after the try");
            Shot("try");
            if (info.closes != g_closes0) {
                g_fixed = true;
                g_menuNotes += "; gap " + std::to_string(g_gaps[g_try]) + " ms: hidden menu closed by the fix";
            } else if (info.hidden) {
                g_failed = true;
                g_menuNotes += "; gap " + std::to_string(g_gaps[g_try]) + " ms: hidden menu NOT closed";
            } else if (g_reproduced) {
                g_menuNotes += "; gap " + std::to_string(g_gaps[g_try]) + " ms: hidden for a moment, then normal";
            }
            g_escs = 0;
            g_menuStep = 14;
            g_menuT = now;
            return;
        case 14:
            if (!MenuOpen() && gs::InGameplay()) {
                if (g_fixed && info.closes != g_closes0) logger::Write("ScriptFixTest: menu: back in gameplay after the fix");
                ++g_try;
                g_menuStep = 10;
                g_menuT = now;
                return;
            }
            if (g_escUpAt >= 0 || now - g_menuT < 1.2) return;
            if (++g_escs > 4) {
                LogWindows("can't get back to gameplay");
                g_failed = true;
                return MenuFinish("FAIL", "no gameplay after 4 Esc presses" + g_menuNotes);
            }
            PressEsc(now);
            g_menuT = now;
            return;
    }
}

double g_last = 0;
void OnTick() {
    double now = timing::Seconds();
    double dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (dt > 1.0) dt = 0;
    if (fixes::framelimiter::Loading()) return;
    if (g_gearOn) GearTick(now);
    if (g_sceneOn) SceneTick(now, dt);
    if (g_menuOn) MenuTick(now, dt);
}
}  // namespace

void Install(const std::wstring& gameDir) {
    Options o;
    if (ReadFlag(gameDir, L"DS2Fix_gearswaptest", o)) {
        g_gearOn = true;
        g_gearWait = o.Num("wait", 1800);
        logger::Info("ScriptFixTest: gear swap probe on (wait {:.0f} s)", g_gearWait);
    }
    if (ReadFlag(gameDir, L"DS2Fix_scenestucktest", o)) {
        g_sceneOn = true;
        g_sceneDelay = 3;
        if (!probedelay::Read("ScriptFixTest", o.text, g_sceneDelay)) return;
        g_sceneWait = o.Num("wait", 600);
        logger::Info("ScriptFixTest: stuck scene probe on (delay {:.0f} s, wait {:.0f} s)", g_sceneDelay, g_sceneWait);
    }
    if (ReadFlag(gameDir, L"DS2Fix_menustucktest", o)) {
        g_menuOn = true;
        g_menuDelay = 5;
        if (!probedelay::Read("ScriptFixTest", o.text, g_menuDelay)) return;
        g_race = o.Str("mode", "sim") == "race";
        std::string gaps = o.Str("gaps", "0,30,60,100,150,250");
        for (size_t p = 0; p < gaps.size();) {
            g_gaps.push_back(std::atoi(gaps.c_str() + p));
            size_t c = gaps.find(',', p);
            if (c == std::string::npos) break;
            p = c + 1;
        }
        logger::Info("ScriptFixTest: hidden menu probe on ({}, delay {:.0f} s)", g_race ? "race" : "sim", g_menuDelay);
    }
    if (g_gearOn || g_sceneOn || g_menuOn) fixes::framelimiter::AddTickListener(&OnTick);
}
}  // namespace scriptfixtest
