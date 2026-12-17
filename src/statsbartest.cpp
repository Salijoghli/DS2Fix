// Character Stats health block on screens that aren't 16:9: test probe (see statsbartest.h).
#include "statsbartest.h"

#include <windows.h>
#include <xinput.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "fixes/borderless.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/resolution.h"
#include "input.h"
#include "log.h"
#include "menuhealthlogic.h"
#include "minimaplogic.h"
#include "probedelay.h"
#include "timing.h"

namespace statsbartest {
namespace {
namespace gs = fixes::gamestate;
namespace mh = menuhealth;

struct Size {
    int w = 0, h = 0;
};
enum class Step { Start, Open, First, Next, Second, Close, Resize, Done };
Step g_step = Step::Start;
std::vector<Size> g_sizes;
size_t g_at = 0;
double g_delay = 5, g_stepAt = 0, g_played = 0, g_last = 0, g_releaseAt = -1;
bool g_shot = false, g_tapped = false, g_failed = false, g_odd = false;
int g_page = 0;  // the page the menu opened on: 0 Character, 1 Inventory
mh::Span g_base[2];
bool g_haveBase[2] = {};
std::string g_notes;
double g_backFor = 0;  // s of gameplay since the menu closed

void Tap(WORD b, double now) {
    XINPUT_GAMEPAD g{};
    g.wButtons = b;
    input::SetFakePad(&g);
    g_releaseAt = now + 0.15;
}
void Go(Step s, double now) {
    g_step = s;
    g_stepAt = now;
    g_shot = g_tapped = false;
}
void Note(bool ok, const std::string& what) {
    if (!ok) g_failed = true;
    g_notes += (g_notes.empty() ? "" : "; ") + what + (ok ? "" : " FAILED");
}
void Finish(const char* why = nullptr) {
    XINPUT_GAMEPAD g{};
    input::SetFakePad(&g);
    g_step = Step::Done;
    logger::Info("StatsBarTest: RESULT {} {}", g_failed ? "FAIL" : why ? "SKIP" : "PASS", why ? why : g_notes);
}

bool OnPage(int page) {
    const char* w = gs::ActiveWindowName();
    if (!w) return false;
    return page ? _stricmp(w, "ui_inventory/CharacterMenu_Inventory") == 0
                : _stricmp(w, "ui_inventory/CharacterMenu") == 0 || _stricmp(w, "ui_inventory/CharacterMenu_Character") == 0;
}

// Reads both movies back; false if one isn't drawn (yet).
bool Judge(int page) {
    fixes::hud::MenuHealthSeen s;
    if (!fixes::hud::MenuHealth(s) || s.frame + 5 < fixes::framelimiter::Frame()) return false;
    double l, t, r, b;
    if (!fixes::hud::ClipStageBounds(s.movie, "_root.HealthControl_mc.HealthBar_mc", l, t, r, b)) return false;
    double pl = 0, pt = 0, pr = 0, pb = 0;
    bool panel = false;
    for (const auto& m : fixes::hud::RecentMovies(3))
        if (!panel) panel = fixes::hud::ClipStageBounds(m.movie, "_root.m_PageMC.m_Stats", pl, pt, pr, pb);
    if (!panel) return false;
    const mh::Box game{s.gameL, s.gameT, s.gameW, s.gameH}, used{s.l, s.t, s.w, s.h};
    const mh::Span g = mh::OnMenuStage(game, s.bufferW, s.bufferH, l, r, t), u = mh::OnMenuStage(used, s.bufferW, s.bufferH, l, r, t);
    if (!g_haveBase[page]) g_base[page] = u, g_haveBase[page] = true;
    const mh::Span& w = g_base[page];
    const bool same = std::fabs(u.l - w.l) <= 2 && std::fabs(u.r - w.r) <= 2 && std::fabs(u.top - w.top) <= 2;
    // The clip's left bound reaches under the medallion, left of the panel, in the game's own 16:9 layout too.
    const bool inside = u.r <= pr && u.top >= pt;
    const char* name = page ? "Inventory" : "Character";
    logger::Info("StatsBarTest: {}x{} {}: viewport game {},{} {}x{}, used {},{} {}x{}; bars {:.1f}..{:.1f} top {:.1f} (16:9 "
                 "{:.1f}..{:.1f} top {:.1f}; the game's own {:.1f}..{:.1f} top {:.1f}), panel {:.1f}..{:.1f} top {:.1f} "
                 "(menu stage units): {}",
                 s.bufferW, s.bufferH, name, game.l, game.t, game.w, game.h, used.l, used.t, used.w, used.h, u.l, u.r, u.top,
                 w.l, w.r, w.top, g.l, g.r, g.top, pl, pr, pt, same && inside ? "ok" : "FAILED");
    if (s.bufferW * 9 != s.bufferH * 16) g_odd = true;
    Note(same && inside, std::format("{}x{} {}: {:+.0f} units from its 16:9 place (the game {:+.0f})", s.bufferW, s.bufferH,
                                     name, u.l - w.l, g.l - w.l));
    return true;
}

void FitSizes() {
    HWND wnd = fixes::borderless::Window();
    MONITORINFO mi{sizeof mi};
    RECT rc{};
    if (wnd && GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &mi)) rc = mi.rcMonitor;
    for (Size& z : g_sizes) {
        auto f = minimaplogic::FitToMonitor(z.w, z.h, rc.right - rc.left, rc.bottom - rc.top);
        z = {f.w, f.h};
    }
}

void PageTick(int page, double now) {
    double t = now - g_stepAt;
    if (!OnPage(page)) {
        if (t > 6) {
            Note(false, std::format("{} page not reached (window {})", page ? "Inventory" : "Character", gs::ActiveWindowName()));
            Go(Step::Close, now);
        }
        return;
    }
    if (t < 1.5) return;
    if (!g_shot) {
        if (!Judge(page)) {
            if (t < 5) return;
            Note(false, std::format("{} page: health block or panel not found", page ? "Inventory" : "Character"));
        }
        const Size z = g_at < g_sizes.size() ? g_sizes[g_at] : Size{};
        logger::Info("StatsBarTest: SHOT statsbar_{}x{}_{}", z.w, z.h, page ? "inventory" : "character");
        g_shot = true;
        g_stepAt = now - 1.5;
        return;
    }
    if (t < 2.5) return;
    Go(g_step == Step::Second ? Step::Close : Step::Next, now);
}

void OnTick() {
    if (g_step == Step::Done) return;
    const double now = timing::Seconds(), dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (g_releaseAt >= 0) {
        if (now < g_releaseAt) return;
        XINPUT_GAMEPAD g{};
        input::SetFakePad(&g);
        g_releaseAt = -1;
    }
    const bool play = gs::InGameplay() && !fixes::framelimiter::Loading();
    switch (g_step) {
        case Step::Start: {
            if (play) g_played += dt;
            if (g_played < g_delay || !play) return;
            FitSizes();
            int w = 0, h = 0;
            uint64_t f = 0;
            fixes::hud::MeasuredRect m[fixes::hud::kMeasuredRects];
            if (!fixes::hud::Measured(m, w, h, f)) return;
            g_sizes.insert(g_sizes.begin(), Size{w, h});
            logger::Info("StatsBarTest: start size {}x{}, then {} more", w, h, g_sizes.size() - 1);
            return Go(Step::Open, now);
        }
        case Step::Open:
            if (!g_tapped) {
                if (!play) return;
                g_tapped = true;
                return Tap(XINPUT_GAMEPAD_BACK, now);
            }
            return Go(Step::First, now);
        case Step::First:  // the menu opens on the page it was left on
            if (now - g_stepAt < 1.5) return;
            if (!g_shot) g_page = OnPage(1) ? 1 : 0;
            return PageTick(g_page, now);
        case Step::Next:
            Tap(g_page ? XINPUT_GAMEPAD_LEFT_SHOULDER : XINPUT_GAMEPAD_RIGHT_SHOULDER, now);
            return Go(Step::Second, now);
        case Step::Second: return PageTick(1 - g_page, now);
        case Step::Close:
            if (play) g_backFor += dt;
            else g_backFor = 0;
            // HudStartTest watches the HUD for 2.5 s after a menu: a resolution change in that time spoils its verdict.
            if (g_backFor > 3) {
                g_backFor = 0;
                if (++g_at > g_sizes.size()) return Finish();
                const Size z = g_at < g_sizes.size() ? g_sizes[g_at] : g_sizes[0];  // last: the start size back
                bool ok = fixes::resolution::ProbeSetResolution(z.w, z.h);
                logger::Info("StatsBarTest: live change to {}x{} {}", z.w, z.h, ok ? "asked for" : "NOT possible");
                if (g_at == g_sizes.size()) {
                    if (!g_odd && !g_failed) return Finish("no size other than 16:9 was tested");
                    return Finish();
                }
                return Go(Step::Resize, now);
            }
            if (now - g_stepAt > 12) return Note(false, "the menu didn't close"), Finish();
            if (!play && (!g_tapped || now - g_stepAt > 4)) {
                if (!g_tapped) g_stepAt = now;
                g_tapped = true;
                Tap(XINPUT_GAMEPAD_B, now);
            }
            return;
        case Step::Resize:
            if (now - g_stepAt < 3 || !play) return;
            return Go(Step::Open, now);
        case Step::Done: return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_statsbartest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (!probedelay::Read("StatsBarTest", buf, g_delay)) return;
    const char* s = std::strstr(buf, "sizes=");
    for (const char* p = s ? s + 6 : "2560x1080,3840x1080,1920x1200"; *p;) {
        Size z;
        if (std::sscanf(p, "%dx%d", &z.w, &z.h) == 2 && z.w >= 640 && z.h >= 400) g_sizes.push_back(z);
        p += std::strcspn(p, ",\r\n");
        if (*p != ',') break;
        ++p;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("StatsBarTest: probe on: delay {:.0f} s, {} size(s)", g_delay, g_sizes.size());
}
}  // namespace statsbartest
