// CPU use per thread (see cputest.h).

#include "cputest.h"

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

#include "diag/perf.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/loadtimes.h"
#include "log.h"
#include "pacelogic.h"

namespace cputest {
namespace {
namespace fl = fixes::framelimiter;

double g_delay = 5, g_win = 10, g_phaseSecs = 70, g_total = 900;
int g_pauseAb = 0;  // flip the pause menu cap switch every this many windows after the phases (0 = never)
bool g_calls = true;  // loadtimes times the game's Sleep / wait calls outside loads too (for the call site list)
int g_callsAb = 0;    // flip that every this many windows (its cost: A/B in one launch)
std::vector<std::pair<std::string, pacelogic::Phase>> g_phases;

// ---- game thread -> probe thread: screens seen in the window
SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<std::string> g_labels;  // distinct, this window
std::atomic<bool> g_gameplaySeen{false};

void OnTick() {
    if (fl::Frame() % 20) return;
    namespace gs = fixes::gamestate;
    std::string label = fl::Loading() ? "loading" : fl::Paused() ? "paused" : "gameplay";
    if (!gs::InGameplay()) {
        const char* why = gs::Reason();
        const char* win = gs::ActiveWindowName();
        if (why && *why) label += std::format(" ({})", why);
        if (win && *win && (!why || !std::strstr(why, win))) label += std::format(" [{}]", win);
    } else {
        g_gameplaySeen = true;
    }
    AcquireSRWLockExclusive(&g_lock);
    if (g_labels.size() < 6 && std::find(g_labels.begin(), g_labels.end(), label) == g_labels.end())
        g_labels.push_back(label);
    ReleaseSRWLockExclusive(&g_lock);
}

std::vector<std::string> TakeLabels() {
    AcquireSRWLockExclusive(&g_lock);
    std::vector<std::string> r;
    r.swap(g_labels);
    ReleaseSRWLockExclusive(&g_lock);
    return r;
}

// ---- threads
using NtQSI = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
using NtQIT = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
using GetDesc = HRESULT(WINAPI*)(HANDLE, PWSTR*);
NtQSI g_ntQsi = nullptr;
NtQIT g_ntQit = nullptr;
GetDesc g_getDesc = nullptr;

// SYSTEM_PROCESS_INFORMATION (x64): threads follow at +0x100, 0x50 bytes each.
constexpr size_t kProcThreads = 0x100, kProcPid = 0x50, kThreadSize = 0x50;
struct SysThread {  // SYSTEM_THREAD_INFORMATION
    LARGE_INTEGER kernel, user, create;
    ULONG waitTime;
    PVOID start;
    HANDLE pid, tid;
    LONG priority, basePriority;
    ULONG switches, state, waitReason;
};
static_assert(sizeof(SysThread) == kThreadSize);

struct Thread {
    HANDLE h = nullptr;
    uint64_t cycles = 0;
    int64_t user = 0, kernel = 0;
    ULONG switches = 0;
    std::string ident;  // start address and name
    bool live = false;
    // this window
    uint64_t dCycles = 0;
    int64_t dUser = 0, dKernel = 0;
    ULONG dSwitches = 0, state = 0, waitReason = 0;
    LONG priority = 0;
};
std::map<DWORD, Thread> g_threads;
std::vector<char> g_buf(1 << 20);
HMODULE g_self = nullptr;

std::string Where(uintptr_t a) {
    if (!a) return "?";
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
    uintptr_t off = a - reinterpret_cast<uintptr_t>(m);
    if (m == GetModuleHandleW(nullptr)) return std::format("{} {:#x}", name, 0x140000000ull + off);
    return std::format("{}+{:#x}", name, off);
}

std::string Ident(HANDLE h, DWORD tid) {
    uintptr_t start = 0;
    if (g_ntQit) g_ntQit(h, 9 /*ThreadQuerySetWin32StartAddress*/, &start, sizeof start, nullptr);
    std::string s = Where(start);
    if (g_getDesc) {
        PWSTR d = nullptr;
        if (SUCCEEDED(g_getDesc(h, &d)) && d) {
            if (*d) {
                s += " \"";
                for (PWSTR p = d; *p; ++p) s += static_cast<char>(*p < 128 ? *p : '?');
                s += '"';
            }
            LocalFree(d);
        }
    }
    (void)tid;
    return s;
}

// Reads every thread of the process; fills the window deltas. False if the system query failed.
bool Sample() {
    if (!g_ntQsi) return false;
    ULONG need = 0;
    LONG st;
    while ((st = g_ntQsi(5 /*SystemProcessInformation*/, g_buf.data(), static_cast<ULONG>(g_buf.size()), &need)) ==
           static_cast<LONG>(0xC0000004))  // STATUS_INFO_LENGTH_MISMATCH
        g_buf.resize(std::max<size_t>(need + 65536, g_buf.size() * 2));
    if (st < 0) return false;
    const char* p = g_buf.data();
    const auto pid = static_cast<uintptr_t>(GetCurrentProcessId());
    for (;;) {
        ULONG next = *reinterpret_cast<const ULONG*>(p);
        if (*reinterpret_cast<const uintptr_t*>(p + kProcPid) == pid) break;
        if (!next) return false;
        p += next;
    }
    ULONG n = *reinterpret_cast<const ULONG*>(p + 4);
    for (auto& [id, t] : g_threads) t.live = false;
    for (ULONG i = 0; i < n; ++i) {
        const auto& s = *reinterpret_cast<const SysThread*>(p + kProcThreads + i * kThreadSize);
        DWORD tid = static_cast<DWORD>(reinterpret_cast<uintptr_t>(s.tid));
        auto [it, fresh] = g_threads.try_emplace(tid);
        Thread& t = it->second;
        if (fresh) {
            t.h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION | THREAD_QUERY_INFORMATION, FALSE, tid);
            if (!t.h) t.h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
            t.ident = t.h ? Ident(t.h, tid) : "?";
        }
        ULONG64 c = 0;
        if (t.h) QueryThreadCycleTime(t.h, &c);
        t.dCycles = fresh ? 0 : c - t.cycles;
        t.dUser = fresh ? 0 : s.user.QuadPart - t.user;
        t.dKernel = fresh ? 0 : s.kernel.QuadPart - t.kernel;
        t.dSwitches = fresh ? 0 : s.switches - t.switches;
        t.cycles = c, t.user = s.user.QuadPart, t.kernel = s.kernel.QuadPart, t.switches = s.switches;
        t.state = s.state, t.waitReason = s.waitReason, t.priority = s.priority;
        t.live = true;
    }
    for (auto it = g_threads.begin(); it != g_threads.end();) {
        if (!it->second.live) {
            if (it->second.h) CloseHandle(it->second.h);
            it = g_threads.erase(it);
        } else {
            ++it;
        }
    }
    return true;
}

std::string Role(DWORD tid, const Thread& t) {
    unsigned long game = 0, render = 0, present = 0;
    diag::perf::ThreadIds(game, render, present);
    if (tid == game) return "game thread";
    if (tid == render) return present == render ? "render+Present thread" : "render thread";
    if (tid == present) return "Present thread";
    if (tid == GetCurrentThreadId()) return "CpuTest";
    if (_strnicmp(t.ident.c_str(), "dinput8.dll+", 12) == 0 && g_self) {
        // the proxy (DS2Fix) or the system's dinput8.dll: only the one at our own base is DS2Fix
        uintptr_t start = 0;
        if (g_ntQit && t.h) g_ntQit(t.h, 9, &start, sizeof start, nullptr);
        HMODULE m = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(start), &m);
        if (m == g_self) return "DS2Fix";
    }
    return "";
}

const char* StateName(ULONG s) {
    switch (s) {
        case 2: return "running";
        case 1: return "ready";
        case 5: return "waiting";
        case 3: return "standby";
        default: return "other";
    }
}

// TSC rate (thread cycle times count at it), calibrated against QPC since the probe started.
int64_t g_qpc0 = 0;
uint64_t g_tsc0 = 0;
double CyclesPerMs() {
    LARGE_INTEGER f, n;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&n);
    double ms = (n.QuadPart - g_qpc0) * 1000.0 / static_cast<double>(f.QuadPart);
    return ms > 100 ? static_cast<double>(__rdtsc() - g_tsc0) / ms : 0;
}

// The game's Sleep / wait call sites (fixes::loadtimes), deltas per window.
std::map<std::pair<uintptr_t, bool>, std::pair<uint32_t, int64_t>> g_lastSites;
std::string SitesText(double secs) {
    struct D {
        uintptr_t at;
        bool wait, main;
        uint32_t calls;
        int64_t ticks;
    };
    std::vector<D> d;
    for (const auto& c : fixes::loadtimes::CallSites()) {
        auto& last = g_lastSites[{c.at, c.wait}];
        if (c.calls > last.first) d.push_back({c.at, c.wait, c.main, c.calls - last.first, c.qpcTicks - last.second});
        last = {c.calls, c.qpcTicks};
    }
    std::sort(d.begin(), d.end(), [](const D& a, const D& b) { return a.calls > b.calls; });
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    std::string out;
    for (size_t i = 0; i < d.size() && i < 8; ++i)
        out += std::format("{}{} {} {}: {:.0f}/s, {:.1f} us each", i ? "; " : "", d[i].wait ? "wait" : "Sleep",
                           Where(d[i].at), d[i].main ? "(game thread)" : "(other)", d[i].calls / secs,
                           d[i].ticks * 1e6 / static_cast<double>(f.QuadPart) / d[i].calls);
    return out.empty() ? "none" : out;
}

struct PhaseSum {
    uint64_t frames = 0;
    double secs = 0, waitMs = 0, cycles = 0, lateUs = 0, lateMaxUs = 0, sdMs = 0, intervalMs = 0, gameCpu = 0;
    uint64_t longIntervals = 0;
};

std::string PaceText(const fl::PaceStats& p, double secs, double perMs) {
    if (!p.frames) return "limiter: no frames paced";
    return std::format(
        "limiter {}: {} frames = {:.2f} fps, wait {:.2f} ms/frame, CPU in the wait {:.3f} ms/frame, late avg {:.0f} us max "
        "{:.0f} us, interval {:.3f} ms sd {:.3f} ms ({} longer than 1.5 periods)",
        p.timer ? (fl::TestTimerSpin() ? std::format("timer+{}us", fl::TestTimerSpin()) : std::string("timer"))
                : std::string("sleep+spin"),
        p.frames, p.frames / secs, p.waitMs, perMs > 0 ? p.cycles / perMs : 0.0, p.lateUs, p.lateMaxUs, p.intervalMs,
        p.intervalSdMs, p.longIntervals);
}

DWORD WINAPI Run(LPVOID) {
    // Wait for gameplay.
    for (int i = 0; !g_gameplaySeen.load() && i < 600 * 10; ++i) Sleep(100);
    if (!g_gameplaySeen.load()) {
        logger::Write("CpuTest: RESULT SKIP gameplay never came (10 min)");
        return 0;
    }
    Sleep(static_cast<DWORD>(g_delay * 1000));
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    g_qpc0 = q.QuadPart;
    g_tsc0 = __rdtsc();
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    fl::SetPaceStats(true);
    fixes::loadtimes::SetTestTimeCalls(g_calls);
    diag::perf::Totals lastTot = diag::perf::RunningTotals();
    Sample();
    TakeLabels();
    fl::TakePaceStats();
    SitesText(1);
    logger::Info("CpuTest: start: {} threads, {} logical processors, windows of {:g} s, {} limiter phase(s) of {:g} s, "
                 "gameplay cap {:g} fps",
                 g_threads.size(), si.dwNumberOfProcessors, g_win, g_phases.size(), g_phaseSecs, fl::GameplayCap());
    {
        unsigned long g = 0, r = 0, p = 0;
        diag::perf::ThreadIds(g, r, p);
        logger::Info("CpuTest: game thread {}, EndScene thread {}, Present thread {}", g, r, p);
    }
    for (auto& [tid, t] : g_threads) logger::Info("CpuTest: thread {} {} {}", tid, t.ident, Role(tid, t));

    FILETIME c0, e0, k0, u0;
    GetProcessTimes(GetCurrentProcess(), &c0, &e0, &k0, &u0);
    auto ft = [](const FILETIME& t) { return (static_cast<int64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    int64_t lastProc = ft(k0) + ft(u0);

    size_t phase = 0;
    std::vector<PhaseSum> sums(g_phases.size());
    auto startPhase = [&](size_t i) {
        const auto& ph = g_phases[i].second;
        fl::SetTestTimerSpin(ph.spinUs);
        fl::SetTimerWait(ph.method == pacelogic::Method::Timer);
        logger::Info("CpuTest: phase {} ({}) for {:g} s: stand still", i + 1, g_phases[i].first, g_phaseSecs);
    };
    if (!g_phases.empty()) startPhase(0);
    else fl::SetPauseMenuCap(true);
    double phaseT = 0, t = 0;
    int window = 0;
    float lastPos[3]{};
    std::string world;
    bool havePos = fixes::devtools::Where(world, lastPos);
    int64_t lastQ = q.QuadPart;
    while (t < g_total) {
        double moved = 0;
        for (int s = 0; s < static_cast<int>(g_win); ++s) {
            Sleep(1000);
            float pos[3];
            if (fixes::devtools::Where(world, pos)) {
                if (havePos)
                    moved += std::sqrt((pos[0] - lastPos[0]) * (pos[0] - lastPos[0]) +
                                       (pos[1] - lastPos[1]) * (pos[1] - lastPos[1]) +
                                       (pos[2] - lastPos[2]) * (pos[2] - lastPos[2]));
                std::memcpy(lastPos, pos, sizeof pos), havePos = true;
            }
        }
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        double secs = (now.QuadPart - lastQ) / static_cast<double>(f.QuadPart);
        lastQ = now.QuadPart;
        t += secs;
        ++window;
        fl::PaceStats pace = fl::TakePaceStats();
        auto labels = TakeLabels();
        bool ok = Sample();
        double perMs = CyclesPerMs();
        FILETIME c1, e1, k1, u1;
        GetProcessTimes(GetCurrentProcess(), &c1, &e1, &k1, &u1);
        int64_t proc = ft(k1) + ft(u1);
        double procPct = (proc - lastProc) / 1e4 / (secs * 1000) * 100;
        lastProc = proc;
        std::string lab;
        for (auto& l : labels) lab += (lab.empty() ? "" : " | ") + l;
        logger::Info("CpuTest: window {} ({:.1f} s, t={:.0f} s): {}; moved {:.1f}; process CPU {:.1f}% of a core; {}; pause "
                     "menu cap {}",
                     window, secs, t, lab.empty() ? "?" : lab, moved, procPct, PaceText(pace, secs, perMs),
                     fl::PauseMenuCap() ? "on" : "off");
        diag::perf::Totals tot = diag::perf::RunningTotals();
        {
            namespace dp = diag::perf;
            double n = static_cast<double>(tot.frames - lastTot.frames);
            auto per = [&](dp::Cpu c) { return n > 0 ? (tot.ms[c] - lastTot.ms[c]) / n : 0.0; };
            logger::Info("CpuTest:   per frame ({:.0f} frames outside loads, {:.2f} ms avg): game tick {:.2f} ms, Present "
                         "{:.2f}, limiter wait {:.2f}; Sleep / wait timing outside loads {}",
                         n, n > 0 ? (tot.frameMs - lastTot.frameMs) / n : 0.0, per(dp::kGameTick), per(dp::kPresent),
                         per(dp::kLimiterWait), fixes::loadtimes::TestTimeCalls() ? "on" : "off");
        }
        lastTot = tot;
        logger::Info("CpuTest:   Sleep / wait call sites: {}", SitesText(secs));
        if (!ok || perMs <= 0) {
            logger::Info("CpuTest: thread query failed");
            continue;
        }
        std::vector<std::pair<uint64_t, DWORD>> order;
        for (auto& [tid, th] : g_threads) order.push_back({th.dCycles, tid});
        std::sort(order.rbegin(), order.rend());
        double restPct = 0;
        int rest = 0;
        double gameCpuMs = 0;
        unsigned long gameTid = 0, r = 0, p = 0;
        diag::perf::ThreadIds(gameTid, r, p);
        for (auto& [cyc, tid] : order) {
            const Thread& th = g_threads[tid];
            double ms = cyc / perMs, pct = ms / (secs * 1000) * 100;
            if (tid == gameTid) gameCpuMs = ms;
            if (pct < 0.5) {
                restPct += pct, ++rest;
                continue;
            }
            std::string role = Role(tid, th);
            logger::Info("CpuTest:   {:5.1f}% tid {} {}{}{} | user {:.0f} kernel {:.0f} ms/s, {:.0f} switches/s, {} (wait "
                         "reason {}), prio {}",
                         pct, tid, role, role.empty() ? "" : " ", th.ident, th.dUser / 1e4 / secs,
                         th.dKernel / 1e4 / secs, th.dSwitches / secs, StateName(th.state), th.waitReason, th.priority);
        }
        logger::Info("CpuTest:   {:5.1f}% in {} other threads (each under 0.5%)", restPct, rest);
        if (g_callsAb) {
            static int since = 0;
            if (++since >= g_callsAb) {
                since = 0;
                fixes::loadtimes::SetTestTimeCalls(!fixes::loadtimes::TestTimeCalls());
            }
        }
        if (g_pauseAb && phase >= g_phases.size()) {
            static int since = 0;
            if (++since >= g_pauseAb) {
                since = 0;
                fl::SetPauseMenuCap(!fl::PauseMenuCap());
            }
        }
        // Limiter phases.
        if (phase < g_phases.size()) {
            PhaseSum& s = sums[phase];
            double fr = static_cast<double>(pace.frames);
            s.frames += pace.frames;
            s.secs += secs;
            s.waitMs += pace.waitMs * fr;
            s.cycles += pace.cycles * fr;
            s.lateUs += pace.lateUs * fr;
            s.lateMaxUs = std::max(s.lateMaxUs, pace.lateMaxUs);
            s.sdMs += pace.intervalSdMs * fr;
            s.intervalMs += pace.intervalMs * fr;
            s.longIntervals += pace.longIntervals;
            s.gameCpu += gameCpuMs;
            phaseT += secs;
            if (phaseT >= g_phaseSecs - 0.5) {
                phaseT = 0;
                if (++phase < g_phases.size()) {
                    startPhase(phase);
                } else {
                    for (size_t i = 0; i < g_phases.size(); ++i) {
                        const PhaseSum& m = sums[i];
                        double n = m.frames ? static_cast<double>(m.frames) : 1;
                        logger::Info(
                            "CpuTest: phase {} ({}): {:.1f} s, {} frames = {:.2f} fps; wait {:.2f} ms/frame, CPU in the "
                            "wait {:.3f} ms/frame; late avg {:.0f} us max {:.0f} us; interval {:.3f} ms sd {:.3f} ms ({} "
                            "longer than 1.5 periods); game thread CPU {:.2f} ms/frame",
                            i + 1, g_phases[i].first, m.secs, m.frames, m.frames / m.secs, m.waitMs / n,
                            perMs > 0 ? m.cycles / n / perMs : 0.0, m.lateUs / n, m.lateMaxUs, m.intervalMs / n,
                            m.sdMs / n, m.longIntervals, m.gameCpu / n);
                    }
                    fl::SetTestTimerSpin(0);
                    fl::SetTimerWait(true);
                    logger::Info("CpuTest: limiter phases done (timer wait again)");
                }
            }
        }
    }
    fl::SetPaceStats(false);
    fl::SetPauseMenuCap(true);
    fixes::loadtimes::SetTestTimeCalls(false);
    logger::Write("CpuTest: RESULT PASS");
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
    std::wstring flag = gameDir + L"DS2Fix_cputest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[512]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_delay = Opt(buf, "delay=", 5, 0, 1200);
    g_win = std::floor(Opt(buf, "win=", 10, 2, 120));
    g_phaseSecs = Opt(buf, "phase=", 70, 10, 600);
    g_total = Opt(buf, "total=", 900, 30, 7200);
    g_pauseAb = static_cast<int>(Opt(buf, "pauseab=", 0, 0, 100));
    g_calls = Opt(buf, "calls=", 1, 0, 1) != 0;
    g_callsAb = static_cast<int>(Opt(buf, "callsab=", 0, 0, 100));
    std::string list = "sleep,timer";
    if (const char* s = std::strstr(buf, "phases=")) {
        s += 7;
        size_t n = std::strcspn(s, " \t\r\n;");
        list.assign(s, n);
    }
    for (size_t i = 0; i < list.size();) {
        size_t j = list.find(',', i);
        if (j == std::string::npos) j = list.size();
        pacelogic::Phase ph;
        if (pacelogic::ParsePhase(list.data() + i, j - i, ph)) g_phases.push_back({list.substr(i, j - i), ph});
        else if (j > i) logger::Info("CpuTest: phase '{}' unknown, left out", list.substr(i, j - i));
        i = j + 1;
    }
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    g_ntQsi = reinterpret_cast<NtQSI>(GetProcAddress(ntdll, "NtQuerySystemInformation"));
    g_ntQit = reinterpret_cast<NtQIT>(GetProcAddress(ntdll, "NtQueryInformationThread"));
    g_getDesc = reinterpret_cast<GetDesc>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription"));
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&Install), &g_self);
    fl::AddTickListener(&OnTick);
    if (HANDLE h = CreateThread(nullptr, 0, &Run, nullptr, 0, nullptr)) CloseHandle(h);
    logger::Info("CpuTest: probe on (delay {:g} s, windows {:g} s, phases {} x {:g} s, total {:g} s)", g_delay, g_win,
                 list, g_phaseSecs, g_total);
}
}  // namespace cputest
