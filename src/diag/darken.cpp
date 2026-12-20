// Screen darkening detector: see darken.h; the decision is darkenlogic.h.

#include "diag/darken.h"

#include <windows.h>
#include <d3d9.h>

#include <atomic>
#include <cmath>
#include <deque>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "d3d9hook.h"
#include "darkenlogic.h"
#include "diag/perf.h"
#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "fixes/envvolume.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "localhooks.h"
#include "log.h"
#include "menu/menu.h"
#include "menu/photomode.h"
#include "wherelogic.h"

namespace diag::darken {
namespace {
constexpr UINT kW = 32, kH = 18;    // one frame's shrunk copy (576 points, each the bilinear mix of 4 pixels)
constexpr int kBatch = 4;           // frames side by side in one target, read back with one copy (the copy, not the
                                    // shrink, cost 0.14 ms of GPU time when made every frame)
constexpr int kSlots = 3;           // batches in flight
constexpr int kMaxWaitFrames = 8;   // a copy not done by then is dropped (never waited for)
constexpr size_t kKeepEvents = 5;   // for summary.txt

struct Cell {  // one frame of a batch
    darkenlogic::Sample sample;
    fixes::envvolume::Box boxes[fixes::envvolume::kMaxFrameBoxes];
    int boxN = 0;
    unsigned engaged = 0;
    double fps = 0;
};
struct Slot {
    IDirect3DSurface9* rt = nullptr;
    IDirect3DSurface9* sys = nullptr;
    IDirect3DQuery9* query = nullptr;
    bool pending = false;  // its copy was queued and not read yet
    int waited = 0;
    int n = 0;             // frames shrunk into it so far
    Cell cells[kBatch];
};

// Render thread (Present) only.
Slot g_slots[kSlots];
int g_next = 0;
IDirect3DDevice9* g_dev = nullptr;
D3DFORMAT g_format = D3DFMT_UNKNOWN;
bool g_failed = false;
int g_copyFails = 0;  // in a row
uint64_t g_frame = 0;
int64_t g_lastPresent = 0;
double g_fps = 0;
darkenlogic::Detector g_det;
struct Meta {  // a sample's ambient volume boxes, fix draws and fps
    fixes::envvolume::Box boxes[fixes::envvolume::kMaxFrameBoxes];
    int boxN = 0;
    uint64_t frame = 0;
    unsigned engaged = 0;
    double fps = 0;
    void From(const Cell& c) {
        boxN = c.boxN, frame = c.sample.frame, engaged = c.engaged, fps = c.fps;
        for (int i = 0; i < c.boxN; ++i) boxes[i] = c.boxes[i];
    }
};
Meta g_metaPrev[2];  // the last two samples read (newest first)
// The pending step's own frame and the one before it (the step is confirmed up to kFlashSec later).
Meta g_metaStep, g_metaStepBefore;
bool g_metaStepBeforeOk = false;

LARGE_INTEGER g_freq{};
int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Ms(int64_t ticks) { return ticks * 1000.0 / static_cast<double>(g_freq.QuadPart); }

std::mutex g_mutex;  // the events and the cost (read by the report and the Perf line)
std::deque<std::string> g_events;
int64_t g_costTicks = 0;
uint64_t g_costFrames = 0, g_read = 0, g_dropped = 0, g_skipped = 0;

void Release() {
    for (auto& s : g_slots) {
        if (s.rt) s.rt->Release();
        if (s.sys) s.sys->Release();
        if (s.query) s.query->Release();
        s = Slot{};
    }
    g_dev = nullptr;
    g_det.Reset();
}

void OnBeforeReset() { Release(); }

bool Create(IDirect3DDevice9* dev, D3DFORMAT fmt) {
    for (auto& s : g_slots) {
        if (FAILED(dev->CreateRenderTarget(kW * kBatch, kH, fmt, D3DMULTISAMPLE_NONE, 0, FALSE, &s.rt, nullptr)) ||
            FAILED(dev->CreateOffscreenPlainSurface(kW * kBatch, kH, fmt, D3DPOOL_SYSTEMMEM, &s.sys, nullptr)) ||
            FAILED(dev->CreateQuery(D3DQUERYTYPE_EVENT, &s.query)))
            return false;
    }
    g_dev = dev;
    g_format = fmt;
    return true;
}

// The average brightness and the tiles of each of the batch's `n` frames.
bool Lumas(IDirect3DSurface9* sys, int n, Cell* cells) {
    static_assert(kW == darkenlogic::kTilesW && kH == darkenlogic::kTilesH);
    D3DLOCKED_RECT r;
    if (FAILED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) return false;
    for (int c = 0; c < n; ++c) {
        auto& smp = cells[c].sample;
        double sum = 0;
        for (UINT y = 0; y < kH; ++y) {
            auto row = static_cast<const uint8_t*>(r.pBits) + y * r.Pitch + c * kW * 4;
            for (UINT x = 0; x < kW; ++x) {
                double v = 0.0722 * row[x * 4] + 0.7152 * row[x * 4 + 1] + 0.2126 * row[x * 4 + 2];
                smp.tiles[y * kW + x] = static_cast<float>(v);
                sum += v;
            }
        }
        smp.luma = sum / (kW * kH);
        smp.hasTiles = true;
        darkenlogic::SetShade(smp);
    }
    sys->UnlockRect();
    return true;
}

std::string BoxesText(const fixes::envvolume::Box* b, int n) {
    if (!n) return "none";
    std::string s;
    for (int i = 0; i < n; ++i)
        s += std::format("{}{:.0f},{:.0f},{:.0f} (size {:.0f}x{:.0f}x{:.0f})", i ? "; " : "", b[i].centre[0],
                         b[i].centre[1], b[i].centre[2], b[i].size[0], b[i].size[1], b[i].size[2]);
    return s;
}
bool SameBoxes(const fixes::envvolume::Box* a, int an, const fixes::envvolume::Box* b, int bn) {
    if (an != bn) return false;
    for (int i = 0; i < an; ++i)
        if (a[i].centre[0] != b[i].centre[0] || a[i].centre[1] != b[i].centre[1] || a[i].centre[2] != b[i].centre[2])
            return false;
    return true;
}

void Report(const darkenlogic::Event& e, const Meta& after, const Meta* before) {
    auto w = fixes::devtools::WhereNow();
    std::string death = "unknown";
    if (w.ok) {
        auto spot = wherelogic::Locate(w.world, w.pos);
        death = wherelogic::LogLine(w, spot).substr(7);  // without "Where: "
    }
    const auto& a = e.after;
    std::string boxes = BoxesText(after.boxes, after.boxN);
    if (before && !SameBoxes(before->boxes, before->boxN, after.boxes, after.boxN))
        boxes += "; the frame before: " + BoxesText(before->boxes, before->boxN);
    const auto& b = e.before;
    double frames = a.frame > b.frame ? static_cast<double>(a.frame - b.frame) : 1.0;
    std::string tiles = e.tiles.ok ? std::format("{:.0f}% of {} {}tiles {} by {:.0f}%+ (old picture shifted {},{})",
                                                 e.tiles.share * 100, e.tiles.compared,
                                                 e.kind == darkenlogic::kShaded ? "shaded " : "",
                                                 e.dir < 0 ? "darker" : "brighter", (1.0 - e.tileStep) * 100,
                                                 e.tiles.dx, e.tiles.dy)
                                   : std::string("tiles not compared");
    std::string what;
    if (e.kind == darkenlogic::kStuck)
        what = std::format(" stayed dark: {:.1f} against the area's running level {:.1f} (x{:.2f}) for {} samples since "
                           "it went {:.1f} -> {:.1f} in {} frame{}", a.luma, e.level, a.luma / e.level, e.heldSamples,
                           b.luma, a.luma, a.frame - b.frame, a.frame - b.frame == 1 ? "" : "s");
    else if (e.kind == darkenlogic::kShaded)
        what = std::format("'s shaded half went {} {:.1f} -> {:.1f} (x{:.2f}) in {} frame{} and held {} frames (whole "
                           "picture {:.1f} -> {:.1f}{})", e.dir < 0 ? "darker" : "brighter", b.shade, a.shade,
                           a.shade / b.shade, a.frame - b.frame, a.frame - b.frame == 1 ? "" : "s", e.heldSamples,
                           b.luma, a.luma, e.wide ? ", the smaller step: most shaded tiles together" : "");
    else
        what = std::format(" went {} {:.1f} -> {:.1f} (x{:.2f}) in {} frame{}{} and held {} frames",
                           e.dir < 0 ? "darker" : "brighter", b.luma, a.luma, a.luma / b.luma, a.frame - b.frame, a.frame - b.frame == 1 ? "" : "s",
                           e.kind == darkenlogic::kTurning ? " while the camera turned" : "", e.heldSamples);
    std::string line = std::format(
        "Darkening: the picture{}, camera moved {:.0f} units / turned {:.1f} deg (yaw {:.1f} pitch {:.1f} per frame); "
        "{}; camera at {:.0f},{:.0f},{:.0f} yaw {:.0f} pitch {:.0f}; Death: {}; camera inside ambient volume(s): {}; "
        "ambient volume fix {} (changed {} draw(s) in that frame); {:.0f} fps",
        what, darkenlogic::Moved(a, b), darkenlogic::Turned(a, b), darkenlogic::TurnedYaw(a, b) / frames,
        darkenlogic::TurnedPitch(a, b) / frames, tiles, a.cam[0], a.cam[1], a.cam[2], a.yaw, a.pitch, death, boxes,
        fixes::envvolume::Enabled() ? "on" : "off", after.engaged, after.fps);
    logger::Info("{}", line);
    framecap::OnDarkening(e.dir, g_frame - e.before.frame, line);  // test sessions: auto frame capture, if armed
    std::lock_guard lock(g_mutex);
    g_events.push_back(line.substr(11));  // without "Darkening: "
    while (g_events.size() > kKeepEvents) g_events.pop_front();
}

// Reads the oldest finished batches, in order, and feeds their frames to the detector.
void Collect() {
    for (int k = 0; k < kSlots; ++k) {
        // Oldest first: g_next is the slot being filled, the one after it was queued longest ago.
        Slot& s = g_slots[(g_next + 1 + k) % kSlots];
        if (!s.pending) continue;
        HRESULT hr = s.query->GetData(nullptr, 0, 0);
        if (hr == S_FALSE) {
            if (++s.waited <= kMaxWaitFrames) return;  // later copies aren't done either (the GPU runs in order)
            s.pending = false;  // dropped, never waited for
            s.n = 0;
            ++g_dropped;
            g_det.Reset();
            continue;
        }
        s.pending = false;
        bool ok = SUCCEEDED(hr) && Lumas(s.sys, s.n, s.cells);
        int n = s.n;
        s.n = 0;
        if (!ok) {
            g_det.Reset();
            continue;
        }
        double now = Ms(Qpc()) / 1000.0;
        for (int c = 0; c < n; ++c) {
            Cell& cell = s.cells[c];
            ++g_read;
            darkenlogic::Event ev;
            bool logged = g_det.Add(cell.sample, now, ev);
            if (g_det.pending && g_det.cand.after.frame == cell.sample.frame) {  // a step began at this frame
                g_metaStep.From(cell);
                g_metaStepBeforeOk = false;
                for (auto& m : g_metaPrev)
                    if (m.frame == g_det.cand.before.frame) g_metaStepBefore = m, g_metaStepBeforeOk = true;
            }
            if (logged) {
                Meta now1;
                bool step = ev.after.frame == g_metaStep.frame;  // a step (a dark state: this frame)
                if (!step) now1.From(cell);
                Report(ev, step ? g_metaStep : now1, step && g_metaStepBeforeOk ? &g_metaStepBefore : nullptr);
            }
            g_metaPrev[1] = g_metaPrev[0];
            g_metaPrev[0].From(cell);
        }
    }
}

bool Eligible(darkenlogic::Sample& s) {
    if (!fixes::gamestate::InGameplay() || fixes::framelimiter::Loading() || fixes::framelimiter::Paused() ||
        fixes::framelimiter::Frozen() || ::menu::IsOpen() || ::menu::photomode::Active())
        return false;
    return fixes::camera::RenderedCamera(s.cam, s.yaw, s.pitch);
}

void OnPresent(IDirect3DDevice9* dev) {
    int64_t t0 = Qpc();
    ++g_frame;
    if (g_lastPresent) {
        double ms = Ms(t0 - g_lastPresent);
        if (ms > 0 && ms < 1000) g_fps = g_fps > 0 ? g_fps + (1000.0 / ms - g_fps) * 0.1 : 1000.0 / ms;
    }
    g_lastPresent = t0;
    fixes::envvolume::Box boxes[fixes::envvolume::kMaxFrameBoxes];
    unsigned engaged = 0;
    int boxN = fixes::envvolume::TakeFrameBoxes(boxes, fixes::envvolume::kMaxFrameBoxes, engaged);
    if (g_failed) return;
    if (dev != g_dev) {
        Release();
        IDirect3DSurface9* bb = nullptr;
        D3DSURFACE_DESC d{};
        if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
        bb->GetDesc(&d);
        bb->Release();
        if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
            g_failed = true;
            logger::Info("Darkening: back buffer format {} not read: no darkening check", static_cast<int>(d.Format));
            return;
        }
        if (!Create(dev, d.Format)) {
            Release();
            g_failed = true;
            logger::Info("Darkening: no small render target / event query: no darkening check");
            return;
        }
        logger::Info("Darkening: check on (the picture's brightness every frame, {}x{} copies read back {} at a time "
                     "without waiting)", kW, kH, kBatch);
    }
    Collect();
    Slot& s = g_slots[g_next];
    if (s.pending) {
        ++g_skipped;  // every batch still in flight: this frame is left out
        g_det.Reset();
    } else {
        Cell& cell = s.cells[s.n];
        cell.sample = darkenlogic::Sample{};
        cell.sample.frame = g_frame;
        cell.sample.eligible = Eligible(cell.sample);
        IDirect3DSurface9* bb = nullptr;
        bool ok = false;
        if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) {
            RECT dst{static_cast<LONG>(s.n * kW), 0, static_cast<LONG>((s.n + 1) * kW), static_cast<LONG>(kH)};
            perf::GpuScope gpu(dev, perf::kGpuLuma);
            ok = SUCCEEDED(dev->StretchRect(bb, nullptr, s.rt, &dst, D3DTEXF_LINEAR));
            if (ok && s.n + 1 == kBatch) ok = SUCCEEDED(dev->GetRenderTargetData(s.rt, s.sys));
            bb->Release();
        }
        if (ok) {
            cell.boxN = boxN;
            for (int i = 0; i < boxN; ++i) cell.boxes[i] = boxes[i];
            cell.engaged = engaged;
            cell.fps = g_fps;
            if (++s.n == kBatch) {
                s.query->Issue(D3DISSUE_END);
                s.pending = true;
                s.waited = 0;
                g_next = (g_next + 1) % kSlots;
            }
            g_copyFails = 0;
        } else {
            s.n = 0;  // the batch so far is dropped with this frame
            g_det.Reset();
            if (++g_copyFails >= 30) {
                g_failed = true;
                Release();
                logger::Info("Darkening: the back buffer can't be copied (multisampled?): no darkening check");
                return;
            }
        }
    }
    std::lock_guard lock(g_mutex);
    g_costTicks += Qpc() - t0;
    ++g_costFrames;
}
}  // namespace

void Install() {
    QueryPerformanceFrequency(&g_freq);
    d3d9hook::AddListener(OnPresent, OnBeforeReset);
}

std::vector<std::string> RecentEvents() {
    std::lock_guard lock(g_mutex);
    return {g_events.begin(), g_events.end()};
}

std::string MinuteText() {
    std::lock_guard lock(g_mutex);
    std::string s = g_costFrames ? std::format("darkening check {:.4f} ms CPU per frame ({} read, {} dropped, {} skipped)",
                                               Ms(g_costTicks) / g_costFrames, g_read, g_dropped, g_skipped)
                                 : std::string("darkening check idle");
    g_costTicks = 0;
    g_costFrames = g_read = g_dropped = g_skipped = 0;
    return s;
}
}  // namespace diag::darken
