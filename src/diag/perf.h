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
    kCpuCount
};
enum Gpu : int { kGpuShadows, kGpuAo, kGpuSharpen, kGpuGrain, kGpuCount };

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

// A DS2Fix listener (tick, HUD update, HUD draw) registered at `site`:`line` took `qpcTicks` (game thread only; other
// threads are ignored). The slowest of the frame is named in the long frame line.
void NoteListener(const char* site, int line, int64_t qpcTicks);

// GPU spans (any thread with the device; nested spans of the same kind are ignored).
void GpuBegin(IDirect3DDevice9* dev, Gpu g);
void GpuEnd(IDirect3DDevice9* dev, Gpu g);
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

// framelimiter: start of every Game::Tick (closes the previous frame's numbers).
void EndFrame();
// The frame that just ended, as text for the long frame line: "game tick .. ms (game thread CPU ..), Present ..".
std::string LastFrameText();
// Watchdog: the per-minute line (resets the averages).
void PerfLine();
}  // namespace diag::perf
