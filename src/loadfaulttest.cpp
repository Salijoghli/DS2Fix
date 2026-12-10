// The first frames after a loading screen: page faults and stack samples (see loadfaulttest.h).

#include "loadfaulttest.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

#include "diag/perf.h"
#include "fixes/framelimiter.h"
#include "log.h"

namespace loadfaulttest {
namespace {
namespace fl = fixes::framelimiter;

int g_loads = 3, g_frames = 3;
double g_total = 900;
uintptr_t g_exeBase = 0;

struct Region {
    uint32_t faults = 0;
    size_t size = 0;
    DWORD type = 0;
    uintptr_t base = 0;
};
struct Agg {
    uint32_t faults = 0, lowBit = 0, kernelPc = 0;
    std::map<uint64_t, uint32_t> byFunc;    // faulting code: function start (see FuncOf)
    std::map<DWORD, uint32_t> byThread;
    std::map<uintptr_t, Region> byRegion;   // allocation base -> faults
    uint32_t samplesGame = 0, samplesRender = 0;
    std::map<uint64_t, uint32_t> stackGame, stackRender;  // inclusive
    std::vector<std::string> frames;        // diag::perf line per tick after the load
    double ms = 0;
};
SRWLOCK g_lock = SRWLOCK_INIT;
Agg g_agg;
std::atomic<bool> g_rec{false};   // recording (from the last loading tick on)
std::atomic<bool> g_done{false};
HANDLE g_game = nullptr, g_render = nullptr;
DWORD g_gameTid = 0, g_renderTid = 0;
int64_t g_recStart = 0;

uint64_t FuncOf(uint64_t pc) {
    if (pc >= 0xFFFF800000000000ull) return 0xFFFF800000000000ull;  // kernel
    DWORD64 base = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(pc, &base, nullptr);
    uint64_t start = f ? base + f->BeginAddress : pc;
    if (base == g_exeBase) return 0x140000000ull + (start - g_exeBase);
    return (1ull << 63) | start;
}

std::string Where(uintptr_t a) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(a), &m) || !m)
        return std::format("{:#x}", a);
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(m, path, MAX_PATH);
    const wchar_t* base = path;
    for (const wchar_t* p = path; *p; ++p)
        if (*p == L'\\' || *p == L'/') base = p + 1;
    std::string name;
    for (const wchar_t* p = base; *p; ++p) name += static_cast<char>(*p < 128 ? *p : '?');
    return std::format("{}+{:#x}", name, a - reinterpret_cast<uintptr_t>(m));
}

std::string FuncName(uint64_t fn) {
    if (fn == 0xFFFF800000000000ull) return "kernel";
    if (!(fn >> 63)) return std::format("{:#x}", fn);
    return Where(static_cast<uintptr_t>(fn & ~(1ull << 63)));
}

constexpr int kDepth = 48;
int Walk(HANDLE h, uint64_t* pcs) {
    CONTEXT c{};
    c.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(h, &c)) return 0;
    int n = 0;
    for (; n < kDepth && c.Rip; ++n) {
        pcs[n] = c.Rip;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!f) {
            if (c.Rsp & 7) break;
            c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
            c.Rsp += 8;
        } else {
            void* hd = nullptr;
            DWORD64 est = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &hd, &est, nullptr);
        }
    }
    return n;
}

void SampleInto(HANDLE h, uint32_t& samples, std::map<uint64_t, uint32_t>& incl) {
    if (!h) return;
    uint64_t pcs[kDepth];
    if (SuspendThread(h) == static_cast<DWORD>(-1)) return;
    int n = Walk(h, pcs);
    ResumeThread(h);
    if (!n) return;
    ++samples;
    uint64_t seen[kDepth];
    int ns = 0;
    for (int i = 0; i < n; ++i) {
        uint64_t fn = FuncOf(i ? pcs[i] - 1 : pcs[i]);
        bool dup = false;
        for (int j = 0; j < ns; ++j) dup |= seen[j] == fn;
        if (dup) continue;
        seen[ns++] = fn;
        ++incl[fn];
    }
}

// Drains the working set watch (always, so the kernel's buffer never fills with old entries) and, while recording,
// adds the faults and a stack sample of the game and render threads.
DWORD WINAPI Worker(LPVOID) {
    std::vector<PSAPI_WS_WATCH_INFORMATION_EX> buf(1 << 16);
    HANDLE self = GetCurrentProcess();
    while (!g_done.load()) {
        Sleep(1);
        for (;;) {
            DWORD bytes = static_cast<DWORD>(buf.size() * sizeof buf[0]);
            if (!GetWsChangesEx(self, buf.data(), &bytes)) break;  // ERROR_NO_MORE_ITEMS
            size_t n = bytes / sizeof buf[0];
            if (!g_rec.load(std::memory_order_relaxed)) {
                if (n < buf.size()) break;
                continue;
            }
            AcquireSRWLockExclusive(&g_lock);
            for (size_t i = 0; i < n; ++i) {
                const auto& e = buf[i];
                uintptr_t pc = reinterpret_cast<uintptr_t>(e.BasicInfo.FaultingPc);
                uintptr_t va = reinterpret_cast<uintptr_t>(e.BasicInfo.FaultingVa);
                if (!pc && !va) break;  // terminator
                ++g_agg.faults;
                if (va & 1) ++g_agg.lowBit;
                va &= ~static_cast<uintptr_t>(0xFFF);
                if (pc >= 0xFFFF800000000000ull) ++g_agg.kernelPc;
                ++g_agg.byFunc[FuncOf(pc)];
                ++g_agg.byThread[static_cast<DWORD>(e.FaultingThreadId)];
                MEMORY_BASIC_INFORMATION mbi{};
                uintptr_t key = va;
                if (VirtualQuery(reinterpret_cast<void*>(va), &mbi, sizeof mbi)) key = reinterpret_cast<uintptr_t>(mbi.AllocationBase);
                Region& r = g_agg.byRegion[key];
                ++r.faults;
                r.base = key;
                r.type = mbi.Type;
                if (mbi.AllocationBase) {
                    // the allocation's whole size: walk its regions once
                    if (!r.size) {
                        uintptr_t p = key;
                        MEMORY_BASIC_INFORMATION m2{};
                        while (VirtualQuery(reinterpret_cast<void*>(p), &m2, sizeof m2) &&
                               reinterpret_cast<uintptr_t>(m2.AllocationBase) == key && m2.RegionSize) {
                            r.size += m2.RegionSize;
                            p += m2.RegionSize;
                        }
                    }
                }
            }
            ReleaseSRWLockExclusive(&g_lock);
            if (n < buf.size()) break;
        }
        if (g_rec.load(std::memory_order_relaxed)) {
            AcquireSRWLockExclusive(&g_lock);
            SampleInto(g_game, g_agg.samplesGame, g_agg.stackGame);
            SampleInto(g_render, g_agg.samplesRender, g_agg.stackRender);
            ReleaseSRWLockExclusive(&g_lock);
        }
    }
    return 0;
}

template <class M>
std::string Top(const M& m, size_t n, uint32_t total, std::string (*name)(uint64_t)) {
    std::vector<std::pair<uint32_t, uint64_t>> v;
    for (auto& [k, c] : m) v.push_back({c, static_cast<uint64_t>(k)});
    std::sort(v.rbegin(), v.rend());
    std::string s;
    for (size_t i = 0; i < v.size() && i < n; ++i)
        s += std::format("{}{} {} ({:.0f}%)", i ? ", " : "", name(v[i].second), v[i].first,
                         total ? 100.0 * v[i].first / total : 0.0);
    return s;
}
std::string TidName(uint64_t t) {
    DWORD tid = static_cast<DWORD>(t);
    if (tid == g_gameTid) return std::format("game thread {}", tid);
    if (tid == g_renderTid) return std::format("render thread {}", tid);
    return std::format("thread {}", tid);
}

void Report(int load) {
    Agg a;
    AcquireSRWLockExclusive(&g_lock);
    a = std::move(g_agg);
    g_agg = Agg{};
    ReleaseSRWLockExclusive(&g_lock);
    double ms = (diag::perf::Qpc() - g_recStart) * 1000.0 / [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return static_cast<double>(f.QuadPart); }();
    logger::Info("LoadFaultTest: load {}: {} page faults in {:.0f} ms from the last loading frame to {} ticks after it ({} with the "
                 "address's low bit set, {} from kernel code); {} game thread / {} render thread stack samples",
                 load, a.faults, ms, g_frames, a.lowBit, a.kernelPc, a.samplesGame, a.samplesRender);
    for (size_t i = 0; i < a.frames.size(); ++i) logger::Info("LoadFaultTest: load {} tick {}: {}", load, i + 1, a.frames[i]);
    logger::Info("LoadFaultTest: load {} faults by code: {}", load, Top(a.byFunc, 25, a.faults, &FuncName));
    logger::Info("LoadFaultTest: load {} faults by thread: {}", load, Top(a.byThread, 8, a.faults, &TidName));
    std::vector<Region> regs;
    for (auto& [k, r] : a.byRegion) regs.push_back(r);
    std::sort(regs.begin(), regs.end(), [](const Region& x, const Region& y) { return x.faults > y.faults; });
    std::string rs;
    for (size_t i = 0; i < regs.size() && i < 20; ++i) {
        const Region& r = regs[i];
        const char* t = r.type == MEM_IMAGE ? "image" : r.type == MEM_MAPPED ? "mapped" : r.type == MEM_PRIVATE ? "private" : "?";
        rs += std::format("{}{:#x} ({} {:.1f} MB{}) {} pages", i ? ", " : "", r.base, t, r.size / 1048576.0,
                          r.type == MEM_IMAGE ? " " + Where(r.base) : std::string(), r.faults);
    }
    logger::Info("LoadFaultTest: load {} faults by allocation ({} allocations): {}", load, regs.size(), rs);
    logger::Info("LoadFaultTest: load {} game thread stacks (inclusive): {}", load, Top(a.stackGame, 40, a.samplesGame, &FuncName));
    logger::Info("LoadFaultTest: load {} render thread stacks (inclusive): {}", load, Top(a.stackRender, 25, a.samplesRender, &FuncName));
}

int g_loadNo = 0, g_after = -1;
bool g_wasLoading = false;
double g_playTicks = 0;

void OnTick() {
    if (g_done.load()) return;
    bool loading = fl::Loading() || fl::LoadActive();  // save loads / travel: loadtimes' flag, not the screen state
    if (loading) {
        // every loading tick restarts the recording: what is kept starts at the last one
        if (!g_wasLoading) logger::Info("LoadFaultTest: load seen (load {} of {})", g_loadNo + 1, g_loads);
        if (!g_game) {
            unsigned long game = 0, render = 0, present = 0;
            diag::perf::ThreadIds(game, render, present);
            g_gameTid = GetCurrentThreadId();
            g_renderTid = render;
            constexpr DWORD kAccess = THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION;
            g_game = OpenThread(kAccess, FALSE, g_gameTid);
            if (render && render != g_gameTid) g_render = OpenThread(kAccess, FALSE, render);
        }
        AcquireSRWLockExclusive(&g_lock);
        g_agg = Agg{};
        ReleaseSRWLockExclusive(&g_lock);
        g_recStart = diag::perf::Qpc();
        g_rec = true;
        g_after = 0;
        g_wasLoading = true;
        return;
    }
    ++g_playTicks;
    if (g_wasLoading && g_after >= 0) {
        if (g_after > 0) {  // the perf line of the tick that just ended
            AcquireSRWLockExclusive(&g_lock);
            g_agg.frames.push_back(diag::perf::LastFrameText());
            ReleaseSRWLockExclusive(&g_lock);
        }
        if (++g_after > g_frames) {
            g_rec = false;
            g_wasLoading = false;
            g_after = -1;
            Report(++g_loadNo);
            if (g_loadNo >= g_loads) {
                logger::Info("LoadFaultTest: RESULT PASS ({} loads recorded)", g_loadNo);
                g_done = true;
            }
        }
        return;
    }
    if (g_playTicks > g_total * 60 && !g_done.load()) {
        logger::Info("LoadFaultTest: RESULT {} ({} loads recorded in {:g} s of play)", g_loadNo ? "PASS" : "SKIP", g_loadNo, g_total);
        g_done = true;
    }
}

double Opt(const char* buf, const char* key, double def, double lo, double hi) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double v = std::atof(s + std::strlen(key));
    return v >= lo && v <= hi ? v : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_loadfaulttest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_loads = static_cast<int>(Opt(buf, "loads=", 3, 1, 50));
    g_frames = static_cast<int>(Opt(buf, "frames=", 3, 1, 30));
    g_total = Opt(buf, "total=", 900, 30, 7200);
    g_exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!InitializeProcessForWsWatch(GetCurrentProcess())) {
        logger::Info("LoadFaultTest: RESULT SKIP (working set watch not available, error {})", GetLastError());
        return;
    }
    fl::AddTickListener(&OnTick);
    if (HANDLE h = CreateThread(nullptr, 0, &Worker, nullptr, 0, nullptr)) CloseHandle(h);
    logger::Info("LoadFaultTest: probe on ({} loads, {} ticks after each)", g_loads, g_frames);
}
}  // namespace loadfaulttest
