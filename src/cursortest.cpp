// Mouse cursor check (see cursortest.h).
//
// Each section is a list of steps run from the frame tick on the game thread. Input goes out through input::Send (in a
// test session DS2Fix's test input layer); Alt+Tab with input::SendAltTab, real input to Windows. The one probe that
// needs the game in front: it SKIPs when a test session starts it with the game in the background.
// A wait step that times out ends its section ("not run"), and the test gets back to gameplay (DS2Fix menu closed, the
// game in front, Esc until the menus are gone) before the next section.

#include "cursortest.h"

#include <windows.h>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "config.h"
#include "cursorlogic.h"
#include "fixes/borderless.h"
#include "fixes/cursor.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "fixes/radialmenu.h"
#include "fixes/worldmap.h"
#include "input.h"
#include "testinput.h"
#include "log.h"
#include "menu/menu.h"
#include "navprompts.h"
#include "timing.h"

namespace cursortest {
namespace {
namespace gs = fixes::gamestate;

constexpr int kCmdGearDisplay = 0x13;  // GAMEPLAY_GEAR_DISPLAY: the radial menu (Tab)
constexpr double kPress = 0.1, kSettle = 1.0, kWait = 6.0, kAwayWait = 3.0, kHold = 3.0;

enum class Op {
    Key,          // press and release `key`
    F2Open,       // menu::Open() (as the pause menu's Mod Settings does)
    AltTab,       // Alt+Tab (away from the game, or back to it)
    WaitMenu,     // a game menu is up
    WaitGameplay, // back in gameplay
    WaitRadial,   // the radial menu is up
    WaitF2,       // the DS2Fix menu is open
    WaitNoF2,     // the DS2Fix menu is closed
    WaitAway,     // another window is active
    WaitBack,     // the game is active again
    Check,        // wiggle the mouse, then judge the cursor
    CheckAway,    // while another window is active: the game thread's ShowCursor count must be >= 0
    Hold,         // let the game run kHold seconds (a drifting count would be ~180 off by then)
    CheckCount,   // gameplay: the count must be -1 (hidden) and its range since startup within [-2, 1]
};

enum KeyId { kNone, kCharacter, kChronicle, kRadial, kEsc, kF2 };

struct Step {
    Op op;
    KeyId key = kNone;
    const char* label = "";
};

struct Section {
    const char* name;
    Step steps[12];
    int count;
};

const Section kSections[] = {
    {"count", {{Op::Hold}, {Op::CheckCount, kNone, "gameplay"}}, 2},
    {"inventory", {{Op::Key, kCharacter}, {Op::WaitMenu}, {Op::Check, kNone, "character menu"}, {Op::Key, kEsc},
                   {Op::WaitGameplay}}, 5},
    {"alttab", {{Op::AltTab}, {Op::WaitAway}, {Op::CheckAway, kNone, "gameplay, another window active"}, {Op::AltTab},
                {Op::WaitBack}}, 5},
    {"menualttab", {{Op::Key, kCharacter}, {Op::WaitMenu}, {Op::AltTab}, {Op::WaitAway},
                    {Op::CheckAway, kNone, "character menu, another window active"}, {Op::AltTab}, {Op::WaitBack},
                    {Op::Check, kNone, "character menu after Alt+Tab back"}, {Op::Key, kEsc}, {Op::WaitGameplay}}, 10},
    {"map", {{Op::Key, kChronicle}, {Op::WaitMenu}, {Op::Check, kNone, "chronicle menu (map)"}, {Op::Key, kEsc},
             {Op::WaitGameplay}}, 5},
    {"pause", {{Op::Key, kEsc}, {Op::WaitMenu}, {Op::Check, kNone, "pause menu"}, {Op::Key, kEsc}, {Op::WaitGameplay}},
     5},
    {"f2", {{Op::Key, kCharacter}, {Op::WaitMenu}, {Op::Check, kNone, "character menu before the DS2Fix menu"},
            {Op::F2Open}, {Op::WaitF2}, {Op::Check, kNone, "DS2Fix menu open"}, {Op::Key, kF2}, {Op::WaitNoF2},
            {Op::Check, kNone, "character menu after the DS2Fix menu closed"}, {Op::Key, kEsc}, {Op::WaitGameplay}},
     11},
    {"radial", {{Op::Key, kRadial}, {Op::WaitRadial}, {Op::Check, kNone, "radial menu"}, {Op::Key, kEsc},
                {Op::WaitGameplay}}, 5},
    {"countend", {{Op::Hold}, {Op::CheckCount, kNone, "gameplay after the menus"}}, 2},
};
constexpr int kSectionCount = sizeof(kSections) / sizeof(kSections[0]);

enum class Phase { WaitGameplay, Run, Recover, Done };
Phase g_phase = Phase::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0;
int g_section = 0, g_step = 0;
double g_t = 0;          // start of the current step
int g_sub = 0;           // progress inside a step (key down / up, wiggle stages)
double g_subT = 0;
bool g_retried = false;  // Alt+Tab sent a second time in this step
double g_forceAt = -100;  // last SetForegroundWindow fallback
int g_checks = 0, g_fails = 0;
bool g_ran[kSectionCount] = {};
std::string g_failText, g_skipped;
int g_keys[6] = {};

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void SendMove(long dx, long dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    input::Send(in);
}

// Brings the game window back to the front when Alt+Tab didn't.
void ForceForeground() {
    HWND w = fixes::borderless::Window();
    if (!w) return;
    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0, me = GetCurrentThreadId();
    if (fgThread && fgThread != me) AttachThreadInput(me, fgThread, TRUE);
    SetForegroundWindow(w);
    BringWindowToTop(w);
    if (fgThread && fgThread != me) AttachThreadInput(me, fgThread, FALSE);
}

bool MenuUp() { return gs::InMenu() || fixes::radialmenu::Open(); }

cursorlogic::Sample Sample(const fixes::cursor::State& s) {
    cursorlogic::Sample c;
    c.gameActive = s.gameActive;
    c.f2Open = menu::IsOpen();
    c.menuNeeds = MenuUp();
    c.showing = s.showing;
    c.shapeSet = s.shape != nullptr;
    return c;
}

void Fail(const std::string& what) {
    ++g_fails;
    if (!g_failText.empty()) g_failText += "; ";
    g_failText += what;
    logger::Info("CursorTest: FAIL: {}", what);
}

void NextStep(double now) {
    ++g_step;
    g_t = now;
    g_sub = 0;
    g_subT = now;
    g_retried = false;
}

void StartSection(double now) {
    while (g_section < kSectionCount) {
        const Section& sec = kSections[g_section];
        // A key the section needs and the input map doesn't have: skip it.
        const char* missing = nullptr;
        for (int i = 0; i < sec.count; ++i)
            if (sec.steps[i].op == Op::Key && !g_keys[sec.steps[i].key]) missing = "no key bound";
        if (!missing) break;
        logger::Info("CursorTest: section {}: skipped ({})", sec.name, missing);
        g_skipped += g_skipped.empty() ? "" : ", ";
        g_skipped += sec.name;
        ++g_section;
    }
    if (g_section >= kSectionCount) {
        // PASS needs the count, inventory, f2 and countend sections.
        bool pass = g_fails == 0 && g_ran[0] && g_ran[1] && g_ran[6] && g_ran[kSectionCount - 1];
        const char* verdict = g_fails ? "FAIL" : pass ? "PASS" : "SKIP";
        logger::Info("CursorTest: RESULT {} ({} checks, {} failed{}{}{}{})", verdict, g_checks, g_fails,
                     g_skipped.empty() ? "" : "; not run: ", g_skipped, g_failText.empty() ? "" : "; ", g_failText);
        auto s = fixes::cursor::Read();
        logger::Info("CursorTest: ShowCursor count range {}..{} ({}), {} corrections", s.countMin, s.countMax,
                     cursorlogic::CountInBounds(s.countMin, s.countMax) ? "within -2..1" : "OUT OF -2..1",
                     s.corrections);
        g_phase = Phase::Done;
        return;
    }
    logger::Info("CursorTest: section {}", kSections[g_section].name);
    g_phase = Phase::Run;
    g_step = -1;
    NextStep(now);
}

void AbortSection(const char* what, double now) {
    const Section& sec = kSections[g_section];
    logger::Info("CursorTest: section {}: not run ({} within {:.0f} s); getting back to gameplay", sec.name, what,
                 kWait);
    g_skipped += g_skipped.empty() ? "" : ", ";
    g_skipped += sec.name;
    g_phase = Phase::Recover;
    g_t = now;
    g_sub = 0;
    g_subT = now;
}

// Back to gameplay: the game in front, the DS2Fix menu closed, Esc every 1.5 s until the menus are gone (20 s at most).
void Recover(double now) {
    if (!input::IsGameActive()) {
        if (now - g_subT > 2) {
            ForceForeground();
            g_subT = now;
        }
        return;
    }
    if (menu::IsOpen()) {
        if (now - g_subT > 1.5) {
            SendVk(g_keys[kF2], false);
            SendVk(g_keys[kF2], true);
            g_subT = now;
        }
        return;
    }
    if (gs::InGameplay() && !fixes::radialmenu::Open()) {
        if (now - g_t > 1.0) {
            ++g_section;
            StartSection(now);
        }
        return;
    }
    if (now - g_t > 20) {
        Fail("could not get back to gameplay");
        g_section = kSectionCount;
        StartSection(now);
        return;
    }
    if (now - g_subT > 1.5) {
        SendVk(VK_ESCAPE, false);
        SendVk(VK_ESCAPE, true);
        g_subT = now;
    }
}

const char* KeyName(KeyId k) {
    switch (k) {
        case kCharacter: return "Character Menu";
        case kChronicle: return "Chronicle Menu";
        case kRadial: return "radial menu";
        case kEsc: return "Esc";
        case kF2: return "DS2Fix menu";
        default: return "?";
    }
}

void LogCheck(const char* label, const fixes::cursor::State& s, const char* problem) {
    logger::Info("CursorTest: {} [{}]: {}{}{}{} -> {}{}", label, kSections[g_section].name, fixes::cursor::Describe(s),
                 menu::IsOpen() ? ", DS2Fix menu open" : "", fixes::worldmap::IsOpen() ? ", world map open" : "",
                 gs::ActiveWindowName()[0] ? (std::string(", window ") + gs::ActiveWindowName()) : std::string(),
                 problem ? "FAIL: " : "ok", problem ? problem : "");
}

// The count's range since startup must stay within [-2, 1] (the hook keeps [-1, 0]; it drifted by one a frame).
const char* RangeProblem(const fixes::cursor::State& s) {
    if (s.count == INT_MIN) return nullptr;
    return cursorlogic::CountInBounds(s.countMin, s.countMax) ? nullptr
                                                              : "ShowCursor count went outside -2..1 (drifting)";
}

void Run(double now) {
    const Section& sec = kSections[g_section];
    if (g_step >= sec.count) {
        g_ran[g_section] = true;
        logger::Info("CursorTest: section {}: done", sec.name);
        ++g_section;
        return StartSection(now);
    }
    const Step& st = sec.steps[g_step];
    double t = now - g_t;
    auto wait = [&](bool reached, const char* what, double limit = kWait) {
        if (reached) {
            if (g_sub == 0) {  // reached: let it settle (the game updates the cursor during the frame)
                g_sub = 1;
                g_subT = now;
            } else if (now - g_subT >= kSettle) {
                NextStep(now);
            }
            return;
        }
        g_sub = 0;
        if (t > limit) AbortSection(what, now);
    };
    switch (st.op) {
        case Op::Key:
            if (g_sub == 0) {
                logger::Info("CursorTest: press {} ({:#x})", KeyName(st.key), g_keys[st.key]);
                SendVk(g_keys[st.key], false);
                g_sub = 1;
            } else if (t >= kPress) {
                SendVk(g_keys[st.key], true);
                NextStep(now);
            }
            return;
        case Op::F2Open:
            logger::Write("CursorTest: opening the DS2Fix menu");
            menu::Open();
            return NextStep(now);
        case Op::AltTab:
            logger::Info("CursorTest: Alt+Tab ({})", input::IsGameActive() ? "away" : "back");
            if (!input::SendAltTab()) logger::Write("CursorTest: Alt+Tab not sent");
            return NextStep(now);
        case Op::WaitMenu: return wait(MenuUp() && !gs::InGameplay(), "no menu came up");
        case Op::WaitGameplay: return wait(gs::InGameplay() && !fixes::radialmenu::Open(), "not back in gameplay");
        case Op::WaitRadial: return wait(fixes::radialmenu::Open(), "the radial menu didn't open");
        case Op::WaitF2: return wait(menu::IsOpen(), "the DS2Fix menu didn't open");
        case Op::WaitNoF2: return wait(!menu::IsOpen(), "the DS2Fix menu didn't close");
        case Op::WaitAway:
            if (!input::IsGameActive()) return wait(true, "");
            if (t > kAwayWait && !g_retried) {  // one retry
                logger::Write("CursorTest: still in front; Alt+Tab again");
                input::SendAltTab();
                g_retried = true;
            }
            if (t > 2 * kAwayWait) AbortSection("no other window became active (nothing to Alt+Tab to?)", now);
            return;
        case Op::WaitBack:
            if (input::IsGameActive()) return wait(true, "");
            if (t > kAwayWait && now - g_forceAt > kAwayWait) {  // Alt+Tab didn't do it: every 3 s
                logger::Write("CursorTest: Alt+Tab didn't bring the game back; SetForegroundWindow");
                ForceForeground();
                g_forceAt = now;
            }
            if (t > 4 * kAwayWait) AbortSection("the game didn't come back to the front", now);
            return;
        case Op::CheckAway: {
            auto s = fixes::cursor::Read();
            ++g_checks;
            const char* problem = nullptr;
            if (s.count != INT_MIN && s.count < 0)
                problem = "the game hides the cursor over its window while another window is active";
            if (!problem) problem = RangeProblem(s);
            LogCheck(st.label, s, problem);
            if (problem) Fail(std::string(sec.name) + ": " + st.label + ": " + problem);
            return NextStep(now);
        }
        case Op::Hold:
            if (t >= kHold) NextStep(now);
            return;
        case Op::CheckCount: {
            auto s = fixes::cursor::Read();
            ++g_checks;
            const char* problem = nullptr;
            if (!input::IsGameActive() || !gs::InGameplay()) problem = "not in gameplay with the game in front";
            else if (s.count == INT_MIN) problem = "no ShowCursor call seen";
            else if (s.count != cursorlogic::kHiddenCount) problem = "ShowCursor count in gameplay is not -1";
            else if (s.showing) problem = "the cursor shows in gameplay";
            if (!problem) problem = RangeProblem(s);
            LogCheck(st.label, s, problem);
            if (problem) Fail(std::string(sec.name) + ": " + st.label + ": " + problem);
            return NextStep(now);
        }
        case Op::Check: {
            // Wiggle (out and back over a few frames), then judge the frame after.
            if (g_sub == 0) {
                SendMove(24, 16);
                g_sub = 1;
                g_subT = now;
            } else if (g_sub == 1 && now - g_subT > 0.1) {
                SendMove(-24, -16);
                g_sub = 2;
                g_subT = now;
            } else if (g_sub == 2 && now - g_subT > 0.3) {
                auto s = fixes::cursor::Read();
                const char* problem = cursorlogic::Problem(Sample(s));
                if (!problem) problem = RangeProblem(s);
                ++g_checks;
                LogCheck(st.label, s, problem);
                if (problem) Fail(std::string(sec.name) + ": " + st.label + ": " + problem);
                NextStep(now);
            }
            return;
        }
    }
}

void OnTick() {
    if (g_phase == Phase::Done) return;
    double now = timing::Seconds();
    switch (g_phase) {
        case Phase::WaitGameplay:
            if (!g_steady.Update(gs::InGameplay() && input::IsGameActive(), now, 30, 2.0 + g_delay)) return;
            if (testinput::Active() && !input::IsForeground()) {
                // Its point is the real focus change (Alt+Tab, the Windows cursor): never on the user's windows.
                logger::Write("CursorTest: RESULT SKIP needs the game in front (it switches windows with Alt+Tab); "
                              "the game is in the background in this test session");
                g_phase = Phase::Done;
                return;
            }
            g_keys[kCharacter] = fixes::keybinds::BoundKey(navprompts::kCmdCharacterMenu);
            g_keys[kChronicle] = fixes::keybinds::BoundKey(navprompts::kCmdChronicleMenu);
            g_keys[kRadial] = fixes::keybinds::GameplayInput(kCmdGearDisplay);
            if (!g_keys[kRadial]) g_keys[kRadial] = VK_TAB;
            g_keys[kEsc] = VK_ESCAPE;
            g_keys[kF2] = config::GetKey(L"Menu", L"Key", VK_F2);
            for (int k : {kCharacter, kChronicle, kRadial})
                if (navprompts::IsMouseVk(g_keys[k]) || g_keys[k] == VK_ESCAPE) g_keys[k] = 0;  // can't press / Esc
            logger::Info("CursorTest: keys (VK): character menu {:#x}, chronicle menu {:#x}, radial menu {:#x}, DS2Fix "
                         "menu {:#x}; start: {}",
                         g_keys[kCharacter], g_keys[kChronicle], g_keys[kRadial], g_keys[kF2],
                         fixes::cursor::Describe(fixes::cursor::Read()));
            g_section = 0;
            StartSection(now);
            return;
        case Phase::Run:
            Run(now);
            return;
        case Phase::Recover:
            Recover(now);
            return;
        case Phase::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_cursortest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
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
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("CursorTest: probe on (count, inventory, Alt+Tab, map, pause menu, DS2Fix menu, radial menu, "
                 "count){}",
                 g_delay > 0 ? " after the delay" : "");
}
}  // namespace cursortest
