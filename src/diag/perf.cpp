// Frame cost accounting (see perf.h).

#include "diag/perf.h"
#include "diag/recent.h"

#include <windows.h>
#include <d3d9.h>
#include <intrin.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <format>
#include <mutex>
#include <string>

#include "diag/darken.h"
#include "diag/stall.h"
#include "fixes/framelimiter.h"
#include "fixes/shadows.h"
#include "log.h"
#include "perflogic.h"

namespace diag::perf {
namespace {
LARGE_INTEGER g_freq{};
double g_msPerTick = 0;

// ---- CPU
std::atomic<int64_t> g_acc[kCpuCount];  // QPC ticks since the last EndFrame

struct Frame {
    double ms[kCpuCount] = {};
    double gameCpuMs = -1, renderCpuMs = -1, presentCpuMs = -1;
    uint32_t pageFaults = 0;
    perflogic::Slowest slowest;  // DS2Fix listener that took longest
    const char* gameCall = nullptr;  // what the last game work started by DS2Fix was (kGameCall)
};
int64_t g_gameCallTotal = 0;           // game thread: GameCallTicks
const char* g_gameCallWhat = nullptr;  // game thread: this frame's so far
perflogic::Slowest g_slowest;  // this frame's so far (game thread)
std::atomic<DWORD> g_gameTid{0};  // set at EndFrame (start of Game::Tick)
Frame g_last;  // game thread
struct Minute {
    double ms[kCpuCount] = {};
    uint64_t frames = 0;
    double frameMs = 0;  // wall time of the counted frames
};
std::mutex g_minMutex;
Minute g_min;
Totals g_totals;  // since startup (RunningTotals), under g_minMutex

std::atomic<DWORD> g_renderTid{0}, g_presentTid{0};
HANDLE g_renderThread = nullptr, g_presentThread = nullptr;  // game thread (EndFrame)
uint64_t g_gameCycles = 0, g_renderCycles = 0, g_presentCycles = 0;
DWORD g_faults = 0;
int64_t g_lastEnd = 0;
int64_t g_qpc0 = 0;
uint64_t g_tsc0 = 0;

double CyclesPerMs(int64_t nowQpc) {
    // Thread cycle times count at the TSC rate; calibrated against QPC since startup.
    double ms = (nowQpc - g_qpc0) * g_msPerTick;
    return ms > 500 ? static_cast<double>(__rdtsc() - g_tsc0) / ms : 0;
}

// Cycles of `h` since the last call (stored in `last`); -1 if unknown.
double CpuMs(HANDLE h, uint64_t& last, double perMs) {
    ULONG64 c = 0;
    if (!h || !QueryThreadCycleTime(h, &c)) return -1;
    double ms = last && perMs > 0 && c >= last ? (c - last) / perMs : -1;
    last = c;
    return ms;
}

void TrackThread(std::atomic<DWORD>& tid, HANDLE& h, uint64_t& cycles) {
    DWORD id = tid.load(std::memory_order_relaxed);
    if (!id || h) return;
    if (id == GetCurrentThreadId()) return;  // same as the game thread
    h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);
    cycles = 0;
}

// ---- GPU
constexpr int kSlots = 5, kMaxTs = 48, kMaxSpans = kMaxTs / 2;
struct Span {
    int kind, b, e;
};
struct Slot {
    IDirect3DQuery9* disjoint = nullptr;
    IDirect3DQuery9* freq = nullptr;
    IDirect3DQuery9* ts[kMaxTs] = {};
    Span spans[kMaxSpans] = {};
    int nTs = 0, nSpans = 0;
    bool pending = false;  // closed, results not read yet
};
std::mutex g_gpuMutex;
IDirect3DDevice9* g_gpuDev = nullptr;
Slot g_slots[kSlots];
int g_cur = -1;
bool g_gpuReady = false, g_gpuFailed = false, g_gpuLogged = false;
struct Open {
    int slot = -1, ts = -1;
} g_open[kGpuCount];
// Shadow spans: the depth surface's kind (cache) and whether a shadow surface is bound.
struct DsCache {
    IDirect3DSurface9* s;
    bool shadow;
};
DsCache g_dsCache[16];
int g_dsNext = 0;
bool g_inShadow = false;
// Per minute (under g_gpuMutex).
double g_gpuMs[kGpuCount] = {};
uint32_t g_gpuRuns[kGpuCount] = {};  // frames the kind ran in
uint64_t g_gpuFrames = 0, g_gpuDropped = 0;
double g_gpuTotMs[kGpuCount] = {};      // since startup
uint64_t g_gpuTotRuns[kGpuCount] = {};

void ReleaseQueries() {
    for (auto& s : g_slots) {
        if (s.disjoint) s.disjoint->Release();
        if (s.freq) s.freq->Release();
        for (auto& q : s.ts)
            if (q) q->Release();
        s = Slot{};
    }
    for (auto& o : g_open) o = Open{};
    for (auto& c : g_dsCache) c = DsCache{};
    g_inShadow = false;
    g_cur = -1;
    g_gpuReady = false;
    g_gpuDev = nullptr;
}

bool CreateQueries(IDirect3DDevice9* dev) {
    if (FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMP, nullptr)) ||
        FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, nullptr)) ||
        FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, nullptr)))
        return false;
    for (auto& s : g_slots) {
        if (FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, &s.disjoint)) ||
            FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &s.freq)))
            return false;
        for (auto& q : s.ts)
            if (FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &q))) return false;
    }
    return true;
}

// Reads a closed slot without waiting; false if not ready (the frame is dropped).
void Collect(Slot& s) {
    s.pending = false;
    BOOL disjoint = TRUE;
    UINT64 freq = 0;
    if (s.disjoint->GetData(&disjoint, sizeof disjoint, 0) != S_OK || disjoint ||
        s.freq->GetData(&freq, sizeof freq, 0) != S_OK || !freq) {
        ++g_gpuDropped;
        return;
    }
    UINT64 t[kMaxTs];
    for (int i = 0; i < s.nTs; ++i)
        if (s.ts[i]->GetData(&t[i], sizeof t[i], 0) != S_OK) {
            ++g_gpuDropped;
            return;
        }
    double ms[kGpuCount] = {};
    bool ran[kGpuCount] = {};
    for (int i = 0; i < s.nSpans; ++i) {
        const Span& sp = s.spans[i];
        if (sp.e < 0 || t[sp.e] < t[sp.b]) continue;
        ms[sp.kind] += static_cast<double>(t[sp.e] - t[sp.b]) * 1000.0 / static_cast<double>(freq);
        ran[sp.kind] = true;
    }
    ++g_gpuFrames;
    for (int k = 0; k < kGpuCount; ++k)
        if (ran[k]) g_gpuMs[k] += ms[k], ++g_gpuRuns[k], g_gpuTotMs[k] += ms[k], ++g_gpuTotRuns[k];
}

void BeginLocked(Gpu g) {
    if (!g_gpuReady || g_cur < 0 || g_open[g].slot >= 0) return;
    Slot& s = g_slots[g_cur];
    if (s.nTs + 2 > kMaxTs || s.nSpans >= kMaxSpans) return;
    int i = s.nTs++;
    s.ts[i]->Issue(D3DISSUE_END);
    s.spans[s.nSpans++] = {g, i, -1};
    g_open[g] = {g_cur, s.nSpans - 1};
}
void EndLocked(Gpu g) {
    Open o = g_open[g];
    if (o.slot < 0) return;
    g_open[g] = Open{};
    if (!g_gpuReady) return;
    Slot& s = g_slots[o.slot];  // the slot the span began in (the render thread can be past a Present by now)
    if (o.ts >= s.nSpans || s.nTs >= kMaxTs) return;
    int i = s.nTs++;
    s.ts[i]->Issue(D3DISSUE_END);
    s.spans[o.ts].e = i;
}

bool IsShadowSurface(IDirect3DSurface9* surf) {
    if (!surf) return false;
    for (auto& c : g_dsCache)
        if (c.s == surf) return c.shadow;
    D3DSURFACE_DESC d{};
    bool shadow = false;
    if (SUCCEEDED(surf->GetDesc(&d)) && d.Width == d.Height) {
        int size = fixes::shadows::GetTestState().usedSize;
        if (size <= 0) size = 1024;
        for (int k : {size * 2, size, size / 2, size / 4})
            if (static_cast<int>(d.Width) == k) shadow = true;
    }
    g_dsCache[g_dsNext] = {surf, shadow};
    g_dsNext = (g_dsNext + 1) % 16;
    return shadow;
}
}  // namespace

int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

void AddCpu(Cpu c, int64_t ticks) { g_acc[c].fetch_add(ticks, std::memory_order_relaxed); }

namespace {
std::atomic<bool> g_partsOn{false};
SRWLOCK g_partsLock = SRWLOCK_INIT;
struct PartAcc {
    const char* site;
    int line;
    int64_t ticks;
    uint64_t calls;
};
PartAcc g_parts[96];
int g_nParts = 0;
}  // namespace

void SetPartProfile(bool on) { g_partsOn.store(on, std::memory_order_relaxed); }
bool PartProfile() { return g_partsOn.load(std::memory_order_relaxed); }

void NotePart(const char* site, int line, int64_t ticks) {
    if (!g_partsOn.load(std::memory_order_relaxed)) return;
    AcquireSRWLockExclusive(&g_partsLock);
    int i = 0;
    while (i < g_nParts && (g_parts[i].site != site || g_parts[i].line != line)) ++i;
    if (i == g_nParts && g_nParts < static_cast<int>(std::size(g_parts))) g_parts[g_nParts++] = {site, line, 0, 0};
    if (i < g_nParts) g_parts[i].ticks += ticks, ++g_parts[i].calls;
    ReleaseSRWLockExclusive(&g_partsLock);
}

std::vector<PartTime> TakeParts() {
    std::vector<PartTime> out;
    AcquireSRWLockExclusive(&g_partsLock);
    for (int i = 0; i < g_nParts; ++i) {
        PartAcc& a = g_parts[i];
        if (a.calls)
            out.push_back({a.line ? std::format("{}:{}", a.site, a.line) : std::string(a.site), a.ticks * g_msPerTick, a.calls});
        a.ticks = 0, a.calls = 0;
    }
    ReleaseSRWLockExclusive(&g_partsLock);
    std::sort(out.begin(), out.end(), [](const PartTime& x, const PartTime& y) { return x.ms > y.ms; });
    return out;
}

void NoteListener(const char* site, int line, int64_t ticks) {
    if (GetCurrentThreadId() == g_gameTid) g_slowest.Note(site, line, ticks);
    NotePart(site, line, ticks);
}

void AddGameCall(const char* what, int64_t ticks) {
    AddCpu(kGameCall, ticks);
    if (GetCurrentThreadId() != g_gameTid) return;
    AddCpu(kOurTick, -ticks);  // inside the tick listeners' CpuScope, which adds the whole span when it closes
    g_gameCallTotal += ticks;
    g_gameCallWhat = what;
}

int64_t GameCallTicks() { return g_gameCallTotal; }

void GpuBegin(IDirect3DDevice9* dev, Gpu g) {
    if (!dev) return;
    std::lock_guard lock(g_gpuMutex);
    if (dev == g_gpuDev) BeginLocked(g);
}
void GpuEnd(IDirect3DDevice9* dev, Gpu g) {
    if (!dev) return;
    std::lock_guard lock(g_gpuMutex);
    if (dev == g_gpuDev) EndLocked(g);
}

void OnSetDepthStencil(IDirect3DDevice9* dev, IDirect3DSurface9* surface) {
    std::lock_guard lock(g_gpuMutex);
    if (!g_gpuReady || dev != g_gpuDev) return;
    bool shadow = IsShadowSurface(surface);
    if (shadow && !g_inShadow) BeginLocked(kGpuShadows);
    if (!shadow && g_inShadow) EndLocked(kGpuShadows);
    g_inShadow = shadow;
}

void OnEndScene() {
    DWORD id = GetCurrentThreadId();
    if (id == g_presentTid.load(std::memory_order_relaxed)) return;  // DS2Fix's own passes / overlay at Present
    if (g_renderTid.load(std::memory_order_relaxed) != id) g_renderTid.store(id, std::memory_order_relaxed);
}

void OnPresent(IDirect3DDevice9* dev) {
    DWORD id = GetCurrentThreadId();
    if (g_presentTid.load(std::memory_order_relaxed) != id) g_presentTid.store(id, std::memory_order_relaxed);
    std::lock_guard lock(g_gpuMutex);
    if (g_gpuFailed) return;
    if (dev != g_gpuDev) {
        ReleaseQueries();
        g_gpuDev = dev;
        if (!CreateQueries(dev)) {
            ReleaseQueries();
            g_gpuFailed = true;
            logger::Info("Perf: GPU timestamp queries not supported by the driver; no GPU costs in the Perf line");
            return;
        }
        g_gpuReady = true;
        if (!g_gpuLogged) {
            g_gpuLogged = true;
            logger::Info("Perf: GPU timing on (timestamp queries around shadow maps and DS2Fix's own passes)");
        }
    }
    if (!g_gpuReady) return;
    if (g_cur >= 0) {
        Slot& s = g_slots[g_cur];
        s.disjoint->Issue(D3DISSUE_END);
        s.freq->Issue(D3DISSUE_END);
        s.pending = true;
    }
    int next = (g_cur + 1) % kSlots;
    Slot& n = g_slots[next];
    if (n.pending) Collect(n);
    for (auto& o : g_open)
        if (o.slot == next) o = Open{};  // a span left open for kSlots frames: dropped
    n.nTs = n.nSpans = 0;
    n.disjoint->Issue(D3DISSUE_BEGIN);
    g_cur = next;
}

void OnBeforeReset() {
    std::lock_guard lock(g_gpuMutex);
    ReleaseQueries();  // made again at the next Present
}

void EndFrame() {
    int64_t now = Qpc();
    if (!g_freq.QuadPart) {
        QueryPerformanceFrequency(&g_freq);
        g_msPerTick = 1000.0 / static_cast<double>(g_freq.QuadPart);
        g_qpc0 = now;
        g_tsc0 = __rdtsc();
    }
    g_gameTid = GetCurrentThreadId();
    stall::OnFrameStart(fixes::framelimiter::Loading());
    Frame f;
    f.slowest = g_slowest;
    g_slowest = perflogic::Slowest{};
    f.gameCall = g_gameCallWhat;
    g_gameCallWhat = nullptr;
    for (int i = 0; i < kCpuCount; ++i) f.ms[i] = g_acc[i].exchange(0, std::memory_order_relaxed) * g_msPerTick;
    double perMs = CyclesPerMs(now);
    f.gameCpuMs = CpuMs(GetCurrentThread(), g_gameCycles, perMs);
    TrackThread(g_renderTid, g_renderThread, g_renderCycles);
    if (g_presentTid.load(std::memory_order_relaxed) != g_renderTid.load(std::memory_order_relaxed))
        TrackThread(g_presentTid, g_presentThread, g_presentCycles);
    f.renderCpuMs = CpuMs(g_renderThread, g_renderCycles, perMs);
    f.presentCpuMs = CpuMs(g_presentThread, g_presentCycles, perMs);
    PROCESS_MEMORY_COUNTERS pm{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm)) {
        f.pageFaults = g_faults ? pm.PageFaultCount - g_faults : 0;
        g_faults = pm.PageFaultCount;
    }
    double frameMs = g_lastEnd ? (now - g_lastEnd) * g_msPerTick : 0;
    g_lastEnd = now;
    g_last = f;
    if (fixes::framelimiter::Loading() || frameMs <= 0 || frameMs > 1000) return;
    std::lock_guard lock(g_minMutex);
    for (int i = 0; i < kCpuCount; ++i) g_min.ms[i] += f.ms[i], g_totals.ms[i] += f.ms[i];
    ++g_min.frames;
    g_min.frameMs += frameMs;
    ++g_totals.frames;
    g_totals.frameMs += frameMs;
}

Totals RunningTotals() {
    std::lock_guard lock(g_minMutex);
    return g_totals;
}

void ThreadIds(unsigned long& game, unsigned long& render, unsigned long& present) {
    game = g_gameTid.load(std::memory_order_relaxed);
    render = g_renderTid.load(std::memory_order_relaxed);
    present = g_presentTid.load(std::memory_order_relaxed);
}

std::string LastFrameText() {
    const Frame& f = g_last;
    auto cpu = [](double ms) { return ms < 0 ? std::string("?") : std::format("{:.1f}", ms); };
    double ours = f.ms[kOurTick] + f.ms[kOurHud] + f.ms[kOurPresent] + f.ms[kOurRender] + f.ms[kOurSave];
    std::string s = std::format(
        "game tick {:.1f} ms (game thread CPU {}), Present {:.1f}, EndScene {:.1f}, limiter wait {:.1f}, render thread "
        "CPU {}",
        f.ms[kGameTick], cpu(f.gameCpuMs), f.ms[kPresent], f.ms[kEndScene], f.ms[kLimiterWait], cpu(f.renderCpuMs));
    if (f.presentCpuMs >= 0) s += std::format(", Present thread CPU {}", cpu(f.presentCpuMs));
    if (f.ms[kGameCall] >= 0.05)
        s += std::format(", game work started by DS2Fix {:.1f} ({})", f.ms[kGameCall], f.gameCall ? f.gameCall : "?");
    s += std::format("; DS2Fix {:.2f} ms (tick {:.2f}, HUD {:.2f}, Present {:.2f}, render {:.2f}, saves {:.2f}", ours,
                     f.ms[kOurTick], f.ms[kOurHud], f.ms[kOurPresent], f.ms[kOurRender], f.ms[kOurSave]);
    double slowMs = f.slowest.ticks * g_msPerTick;
    if (f.slowest.site && slowMs >= 1.0) s += std::format("; slowest listener {}:{} {:.1f} ms", f.slowest.site, f.slowest.line, slowMs);
    s += std::format("); {} page faults", f.pageFaults);
    return s;
}

void PerfLine() {
    Minute m;
    {
        std::lock_guard lock(g_minMutex);
        m = g_min;
        g_min = Minute{};
    }
    double gpu[kGpuCount] = {};
    uint32_t runs[kGpuCount] = {};
    uint64_t gpuFrames = 0, dropped = 0;
    bool gpuOn = false;
    {
        std::lock_guard lock(g_gpuMutex);
        for (int k = 0; k < kGpuCount; ++k) gpu[k] = g_gpuMs[k], runs[k] = g_gpuRuns[k], g_gpuMs[k] = 0, g_gpuRuns[k] = 0;
        gpuFrames = g_gpuFrames, dropped = g_gpuDropped;
        g_gpuFrames = g_gpuDropped = 0;
        gpuOn = g_gpuReady;
    }
    if (!m.frames) return;  // only loading screens
    double n = static_cast<double>(m.frames);
    auto avg = [&](Cpu c) { return m.ms[c] / n; };
    std::string text = std::format(
        "Perf: per frame, last minute ({} frames, {:.1f} ms avg): DS2Fix CPU {:.3f} ms (tick {:.3f}, HUD {:.3f}, Present "
        "{:.3f}, render {:.3f}, saves {:.3f}); game tick {:.1f} ms, Present {:.1f}, EndScene {:.2f}, limiter wait {:.1f}",
        m.frames, m.frameMs / n, avg(kOurTick) + avg(kOurHud) + avg(kOurPresent) + avg(kOurRender) + avg(kOurSave),
        avg(kOurTick), avg(kOurHud), avg(kOurPresent), avg(kOurRender), avg(kOurSave), avg(kGameTick), avg(kPresent),
        avg(kEndScene), avg(kLimiterWait));
    if (gpuFrames) {
        auto g = [&](Gpu k) {
            return runs[k] ? std::format("{:.2f} ms ({}% of frames)", gpu[k] / runs[k], runs[k] * 100 / gpuFrames)
                           : std::string("not run");
        };
        auto sh = fixes::shadows::GetTestState();
        text += std::format("; GPU ({} frames timed, {} dropped): shadow maps {} (game's {}) {}, AO {}, "
                            "sharpen {}, film grain {}, brightness check {}, SMAA {}, picture adjust {}, view render {}, upscale {}",
                            gpuFrames, dropped, sh.usedSize, sh.gameSize, g(kGpuShadows), g(kGpuAo),
                            g(kGpuSharpen), g(kGpuGrain), g(kGpuLuma), g(kGpuSmaa), g(kGpuGrade), g(kGpuView), g(kGpuUpscale));
    } else {
        text += gpuOn ? "; GPU: no frames timed" : "; GPU: timing off";
    }
    text += "; report " + recent::PerfText();  // the problem report's last-30-s ring (recent.h)
    text += "; " + stall::MinuteText() + "; " + darken::MinuteText();
    logger::Plain("{}", text);
}
void GpuTotal(Gpu g, double& ms, uint64_t& frames) {
    std::lock_guard lock(g_gpuMutex);
    ms = g_gpuTotMs[g];
    frames = g_gpuTotRuns[g];
}
}  // namespace diag::perf
