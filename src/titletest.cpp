// Title timing probe (see titletest.h). Runs on its own thread; keys go through input::Send like a real keyboard.

#include "titletest.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <format>
#include <sstream>
#include <string>

#include "fixes/loadtimes.h"
#include "fixes/title.h"
#include "input.h"
#include "loadtimeslogic.h"
#include "log.h"
#include "timing.h"

namespace titletest {
namespace {
namespace ti = fixes::title;
namespace ll = loadtimeslogic;

double g_wait = 6, g_list = 1.5, g_menu = 1.5;
constexpr double kPopupWait = 1.0;  // the autosave notification's opening before Space
int g_skip = -1;
double g_settle = -1;  // skip title's wait after DS2Fix's startup, -1 = its default
bool g_found = false;  // the flag file was there (InstallEarly)

bool SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    return input::Send(in);
}

// Space held 150 ms (several frames at any frame rate; the menus act on the press or the release; Enter does nothing
// in them). Waits up to 60 s for the game window to be in front.
bool HoldSpace() {
    double end = timing::Seconds() + 60;
    while (!input::IsGameActive() && timing::Seconds() < end) Sleep(50);
    if (!SendVk(VK_SPACE, false)) return false;
    Sleep(150);
    SendVk(VK_SPACE, true);
    return true;
}

// Waits until field(timeline) >= 0; true if it came within `seconds`.
template <class F>
bool WaitFor(F field, double seconds) {
    double end = timing::Seconds() + seconds;
    while (timing::Seconds() < end) {
        if (field(ti::GetTimeline()) >= 0) return true;
        Sleep(20);
    }
    return field(ti::GetTimeline()) >= 0;
}

// Sleeps until `at` seconds after the process start (the timeline's clock), so the probe's waits count from what the
// game showed, not from when this thread got there.
void SleepUntil(double at) {
    double left = at - fixes::loadtimes::SinceStart();
    if (left > 0) Sleep(static_cast<DWORD>(left * 1000));
}

// Space, up to three times 3 s apart, until the step reacted. False if it didn't (or keys can't be sent).
template <class F>
bool Press(F reacted, std::string& why, const char* step) {
    for (int i = 0; i < 3; ++i) {
        if (!HoldSpace()) {
            why = std::format("{}: the game window is not active (keys can't be sent; no test session)", step);
            return false;
        }
        if (WaitFor(reacted, 3)) return true;
    }
    why = std::format("{}: no reaction to Space", step);
    return false;
}

std::string Secs(double v) { return v < 0 ? std::string("-") : std::format("{:.2f} s", v); }
std::string Diff(double a, double b) { return a < 0 || b < 0 ? std::string("-") : Secs(b - a); }

void Result(bool pass, const std::string& why) {
    ti::Timeline t = ti::GetTimeline();
    std::string loads;
    for (auto& r : fixes::loadtimes::Records())
        if (ll::IsTitleLoadKind(r.kind))
            loads += std::format("{}{} {:.2f} s, {} frames", loads.empty() ? "" : "; ", r.kind, r.wall, r.frames);
    if (g_skip == 1) {
        logger::Info("TitleTest: RESULT {} | skip title ({}, settle {}) | launch->press-any-key {}, key sent {}, save "
                     "list {}, DS2Fix hooks in {}, autosave notification {}, load asked {}, main menu {} ({} after the "
                     "load was asked), launch->gameplay {} | title loads: {}{}",
                     pass ? "PASS" : "FAIL", ti::SkipState(), g_settle < 0 ? std::string("1 s (default)") : Secs(g_settle),
                     Secs(t.pressAnyKey), Secs(t.keyPressed), Secs(t.saveList), Secs(t.hooksDone), Secs(t.popup),
                     Secs(t.picked), Secs(t.mainMenu), Diff(t.picked, t.mainMenu),
                     Secs(t.gameplay), loads.empty() ? std::string("none") : loads, pass ? std::string() : " | " + why);
        return;
    }
    double probeWaits = g_list + (t.popup >= 0 ? kPopupWait : 0) + g_menu;
    double keyToGame = t.keyPressed >= 0 && t.gameplay >= 0 ? t.gameplay - t.keyPressed - probeWaits : -1;
    logger::Info("TitleTest: RESULT {} | launch->press-any-key {}, key->save list {}, load asked->main menu {}, main "
                 "menu->gameplay {} (probe waited {:.1f} s), key->gameplay {} without the probe's waits | title "
                 "loads: {}{}",
                 pass ? "PASS" : "FAIL", Secs(t.pressAnyKey), Diff(t.keyPressed, t.saveList), Diff(t.picked, t.mainMenu),
                 Diff(t.mainMenu, t.gameplay), g_menu, Secs(keyToGame), loads.empty() ? std::string("none") : loads,
                 pass ? std::string() : " | " + why);
}

DWORD WINAPI Main(LPVOID) {
    std::string why;
    logger::Info("TitleTest: waiting for the press-any-key screen");
    // Any title screen ends the wait: a later one without the press-any-key screen means it wasn't recognised (or
    // fixes/title isn't following the screens), which fails at once instead of after the time limit.
    auto anyTitle = [](const ti::Timeline& t) { return std::max({t.pressAnyKey, t.saveList, t.mainMenu}); };
    if (!WaitFor(anyTitle, 600)) {
        Result(false, "no title screen seen within 10 min (see the \"Title:\" lines)");
        return 0;
    }
    ti::Timeline seen = ti::GetTimeline();
    if (seen.pressAnyKey < 0) {
        Result(false, "the press-any-key screen was not recognised (a later title screen came first)");
        return 0;
    }
    if (g_skip == 1) {  // DS2Fix takes the steps: hands off, time it
        // PASS only when skip title itself got there (it stops and hands the title back on any problem).
        bool ok = false;
        double end = timing::Seconds() + 300;
        while (timing::Seconds() < end) {
            std::string state = ti::SkipState();
            if (state == "in gameplay") {
                ok = true;
                break;
            }
            if (state == "stopped" || state == "off") break;
            Sleep(50);
        }
        Sleep(500);
        Result(ok, ok ? "" : "skip title did not get into the game (skip title: " + ti::SkipState() + ")");
        return 0;
    }
    logger::Info("TitleTest: press-any-key screen at {:.2f} s; Space at {:.2f} s", seen.pressAnyKey,
                 seen.pressAnyKey + g_wait);
    SleepUntil(seen.pressAnyKey + g_wait);
    if (!Press([](const ti::Timeline& t) { return t.keyPressed; }, why, "press-any-key")) {
        Result(false, why);
        return 0;
    }
    if (!WaitFor([](const ti::Timeline& t) { return t.saveList; }, 60)) {
        Result(false, "no save list within 60 s of the key");
        return 0;
    }
    SleepUntil(ti::GetTimeline().saveList + g_list);
    // The pick opens the autosave notification; Space there asks for the load.
    if (!Press([](const ti::Timeline& t) { return std::max(t.popup, t.picked); }, why, "save list")) {
        Result(false, why);
        return 0;
    }
    if (ti::GetTimeline().picked < 0) {
        SleepUntil(ti::GetTimeline().popup + kPopupWait);
        if (!Press([](const ti::Timeline& t) { return t.picked; }, why, "autosave notification")) {
            Result(false, why);
            return 0;
        }
    }
    if (!WaitFor([](const ti::Timeline& t) { return t.mainMenu; }, 180)) {
        Result(false, "no main menu within 3 min of the load request");
        return 0;
    }
    SleepUntil(ti::GetTimeline().mainMenu + g_menu);
    if (!Press([](const ti::Timeline& t) { return t.gameplay; }, why, "main menu") &&
        !WaitFor([](const ti::Timeline& t) { return t.gameplay; }, 120)) {
        Result(false, why);
        return 0;
    }
    Sleep(500);  // the LoadTimes line of Continue
    Result(true, "");
    return 0;
}

void Parse(const std::string& text) {
    std::istringstream in(text);
    std::string tok;
    while (in >> tok) {
        if (tok.rfind("wait=", 0) == 0) g_wait = std::clamp(std::atof(tok.c_str() + 5), 0.0, 300.0);
        else if (tok.rfind("list=", 0) == 0) g_list = std::clamp(std::atof(tok.c_str() + 5), 0.0, 60.0);
        else if (tok.rfind("menu=", 0) == 0) g_menu = std::clamp(std::atof(tok.c_str() + 5), 0.0, 60.0);
        else if (tok.rfind("skip=", 0) == 0) g_skip = std::atoi(tok.c_str() + 5) != 0;
        else if (tok.rfind("settle=", 0) == 0) g_settle = std::clamp(std::atof(tok.c_str() + 7), 0.0, 30.0);
    }
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_titletest";
    HANDLE f = CreateFileW(flag.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char buf[512]{};
    DWORD got = 0;
    ReadFile(f, buf, sizeof buf - 1, &got, nullptr);
    CloseHandle(f);
    DeleteFileW(flag.c_str());
    Parse(buf);
    if (g_skip >= 0) ti::SetTestSkip(g_skip);
    if (g_settle >= 0) ti::SetTestSettle(g_settle);
    g_found = true;
    logger::Info("TitleTest: flag file found (wait {:g} s, list {:g} s, menu {:g} s, skip title {}, settle {})", g_wait,
                 g_list, g_menu, g_skip < 0 ? "setting" : g_skip ? "on" : "off",
                 g_settle < 0 ? std::string("default") : std::format("{:g} s", g_settle));
}

void Install() {
    if (g_found)
        if (HANDLE t = CreateThread(nullptr, 0, Main, nullptr, 0, nullptr)) CloseHandle(t);
}
}  // namespace titletest
