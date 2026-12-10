// Still picture behind the pause menu: in-game check (see stilltest.h).

#include "stilltest.h"

#include <windows.h>
#include <d3d9.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "d3d9hook.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/pausestill.h"
#include "fixes/resolution.h"
#include "gpuload.h"
#include "input.h"
#include "log.h"

namespace stilltest {
namespace {
namespace fl = fixes::framelimiter;
namespace ps = fixes::pausestill;

double g_delay = 5;
int g_resW = 0, g_resH = 0;

// game thread -> probe thread
std::atomic<bool> g_gameplaySeen{false};
std::atomic<bool> g_pauseMenu{false};  // the pause menu window in front
// probe thread -> game thread: a resolution change through the options slider's path (game thread only)
std::atomic<int> g_askW{0}, g_askH{0};

void OnTick() {
    const char* w = fixes::gamestate::ActiveWindowName();
    g_pauseMenu = fl::Paused() && w && _stricmp(w, "ui_core/pausemenu") == 0;
    if (!fl::Paused() && !fl::Loading() && fixes::gamestate::InGameplay()) g_gameplaySeen = true;
    if (int aw = g_askW.exchange(0)) {
        int ah = g_askH.exchange(0);
        bool ok = fixes::resolution::ProbeSetResolution(aw, ah);
        logger::Info("StillTest: resolution {}x{} asked of the game: {}", aw, ah, ok ? "ok" : "NOT available");
    }
}

// ---- the presented frame, read back on the Present thread
constexpr int kGw = 64, kGh = 36;
std::mutex g_grabMutex;
std::atomic<bool> g_grabWanted{false}, g_grabDone{false};
std::vector<float> g_grid;  // kGw * kGh luminance 0..255
std::string g_grabWhy;
unsigned g_grabW = 0, g_grabH = 0;

void Grab(IDirect3DDevice9* dev) {
    std::vector<float> grid(kGw * kGh, 0.0f);
    std::string why;
    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* sys = nullptr;
    D3DSURFACE_DESC d{};
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || FAILED(back->GetDesc(&d))) {
        why = "no back buffer";
    } else if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        why = std::format("back buffer format {}", static_cast<int>(d.Format));
    } else if (FAILED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
               FAILED(dev->GetRenderTargetData(back, sys))) {
        why = "read-back failed";
    } else {
        D3DLOCKED_RECT lr{};
        if (FAILED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
            why = "lock failed";
        } else {
            std::vector<double> sum(kGw * kGh, 0.0);
            std::vector<int> n(kGw * kGh, 0);
            for (UINT y = 0; y < d.Height; y += 2) {
                const auto* row = reinterpret_cast<const uint8_t*>(lr.pBits) + static_cast<size_t>(y) * lr.Pitch;
                int gy = static_cast<int>(y * kGh / d.Height);
                for (UINT x = 0; x < d.Width; x += 2) {
                    const uint8_t* p = row + x * 4;  // B G R X
                    int gx = static_cast<int>(x * kGw / d.Width);
                    sum[gy * kGw + gx] += 0.114 * p[0] + 0.587 * p[1] + 0.299 * p[2];
                    ++n[gy * kGw + gx];
                }
            }
            sys->UnlockRect();
            for (int i = 0; i < kGw * kGh; ++i) grid[i] = n[i] ? static_cast<float>(sum[i] / n[i]) : 0.0f;
        }
    }
    if (sys) sys->Release();
    if (back) back->Release();
    std::lock_guard lock(g_grabMutex);
    g_grid = std::move(grid);
    g_grabWhy = why;
    g_grabW = d.Width, g_grabH = d.Height;
    g_grabDone = true;
}

void OnPresent(IDirect3DDevice9* dev) {
    if (!dev || !g_grabWanted.exchange(false)) return;
    Grab(dev);
}

// The next presented frame's grid; empty on failure.
std::vector<float> GrabNow(std::string& why) {
    g_grabDone = false;
    g_grabWanted = true;
    for (int i = 0; i < 300 && !g_grabDone.load(); ++i) Sleep(10);
    std::lock_guard lock(g_grabMutex);
    why = g_grabDone ? g_grabWhy : "no Present in 3 s";
    if (!g_grabDone || !why.empty()) return {};
    return g_grid;
}

// ---- checks
int g_checks = 0, g_fails = 0;
void Check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) ++g_fails;
    logger::Info("StillTest: {} {}", ok ? "ok  " : "FAIL", what);
}

void Shot(const char* name) {
    logger::Info("StillTest: SHOT {}", name);
    Sleep(700);  // the watcher's screenshot
}

void TapEsc() {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE;
    input::Send(in);
    Sleep(150);  // held over several frames: the game reads the keyboard once a frame
    in.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
    input::Send(in);
}

bool WaitFor(bool want, double secs) {
    for (int i = 0; i < secs * 20; ++i) {
        if (g_pauseMenu.load() == want) return true;
        Sleep(50);
    }
    return g_pauseMenu.load() == want;
}

// Average GPU % over `secs`, -1 without nvml.
int GpuOver(double secs) {
    int sum = 0, n = 0;
    for (int i = 0; i < secs * 4; ++i) {
        Sleep(250);
        if (int g = gpuload::Load(); g >= 0) sum += g, ++n;
    }
    return n ? sum / n : -1;
}

std::string GpuText(int g) { return g >= 0 ? std::format("{}%", g) : std::string("?"); }

// Shown frames over `secs` (still on: about the frame rate, off: 0).
unsigned long long ShownOver(double secs) {
    auto a = ps::GetStats().shown;
    Sleep(static_cast<DWORD>(secs * 1000));
    return ps::GetStats().shown - a;
}

// The still shown (a new copy taken since `capturesBefore`), and the copy matching the live picture.
void CheckStill(const char* tag, unsigned long long capturesBefore) {
    Sleep(2500);
    auto st = ps::GetStats();
    Check(st.captures > capturesBefore && st.showing,
          std::format("{}: copy taken ({} new) and shown", tag, st.captures - capturesBefore));
    auto n = ShownOver(1.0);
    Check(n >= 20, std::format("{}: {} frames from the copy in 1 s", tag, n));
    std::string shot = std::format("still_on_{}", tag);
    Shot(shot.c_str());
    std::string why;
    auto still = GrabNow(why);
    int gpuStill = GpuOver(2);
    ps::SetEnabled(false);
    Sleep(500);
    Check(!ps::GetStats().showing && ShownOver(0.5) == 0, std::format("{}: switch off: live frames", tag));
    shot = std::format("still_off_{}", tag);
    Shot(shot.c_str());
    std::string why2;
    auto live = GrabNow(why2);
    int gpuLive = GpuOver(2);
    ps::SetEnabled(true);
    if (still.empty() || live.empty()) {
        Check(false, std::format("{}: frame read-back: {} / {}", tag, why.empty() ? "ok" : why, why2.empty() ? "ok" : why2));
    } else {
        double mean = 0, worst = 0, lum = 0;
        for (size_t i = 0; i < still.size(); ++i) {
            if (i % kGw < 10 && i / kGw < 4) continue;  // top left: an overlay's own numbers (FPS / GPU OSD) change
            double d = std::fabs(still[i] - live[i]);
            mean += d, worst = std::max(worst, d), lum += live[i];
        }
        mean /= still.size(), lum /= still.size();
        Check(mean < 2.0 && worst < 24.0 && lum > 2.0,
              std::format("{}: still against live ({}x{}): mean difference {:.2f}, worst cell {:.1f} of 255, live mean "
                          "luminance {:.1f}",
                          tag, g_grabW, g_grabH, mean, worst, lum));
    }
    logger::Info("StillTest: {}: GPU {} with the still, {} live (pause menu cap {})", tag, GpuText(gpuStill),
                 GpuText(gpuLive), fl::PauseMenuCap() ? "on" : "off");
}

DWORD WINAPI Run(LPVOID) {
    for (int i = 0; !g_gameplaySeen.load() && i < 600 * 10; ++i) Sleep(100);
    if (!g_gameplaySeen.load()) {
        logger::Write("StillTest: RESULT SKIP gameplay never came (10 min)");
        return 0;
    }
    Sleep(static_cast<DWORD>(g_delay * 1000));
    if (!ps::Enabled()) ps::SetEnabled(true);
    unsigned bw0 = 0, bh0 = 0;
    d3d9hook::BackBufferSize(bw0, bh0);
    logger::Info("StillTest: start (back buffer {}x{}, GPU load {})", bw0, bh0,
                 gpuload::Available() ? "from nvml" : "not available");
    auto before = ps::GetStats();
    Check(!before.showing && ShownOver(0.5) == 0, "gameplay: nothing shown from a copy");
    int gpuPlay = GpuOver(2);
    for (int tries = 0; tries < 3 && !g_pauseMenu.load(); ++tries) {
        TapEsc();
        WaitFor(true, 3);
    }
    if (!g_pauseMenu.load()) {
        logger::Write("StillTest: RESULT SKIP the pause menu didn't open (game window not in front?)");
        return 0;
    }
    logger::Info("StillTest: pause menu open (GPU {} in gameplay before)", GpuText(gpuPlay));
    CheckStill("open", before.captures);
    // On again after the off phase: a new copy.
    CheckStill("again", ps::GetStats().captures);
    if (g_resW > 0 && g_resH > 0 && bw0 > 0) {
        auto c = ps::GetStats().captures;
        g_askH = g_resH;
        g_askW = g_resW;
        unsigned bw = 0, bh = 0;
        for (int i = 0; i < 100; ++i) {
            Sleep(100);
            d3d9hook::BackBufferSize(bw, bh);
            if (bw == static_cast<unsigned>(g_resW) && bh == static_cast<unsigned>(g_resH)) break;
        }
        Check(bw == static_cast<unsigned>(g_resW) && bh == static_cast<unsigned>(g_resH) && g_pauseMenu.load(),
              std::format("resolution change in the pause menu: back buffer {}x{}, menu still open", bw, bh));
        CheckStill("newsize", c);
        c = ps::GetStats().captures;
        g_askH = static_cast<int>(bh0);
        g_askW = static_cast<int>(bw0);
        for (int i = 0; i < 100; ++i) {
            Sleep(100);
            d3d9hook::BackBufferSize(bw, bh);
            if (bw == bw0 && bh == bh0) break;
        }
        Check(bw == bw0 && bh == bh0, std::format("back to {}x{}", bw, bh));
        CheckStill("backsize", c);
    }
    TapEsc();
    bool closed = WaitFor(false, 3);
    Sleep(300);
    Check(closed && !ps::GetStats().showing && ShownOver(0.5) == 0, "Esc: the menu closed, live frames");
    Shot("still_closed");
    logger::Info("StillTest: RESULT {} ({} checks, {} failed)", g_fails ? "FAIL" : "PASS", g_checks, g_fails);
    return 0;
}

double Opt(const char* buf, const char* key, double def, double lo, double hi) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double v = std::atof(s + std::strlen(key));
    return v >= lo && v <= hi ? v : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_stilltest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_delay = Opt(buf, "delay=", 5, 0, 1200);
    if (const char* s = std::strstr(buf, "res=")) std::sscanf(s + 4, "%dx%d", &g_resW, &g_resH);
    fl::AddTickListener(&OnTick);
    d3d9hook::AddListener(&OnPresent, nullptr);
    if (HANDLE h = CreateThread(nullptr, 0, &Run, nullptr, 0, nullptr)) CloseHandle(h);
    logger::Info("StillTest: probe on (delay {:g} s{})", g_delay,
                 g_resW > 0 ? std::format(", resolution change to {}x{}", g_resW, g_resH) : std::string());
}
}  // namespace stilltest
