// Startup probe (see introtest.h).

#include "introtest.h"

#include <windows.h>
#include <d3d9.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace introtest {
namespace {
constexpr UINT kW = 320, kH = 180;  // read-back size
constexpr int kCellsX = 8, kCellsY = 8;
constexpr int kLitPeak = 24;

std::atomic<bool> g_on{false};
std::atomic<bool> g_done{false};
double g_t0 = 0;       // timing::Seconds() at process start
double g_maxSecs = 12;  // watched after the last logo finished (or after launch without logos: + 20 s)
std::mutex g_m;

// Present thread state.
IDirect3DSurface9* g_small = nullptr;
IDirect3DSurface9* g_sys = nullptr;
bool g_readFailed = false;
unsigned long long g_presents = 0;
struct Pic {
    int r = -1, g = -1, b = -1, peak = -1, lit = -1;
    bool black = false;
};
Pic g_prev;
int g_same = 0;
double g_runStart = 0;
std::atomic<bool> g_event{false};  // something was logged since the last present line
std::atomic<HWND> g_window{nullptr};

// Video state (video thread) and results.
struct Video {
    void* bink = nullptr;
    char name[64] = {};
    bool logo = false, drawn = false;
};
Video g_videos[16];
int g_logos = 0, g_logosFinished = 0, g_logoFramesDrawn = 0;
double g_firstLogo = -1, g_lastLogoDone = -1;
std::atomic<double> g_loadingAt{-1};  // the loading screen after the logos came (ends the logo phase)
bool g_hooksBeforeLogo = false;
std::atomic<bool> g_hooksIn{false};
int g_logoPhasePresents = 0, g_logoPhaseLit = 0, g_changes = 0, g_resets = 0, g_windowChanges = 0;

// Game thread state.
int g_loading = -1, g_foreground = -1;
std::string g_menu;
RECT g_rect{};
bool g_rectKnown = false;
double g_titleAt = -1, g_startScreenAt = -1;

double Now() { return timing::Seconds() - g_t0; }

void Event() { g_event = true; }

Video* Find(void* bink) {
    for (auto& v : g_videos)
        if (v.bink == bink) return &v;
    return nullptr;
}

bool LogoPhase(double t) {
    if (g_firstLogo < 0 || t < g_firstLogo) return false;
    if (g_logosFinished < g_logos) return true;
    // 0.3 s after the last logo, unless the loading screen came first: its fade-in is the game's own picture (a quick
    // start, 2026-12-10: the fade reached peak 25 within the 0.3 s).
    if (g_loadingAt >= g_lastLogoDone && g_lastLogoDone >= 0 && t >= g_loadingAt) return false;
    return g_lastLogoDone >= 0 && t < g_lastLogoDone + 0.3;
}

void Release() {
    if (g_small) g_small->Release();
    if (g_sys) g_sys->Release();
    g_small = g_sys = nullptr;
}

bool Read(IDirect3DDevice9* device, Pic& pic) {
    if (g_readFailed) return false;
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return false;
    D3DSURFACE_DESC desc{};
    bb->GetDesc(&desc);
    bool ok = desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8;
    if (ok && !g_small) {
        ok = SUCCEEDED(
                 device->CreateRenderTarget(kW, kH, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &g_small, nullptr)) &&
             SUCCEEDED(device->CreateOffscreenPlainSurface(kW, kH, desc.Format, D3DPOOL_SYSTEMMEM, &g_sys, nullptr));
    }
    ok = ok && SUCCEEDED(device->StretchRect(bb, nullptr, g_small, nullptr, D3DTEXF_LINEAR)) &&
         SUCCEEDED(device->GetRenderTargetData(g_small, g_sys));
    bb->Release();
    D3DLOCKED_RECT lr{};
    if (ok) ok = SUCCEEDED(g_sys->LockRect(&lr, nullptr, D3DLOCK_READONLY));
    if (!ok) {
        g_readFailed = true;
        logger::Info("IntroTest: back buffer read-back not possible (format {}), pictures not logged",
                     static_cast<int>(desc.Format));
        Release();
        return false;
    }
    // A8R8G8B8 / X8R8G8B8: B, G, R, A bytes.
    double sr = 0, sg = 0, sb = 0, lit = 0;
    double cell[kCellsY][kCellsX] = {};
    for (UINT y = 0; y < kH; ++y) {
        const uint8_t* row = static_cast<const uint8_t*>(lr.pBits) + y * lr.Pitch;
        for (UINT x = 0; x < kW; ++x) {
            double b = row[x * 4], g = row[x * 4 + 1], r = row[x * 4 + 2];
            double l = 0.299 * r + 0.587 * g + 0.114 * b;
            sr += r, sg += g, sb += b;
            if (l > 32) lit += 1;
            cell[y * kCellsY / kH][x * kCellsX / kW] += l;
        }
    }
    g_sys->UnlockRect();
    double n = static_cast<double>(kW) * kH, per = n / (kCellsX * kCellsY), peak = 0;
    for (auto& row : cell)
        for (double c : row) peak = std::max(peak, c / per);
    pic.r = static_cast<int>(sr / n + 0.5);
    pic.g = static_cast<int>(sg / n + 0.5);
    pic.b = static_cast<int>(sb / n + 0.5);
    pic.peak = static_cast<int>(peak + 0.5);
    pic.lit = static_cast<int>(100 * lit / n + 0.5);
    return true;
}

bool Similar(const Pic& a, const Pic& b) {
    return a.black == b.black && std::abs(a.r - b.r) <= 2 && std::abs(a.g - b.g) <= 2 && std::abs(a.b - b.b) <= 2 &&
           std::abs(a.peak - b.peak) <= 4;
}

void Result() {
    if (g_done.exchange(true)) return;
    std::lock_guard lk(g_m);
    double title = g_startScreenAt;
    bool fail = g_logoPhaseLit > 0 || g_logoFramesDrawn > 0 || g_logos == 0;
    logger::Info("IntroTest: RESULT {} Start Game screen at {:.2f} s; logos {} (first opened at {:.2f} s, hooks in "
                 "before it: {}); logo phase {} presents, {} showed a lit picture, logo frames drawn {}; picture "
                 "changes {}; resets {}; window changes {}",
                 fail ? "FAIL" : "PASS", title, g_logos, g_firstLogo, g_hooksBeforeLogo ? "yes" : "no",
                 g_logoPhasePresents, g_logoPhaseLit, g_logoFramesDrawn, g_changes, g_resets, g_windowChanges);
}

// Game thread, every frame.
void OnTick() {
    if (!g_on || g_done) return;
    double t = Now();
    int loading = fixes::framelimiter::Loading() ? 1 : 0;
    if (loading != g_loading) {
        logger::Info("IntroTest: loading {} t {:.3f}", loading, t);
        // Also when the first tick already sees it (a quick start: the logos were skipped before the probe's first tick).
        if (loading && g_loading != 1) {
            logger::Info("IntroTest: PHASE loading screen t {:.3f}", t);
            if (g_firstLogo >= 0 && g_loadingAt < 0) g_loadingAt = t;
        }
        if (!loading && g_loading == 1 && g_startScreenAt < 0 && g_firstLogo >= 0) {
            g_startScreenAt = t;  // the title map is loaded: "Start Game" (waits for a key; not a menu window)
            logger::Info("IntroTest: PHASE Start Game screen t {:.3f}", t);
        }
        g_loading = loading;
        Event();
    }
    std::string menu = fixes::gamestate::ActiveWindowName();
    if (menu != g_menu) {
        logger::Info("IntroTest: menu window '{}' t {:.3f}", menu, t);
        g_menu = menu;
        Event();
        if (g_titleAt < 0 && menu.find("startmenu") != std::string::npos) {
            g_titleAt = t;
            logger::Info("IntroTest: PHASE title t {:.3f}", t);
        }
    }
    if (HWND w = g_window.load()) {
        RECT r{}, c{};
        GetWindowRect(w, &r);
        GetClientRect(w, &c);
        int fg = GetForegroundWindow() == w ? 1 : 0;
        if (!g_rectKnown || !EqualRect(&r, &g_rect) || fg != g_foreground) {
            if (g_rectKnown && !EqualRect(&r, &g_rect)) ++g_windowChanges;
            logger::Info("IntroTest: window {},{} {}x{} client {}x{} foreground {} iconic {} (input active {}) "
                         "t {:.3f}",
                         r.left, r.top, r.right - r.left, r.bottom - r.top, c.right, c.bottom, fg,
                         IsIconic(w) ? 1 : 0, input::IsGameActive() ? 1 : 0, t);
            g_rect = r;
            g_rectKnown = true;
            g_foreground = fg;
            Event();
        }
    }
    double end = g_lastLogoDone >= 0 && g_logosFinished == g_logos ? g_lastLogoDone + g_maxSecs : 20 + g_maxSecs;
    if ((g_titleAt >= 0 && t > g_titleAt + 2) || t > end) Result();
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_introtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    {
        std::ifstream f(flag);
        std::string line;
        while (std::getline(f, line))
            if (line.rfind("secs=", 0) == 0) g_maxSecs = std::clamp(std::atof(line.c_str() + 5), 3.0, 600.0);
    }
    DeleteFileW(flag.c_str());
    FILETIME created{}, exited{}, kernel{}, user{}, now{};
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    GetSystemTimePreciseAsFileTime(&now);
    auto u64 = [](FILETIME f) { return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    g_t0 = timing::Seconds() - static_cast<double>(u64(now) - u64(created)) / 1e7;
    fixes::framelimiter::AddTickListener(&OnTick);
    g_on = true;
    logger::Info("IntroTest: probe on (until {:.0f} s after the logos); DS2Fix loaded at t {:.3f}",
                 g_maxSecs, Now());
}

bool On() { return g_on && !g_done; }

void NoteHooksIn() { g_hooksIn = true; }

void NoteOpen(void* bink, const char* name, bool logo) {
    if (!On()) return;
    std::lock_guard lk(g_m);
    double t = Now();
    for (auto& v : g_videos)
        if (!v.bink || v.bink == bink) {
            v = Video{};
            v.bink = bink;
            strncpy_s(v.name, name, _TRUNCATE);
            v.logo = logo;
            break;
        }
    if (logo) {
        if (g_logos++ == 0) {
            g_firstLogo = t;
            g_hooksBeforeLogo = g_hooksIn.load();
            logger::Info("IntroTest: PHASE first logo t {:.3f} (skip hooks in before it: {})", t,
                         g_hooksBeforeLogo ? "yes" : "no, installed from its open");
        }
    }
    logger::Info("IntroTest: video open {}{} t {:.3f}", name, logo ? " (logo)" : "", t);
    Event();
}

void NoteFinish(void* bink) {
    if (!On()) return;
    std::lock_guard lk(g_m);
    double t = Now();
    Video* v = Find(bink);
    ++g_logosFinished;
    g_lastLogoDone = t;
    logger::Info("IntroTest: video finish {} t {:.3f} (skipped)", v ? v->name : "?", t);
    if (g_logosFinished == g_logos) logger::Info("IntroTest: PHASE logos done t {:.3f} (so far)", t);
    Event();
}

void NoteDraw(void* bink) {
    if (!On()) return;
    std::lock_guard lk(g_m);
    Video* v = Find(bink);
    if (!v || v->drawn) return;
    v->drawn = true;
    if (v->logo) ++g_logoFramesDrawn;
    logger::Info("IntroTest: video first draw {} t {:.3f}", v->name, Now());
    Event();
}

void OnPresent(IDirect3DDevice9* device, bool black) {
    if (g_done && g_small) Release();
    if (!On()) return;
    if (!g_window.load()) {
        D3DDEVICE_CREATION_PARAMETERS cp{};
        if (SUCCEEDED(device->GetCreationParameters(&cp))) g_window = cp.hFocusWindow;
    }
    double t = Now();
    ++g_presents;
    if (g_presents == 1) logger::Info("IntroTest: PHASE first present t {:.3f}", t);
    Pic pic;
    pic.black = black;
    if (!Read(device, pic)) return;
    std::lock_guard lk(g_m);
    bool logoPhase = LogoPhase(t);
    if (logoPhase) {
        ++g_logoPhasePresents;
        if (!black && pic.peak > kLitPeak) ++g_logoPhaseLit;
    }
    bool same = g_prev.r >= 0 && Similar(pic, g_prev);
    if (g_prev.r >= 0 && !same) ++g_changes;
    bool event = g_event.exchange(false);
    if (same && !event && !logoPhase && t - g_runStart < 2) {
        ++g_same;
        return;
    }
    if (g_same > 0) logger::Info("IntroTest:   (same picture x{} until t {:.3f})", g_same, t);
    logger::Info("IntroTest: present {} t {:.3f} game rgb {},{},{} peak {} lit {}% shown {}{}", g_presents, t, pic.r,
                 pic.g, pic.b, pic.peak, pic.lit, black ? "black" : "game", logoPhase ? " logo phase" : "");
    g_prev = pic;
    g_same = 0;
    g_runStart = t;
}

void OnBeforeReset() {
    if (!g_on) return;
    Release();
    if (g_done) return;
    std::lock_guard lk(g_m);
    ++g_resets;
    logger::Info("IntroTest: reset t {:.3f}", Now());
    Event();
}
}  // namespace introtest
