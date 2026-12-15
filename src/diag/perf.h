#pragma once
// Frame cost accounting (always on, cheap):
//   CPU   time spent in a few places per frame (Present, EndScene, the game's tick, the frame limiter's wait, DS2Fix's
//         own work by thread), plus the game / render thread CPU time and the process's page faults per frame. Read
//         by the long frame line (fixes/gametiming) so a hitch says where its time went.
//   GPU   D3D9 timestamp queries around DS2Fix's own passes (ambient occlusion, sharpen, film grain) and around the
//         game's shadow map rendering (while a square shadow-map-sized depth surface is bound), read back a few frames
//         later without waiting.
//   A "Perf:" line next to the health line every minute: averages per frame.
#include <cstdint>
#include <string>
#include <vector>

struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace diag::perf {
enum Cpu : int {
    kPresent,       // the real IDirect3DDevice9::Present (GPU wait / v-sync / driver queue)
    kEndScene,      // the real EndScene
    kGameTick,      // the game's Game::Tick (update; waits for the render thread)
    kLimiterWait,   // DS2Fix frame limiter pacing (and the load work done in it)
    kOurTick,       // DS2Fix tick listeners (game thread)
    kOurHud,        // DS2Fix HUD update work and HUD update / draw listeners (game thread, inside the game's tick)
    kOurPresent,    // DS2Fix Present listeners and overlay (Present thread)
    kOurRender,     // DS2Fix render-thread work: post FX (AO, sharpen), shadow cascade fit
    kOurSave,       // save backup hooks
    kGameCall,      // game work a DS2Fix tick listener started (GameCallScope): the game's time, not DS2Fix's
    kCpuCount
};
// kGpuLuma: diag/darken.cpp; kGpuView: the game's whole view render (shadows, scene, post chain; postfx's detour);
// kGpuUpscale: render scale's upscale (FSR 1 or bilinear).
enum Gpu : int { kGpuShadows, kGpuAo, kGpuSharpen, kGpuGrain, kGpuLuma, kGpuSmaa, kGpuGrade, kGpuView, kGpuUpscale, kGpuCount };

void AddCpu(Cpu c, int64_t qpcTicks);
int64_t Qpc();
struct CpuScope {
    Cpu c;
    int64_t t0;
    explicit CpuScope(Cpu cat) : c(cat), t0(Qpc()) {}
    ~CpuScope() { AddCpu(c, Qpc() - t0); }
    CpuScope(const CpuScope&) = delete;
    CpuScope& operator=(const CpuScope&) = delete;
};

// Game work DS2Fix starts from a tick listener (game thread), such as a Soul Splitter split through the gear setter:
// its time is moved from DS2Fix's tick to kGameCall and taken out of the listener's own time, and the long frame line
// names it ("game work started by DS2Fix ... (what)"). On other threads it is only counted in kGameCall.
void AddGameCall(const char* what, int64_t qpcTicks);
int64_t GameCallTicks();  // game thread: all game-call ticks so far (a listener's own time = its time - this delta)
struct GameCallScope {
    const char* what;
    int64_t t0;
    explicit GameCallScope(const char* w) : what(w), t0(Qpc()) {}
    ~GameCallScope() { AddGameCall(what, Qpc() - t0); }
    GameCallScope(const GameCallScope&) = delete;
    GameCallScope& operator=(const GameCallScope&) = delete;
};

// A DS2Fix listener (tick, HUD update, HUD draw) registered at `site`:`line` took `qpcTicks` (game thread only; other
// threads are ignored). The slowest of the frame is named in the long frame line.
void NoteListener(const char* site, int line, int64_t qpcTicks);

// Part profile (the CPU probe's `parts=1`; off otherwise, then NotePart costs one load): time per listener (every
// NoteListener) and per named piece of DS2Fix work (NotePart: HUD update steps), summed until TakeParts. Any thread.
void SetPartProfile(bool on);
bool PartProfile();
void NotePart(const char* site, int line, int64_t qpcTicks);
struct PartTime {
    std::string name;  // "site:line" ("site" alone for line 0)
    double ms = 0;
    uint64_t calls = 0;
};
std::vector<PartTime> TakeParts();  // slowest first
struct PartScope {  // NotePart(site, 0, span) when the profile is on
    const char* site;
    int64_t t0;
    explicit PartScope(const char* s) : site(s), t0(PartProfile() ? Qpc() : 0) {}
    ~PartScope() {
        if (t0) NotePart(site, 0, Qpc() - t0);
    }
    PartScope(const PartScope&) = delete;
    PartScope& operator=(const PartScope&) = delete;
};

// GPU spans (any thread with the device; nested spans of the same kind are ignored).
void GpuBegin(IDirect3DDevice9* dev, Gpu g);
void GpuEnd(IDirect3DDevice9* dev, Gpu g);
// Since startup (never reset, unlike the per-minute line): GPU ms summed over the timed frames a kind ran in, and how
// many frames that was. For the graphics self-test's cost window (two snapshots).
void GpuTotal(Gpu g, double& ms, uint64_t& frames);
struct GpuScope {
    IDirect3DDevice9* dev;
    Gpu g;
    GpuScope(IDirect3DDevice9* d, Gpu kind) : dev(d), g(kind) { GpuBegin(dev, g); }
    ~GpuScope() { GpuEnd(dev, g); }
    GpuScope(const GpuScope&) = delete;
    GpuScope& operator=(const GpuScope&) = delete;
};

// d3d9hook: right before the real Present (frame boundary for the GPU queries), at EndScene (render thread id) and at
// SetDepthStencilSurface (shadow map spans); before Reset (queries released).
void OnPresent(IDirect3DDevice9* dev);
void OnEndScene();
void OnSetDepthStencil(IDirect3DDevice9* dev, IDirect3DSurface9* surface);
void OnBeforeReset();

// Thread ids as last seen, 0 = not yet: the game thread (Game::Tick), the render thread (EndScene), Present's thread.
// Any thread (the CPU probe names threads with them).
void ThreadIds(unsigned long& game, unsigned long& render, unsigned long& present);

// Running totals since startup, frames outside loads only (the CPU probe takes per-window deltas). Any thread.
struct Totals {
    uint64_t frames = 0;
    double frameMs = 0, ms[kCpuCount] = {};
};
Totals RunningTotals();

// framelimiter: start of every Game::Tick (closes the previous frame's numbers).
void EndFrame();
// The frame that just ended, as text for the long frame line: "game tick .. ms (game thread CPU ..), Present ..".
std::string LastFrameText();
// Watchdog: the per-minute line (resets the averages).
void PerfLine();
}  // namespace diag::perf
