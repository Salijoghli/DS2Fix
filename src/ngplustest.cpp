#include "ngplustest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/ngplus.h"
#include "fixes/savebackup.h"
#include "input.h"
#include "log.h"
#include "ngpluslogic.h"
#include "timing.h"

namespace ngplustest {
namespace {
enum class Choose { None, Yes, No };
double g_delay = 5;
Choose g_choose = Choose::None;
double g_played = 0, g_last = 0, g_stepAt = 0, g_keyUpAt = 0;
int g_step = 0;  // 0 delay, 1 opened (wait for the pop-up), 2 pop-up shown, 3 key sent (wait save / title), 9 done
int g_keyVk = 0;
FILETIME g_start{};
std::string g_lastActive, g_lastOverlay;
ngpluslogic::Header g_written;
bool g_haveWritten = false;

void Result(const char* r, const std::string& why) {
    logger::Info("NgplusTest: RESULT {} {}", r, why);
    g_step = 9;
}

void Key(int vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

const char* Name(void* w) {
    const char* n = w ? fixes::gamestate::WindowName(w) : nullptr;
    return n ? n : (w ? "(unnamed)" : "");
}

// The newest dssave*.dsav in the dev saves folder written after the probe started.
bool ReadWritten(ngpluslogic::Header& h, std::wstring& path) {
    std::wstring dir = fixes::savebackup::DevDir();
    WIN32_FIND_DATAW fd{};
    HANDLE f = FindFirstFileW((dir + L"\\dssave*.dsav").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return false;
    FILETIME best{};
    do {
        if (CompareFileTime(&fd.ftLastWriteTime, &g_start) > 0 && CompareFileTime(&fd.ftLastWriteTime, &best) > 0) {
            best = fd.ftLastWriteTime;
            path = dir + L"\\" + fd.cFileName;
        }
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    if (path.empty()) return false;
    std::vector<uint8_t> buf(64);
    FILE* in = _wfopen(path.c_str(), L"rb");
    if (!in) return false;
    size_t n = std::fread(buf.data(), 1, buf.size(), in);
    std::fclose(in);
    h = ngpluslogic::ParseHeader(buf.data(), n);
    return h.ok;
}

void OnTick() {
    if (g_step == 9) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (g_keyVk && now >= g_keyUpAt) {
        Key(g_keyVk, true);
        g_keyVk = 0;
    }
    std::string active = Name(fixes::gamestate::ActiveWindowNow()), overlay = Name(fixes::gamestate::OverlayWindowNow());
    if (g_step > 0 && (active != g_lastActive || overlay != g_lastOverlay)) {
        logger::Info("NgplusTest: windows: active '{}', overlay '{}' (fix answered 'not NG+' {} time(s))", active,
                     overlay, fixes::ngplus::Answers());
        g_lastActive = active;
        g_lastOverlay = overlay;
    }
    if (g_step == 0) {
        if (fixes::framelimiter::Loading() || !fixes::gamestate::InGameplay() || dt > 1.0) return;
        g_played += dt;
        if (g_played < g_delay) return;
        fixes::savebackup::SetDevGuard(true, "NgplusTest");
        if (!fixes::devtools::Queue("script=WindowManager.setWindow(ui_hud/endcreditshandler)"))
            return Result("FAIL", "dev toolkit queue full");
        logger::Info("NgplusTest: opening the end-game handler (NG+ fix {})",
                     fixes::ngplus::Enabled() ? "on" : "off");
        g_step = 1;
        g_stepAt = now;
        return;
    }
    if (g_step == 1) {
        // The pop-up is an overlay (ui_core/genericpopup) over the handler; setOverlayWindow doesn't name it through the
        // get-window-by-name hook, so any overlay counts.
        bool popup = ngpluslogic::IsEndGameWindow(active.c_str()) && !overlay.empty();
        if (popup) {
            logger::Info("NgplusTest: SHOT ngplus_popup (fix answered 'not NG+' {} time(s))", fixes::ngplus::Answers());
            g_step = 2;
            g_stepAt = now;
            return;
        }
        if (now - g_stepAt > 20) {
            if (fixes::ngplus::Answers() == 0 && !ngpluslogic::IsEndGameWindow(active.c_str()))
                return Result("FAIL", "the end-game handler didn't open (active '" + active + "')");
            if (fixes::ngplus::Answers() == 0)
                return Result("SKIP", "the handler never asked on an NG+ save (not an NG+ save, or saving disabled)");
            return Result("FAIL", "no pop-up after 20 s (active '" + active + "', overlay '" + overlay + "')");
        }
        return;
    }
    if (g_step == 2) {
        if (now - g_stepAt < 3) return;  // the screenshot
        if (g_choose == Choose::None) return Result("PASS", "the NG+ pop-up showed on an NG+ save");
        g_keyVk = g_choose == Choose::Yes ? VK_SPACE : VK_ESCAPE;  // the pop-up takes Space, not Enter
        Key(g_keyVk, false);
        g_keyUpAt = now + 0.2;
        logger::Info("NgplusTest: pressed {}", g_choose == Choose::Yes ? "Space (Yes)" : "Escape (No)");
        g_step = 3;
        g_stepAt = now;
        return;
    }
    if (g_step == 3) {
        if (g_choose == Choose::Yes && !g_haveWritten) {
            std::wstring path;
            if (ReadWritten(g_written, path)) {
                g_haveWritten = true;
                logger::Info("NgplusTest: save written to the dev folder: difficulty {}, NG+ {}, NG+ again {}, played "
                             "{}, level {}",
                             g_written.difficulty, g_written.ngp, g_written.ngpAgain, g_written.played, g_written.level);
            }
        }
        // gotoStartMenu: the press-any-key screen (no window), then ui_shell/* (save list, main menu)
        bool title = !fixes::gamestate::InGameplay() && (active.empty() || active.rfind("ui_shell/", 0) == 0);
        if (title && now - g_stepAt > 8) {
            logger::Write("NgplusTest: SHOT ngplus_title");
            if (g_choose == Choose::No) return Result("PASS", "No went to the title (as the game does)");
            if (!g_haveWritten) return Result("FAIL", "at the title but no NG+ save was written to the dev folder");
            if (!ngpluslogic::FreshNgpStart(g_written) || !g_written.ngpAgain)
                return Result("FAIL", "the written save is not a fresh NG+ start from an NG+ run");
            return Result("PASS", "NG+ save written (fresh NG+ start, level " + std::to_string(g_written.level) +
                                      ") and the title is up");
        }
        if (now - g_stepAt > 60)
            return Result("FAIL", std::string("no title within 60 s (save written ") + (g_haveWritten ? "yes" : "no") +
                                      ", active '" + active + "')");
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_ngplustest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* p = std::strstr(buf, "delay=")) {
        double d = std::atof(p + 6);
        if (d >= 0 && d <= 600) g_delay = d;
    }
    if (std::strstr(buf, "choose=yes")) g_choose = Choose::Yes;
    if (std::strstr(buf, "choose=no")) g_choose = Choose::No;
    SYSTEMTIME st{};
    GetSystemTime(&st);
    SystemTimeToFileTime(&st, &g_start);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("NgplusTest: probe on (delay {:.0f} s, choose {})", g_delay,
                 g_choose == Choose::Yes ? "yes" : g_choose == Choose::No ? "no" : "none");
}
}  // namespace ngplustest
