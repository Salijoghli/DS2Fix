// Still picture behind the pause menu (see pausestill.h, pausestilllogic.h).

#include "fixes/pausestill.h"

#include <windows.h>
#include <d3d9.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include "d3d9hook.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/postfx.h"
#include "log.h"
#include "menu/bosslist.h"
#include "menu/cameditor.h"
#include "menu/menu.h"
#include "menu/photomode.h"
#include "pausestilllogic.h"

namespace fixes::pausestill {
namespace {
namespace fl = fixes::framelimiter;

std::atomic<bool> g_enabled{true};  // test probes switch it off for comparisons
std::atomic<bool> g_want{false};    // game thread: the pause menu alone in front
std::atomic<uint32_t> g_presents{0};

// Render thread (and the reset, which the game makes while its render thread is idle).
std::mutex g_mutex;
::pausestill::State g_state;
uint32_t g_framePresents = ~0u;  // g_presents when this frame's action was decided
::pausestill::Action g_action = ::pausestill::Action::Live;
bool g_shownThisFrame = false;
IDirect3DTexture9* g_copy = nullptr;     // the still (default pool: released before Reset)
IDirect3DSurface9* g_target = nullptr;   // the target the view render left bound when the copy was taken (AddRef'd)
bool g_targetIsBack = false;             // that target is the back buffer: take the current one each frame
D3DSURFACE_DESC g_copyDesc{};
std::atomic<unsigned long long> g_shown{0}, g_captures{0}, g_failures{0};
std::atomic<bool> g_showing{false};
bool g_loggedFirst = false;

void ReleaseAll() {
    if (g_copy) g_copy->Release();
    g_copy = nullptr;
    if (g_target) g_target->Release();
    g_target = nullptr;
    g_targetIsBack = false;
    g_state.Drop();
    if (g_showing.exchange(false)) logger::Info("PauseStill: live frames again");
}

int64_t NowMs() { return static_cast<int64_t>(GetTickCount64()); }

void OnTick() {
    bool want = false;
    if (g_enabled.load(std::memory_order_relaxed) && fl::Paused() && !fl::Loading() && !fl::Frozen() &&
        !::menu::IsOpen() && !::menu::photomode::Busy() && !::menu::cameditor::Busy() && !::menu::bosslist::Busy()) {
        const char* w = fixes::gamestate::ActiveWindowName();
        want = w && _stricmp(w, "ui_core/pausemenu") == 0;
    }
    g_want.store(want, std::memory_order_relaxed);
}

void OnPresent(IDirect3DDevice9*) { g_presents.fetch_add(1, std::memory_order_relaxed); }

void OnBeforeReset() {
    std::lock_guard lock(g_mutex);
    ReleaseAll();
}

bool BackSize(IDirect3DDevice9* dev, uint32_t& w, uint32_t& h) {
    unsigned bw = 0, bh = 0;
    if (!d3d9hook::BackBufferSize(bw, bh)) return false;
    (void)dev;
    w = bw, h = bh;
    return true;
}

// The surface the still goes into this frame (AddRef'd), nullptr if none.
IDirect3DSurface9* TargetNow(IDirect3DDevice9* dev) {
    if (g_targetIsBack) {
        IDirect3DSurface9* back = nullptr;
        if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return nullptr;
        return back;
    }
    if (g_target) g_target->AddRef();
    return g_target;
}

bool Show(IDirect3DDevice9* dev) {
    IDirect3DSurface9* target = TargetNow(dev);
    if (!target) return false;
    IDirect3DSurface9* src = nullptr;
    bool ok = SUCCEEDED(g_copy->GetSurfaceLevel(0, &src)) &&
              SUCCEEDED(dev->StretchRect(src, nullptr, target, nullptr, D3DTEXF_NONE)) &&
              SUCCEEDED(dev->SetRenderTarget(0, target));  // as the view render leaves it (viewport: the whole target)
    if (src) src->Release();
    target->Release();
    return ok;
}

bool Capture(IDirect3DDevice9* dev) {
    IDirect3DSurface9* rt = nullptr;
    IDirect3DSurface9* back = nullptr;
    bool ok = false;
    if (SUCCEEDED(dev->GetRenderTarget(0, &rt)) && rt &&
        SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) && back) {
        D3DSURFACE_DESC rd{}, bd{};
        // Only a full-size target (smaller ones are render-to-texture views) and no multisampling (StretchRect back).
        if (SUCCEEDED(rt->GetDesc(&rd)) && SUCCEEDED(back->GetDesc(&bd)) && rd.Width == bd.Width &&
            rd.Height == bd.Height && rd.MultiSampleType == D3DMULTISAMPLE_NONE) {
            if (g_copy && (g_copyDesc.Width != rd.Width || g_copyDesc.Height != rd.Height || g_copyDesc.Format != rd.Format)) {
                g_copy->Release();
                g_copy = nullptr;
            }
            if (!g_copy && FAILED(fixes::postfx::CreateOwnRenderTexture(dev, rd.Width, rd.Height, rd.Format, &g_copy)))
                g_copy = nullptr;
            IDirect3DSurface9* dst = nullptr;
            if (g_copy && SUCCEEDED(g_copy->GetSurfaceLevel(0, &dst))) {
                ok = SUCCEEDED(dev->StretchRect(rt, nullptr, dst, nullptr, D3DTEXF_NONE));
                dst->Release();
            }
            if (ok) {
                g_copyDesc = rd;
                if (g_target) g_target->Release();
                g_target = nullptr;
                g_targetIsBack = rt == back;
                if (!g_targetIsBack) {
                    g_target = rt;
                    g_target->AddRef();
                }
                if (!g_loggedFirst) {
                    g_loggedFirst = true;
                    logger::Info("PauseStill: picture copied ({}x{}, format {}, {})", rd.Width, rd.Height,
                                 static_cast<int>(rd.Format), g_targetIsBack ? "the back buffer" : "the game's own target");
                }
            }
        } else if (!g_loggedFirst) {
            g_loggedFirst = true;
            logger::Info("PauseStill: view render left a {}x{} target (multisample {}; back buffer {}x{}): no copy", rd.Width,
                         rd.Height, static_cast<int>(rd.MultiSampleType), bd.Width, bd.Height);
        }
    }
    if (back) back->Release();
    if (rt) rt->Release();
    return ok;
}
}  // namespace

bool BeforeView(IDirect3DDevice9* dev) {
    if (!dev) return false;
    std::lock_guard lock(g_mutex);
    uint32_t presents = g_presents.load(std::memory_order_relaxed);
    if (presents != g_framePresents) {  // the first view render of a frame decides for all of it
        g_framePresents = presents;
        g_shownThisFrame = false;
        uint32_t bw = 0, bh = 0;
        bool want = g_want.load(std::memory_order_relaxed) && BackSize(dev, bw, bh);
        g_action = g_state.Frame(want, bw, bh, NowMs());
        if (g_action == ::pausestill::Action::Live && !want && (g_copy || g_target)) ReleaseAll();
    }
    if (g_action != ::pausestill::Action::Show) {
        if (g_showing.exchange(false)) logger::Info("PauseStill: live frames again");
        return false;
    }
    if (g_shownThisFrame) return true;  // more views this frame: skipped as well
    if (g_copy && Show(dev)) {
        g_shownThisFrame = true;
        if (!g_showing.exchange(true)) logger::Info("PauseStill: showing the picture");
        g_shown.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    // Couldn't draw it: live again, a new copy later.
    g_failures.fetch_add(1, std::memory_order_relaxed);
    logger::Info("PauseStill: the picture could not be drawn, live frames again");
    ReleaseAll();
    g_action = ::pausestill::Action::Live;
    g_showing = false;
    return false;
}

void AfterView(IDirect3DDevice9* dev) {
    if (!dev) return;
    std::lock_guard lock(g_mutex);
    if (g_action != ::pausestill::Action::Capture) return;
    uint32_t bw = 0, bh = 0;
    bool ok = BackSize(dev, bw, bh) && Capture(dev);
    if (ok) g_captures.fetch_add(1, std::memory_order_relaxed);
    else g_failures.fetch_add(1, std::memory_order_relaxed);
    g_state.Captured(ok, bw, bh);
    // The rest of this frame's views render live; Show from the next frame on.
    g_action = ::pausestill::Action::Live;
}

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    if (g_enabled.exchange(on) != on) logger::Info("PauseStill: {}", on ? "on" : "off (the world drawn every frame)");
}

Stats GetStats() {
    Stats s;
    s.shown = g_shown.load(std::memory_order_relaxed);
    s.captures = g_captures.load(std::memory_order_relaxed);
    s.failures = g_failures.load(std::memory_order_relaxed);
    s.showing = g_showing.load(std::memory_order_relaxed);
    return s;
}

void Install() {
    fl::AddTickListener(&OnTick);
    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
    logger::Info("PauseStill: installed ({})", Enabled() ? "on" : "off");
}
}  // namespace fixes::pausestill
