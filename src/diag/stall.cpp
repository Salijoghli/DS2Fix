// Who the game waited on in a slow frame: see stall.h; the naming is stalllogic.h.

#include "diag/stall.h"

#include "crashlog.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "diag/diag.h"
#include "diag/internal.h"
#include "diag/perf.h"
#include "fixes/borderless.h"
#include "log.h"
#include "stalllogic.h"

namespace diag::stall {
namespace {
using stalllogic::Frame;
using stalllogic::Mod;

LARGE_INTEGER g_freq{};
double g_msPerTick = 0;
int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

// ---- the frame (written by the game thread at every frame start, read by the sampler)
std::atomic<uint64_t> g_seq{0};      // frame number
std::atomic<int64_t> g_start{0};     // its start (QPC), 0 = no frame yet
std::atomic<double> g_usualMs{0};    // smoothed frame time
std::atomic<bool> g_skip{true};      // loading: not sampled
std::atomic<bool> g_closing{false};  // the game is closing (WM_CLOSE / WM_QUIT seen, or DLL detach): never again

// ---- samples of the running frame (sampler -> game thread)
struct Entry {
    uint64_t seq;
    std::string label;
};
std::mutex g_mutex;
std::vector<Entry> g_entries;
std::atomic<int> g_count{0};
stalllogic::Tally g_minute;          // the minute's stalls by what they mostly waited in (under g_mutex)
uint64_t g_minuteSamples = 0;        // samples and the sampler's cost this minute (under g_mutex)
double g_minuteHeldMs = 0, g_minuteWorkMs = 0;

// Game thread only.
double g_ema = 0;
std::string g_lastText;

// ---- modules (sampler thread only)
struct Module {
    uintptr_t base = 0, end = 0;
    std::string name;
    Mod kind = Mod::Other;
};
std::vector<Module> g_mods;  // sorted by base
int64_t g_modsAt = 0;
uintptr_t g_exeBase = 0;
HMODULE g_self = nullptr;

struct Stub {
    uintptr_t at;
    const char* name;
};
std::vector<Stub> g_stubs;

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

bool StartsWithI(const std::wstring& s, const std::wstring& pre) {
    return !pre.empty() && s.size() >= pre.size() && _wcsnicmp(s.c_str(), pre.c_str(), pre.size()) == 0;
}

void LoadModules() {
    g_modsAt = Qpc();
    HMODULE mods[1024];
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return;
    wchar_t win[MAX_PATH]{};
    GetWindowsDirectoryW(win, MAX_PATH);
    std::wstring game = GameDir();
    std::vector<Module> v;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); ++i) {
        wchar_t p[MAX_PATH]{};
        MODULEINFO mi{};
        if (!GetModuleFileNameExW(GetCurrentProcess(), mods[i], p, MAX_PATH)) continue;
        GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof mi);
        std::wstring path = p;
        Module m;
        m.base = reinterpret_cast<uintptr_t>(mi.lpBaseOfDll);
        m.end = m.base + mi.SizeOfImage;
        m.name = Narrow(path.substr(path.find_last_of(L"\\/") + 1));
        m.kind = m.base == g_exeBase                 ? Mod::Exe
                 : mods[i] == g_self                 ? Mod::Ours
                 : StartsWithI(path, win)            ? Mod::System
                 : StartsWithI(path, game)           ? Mod::GameDir
                                                     : Mod::Other;
        v.push_back(std::move(m));
    }
    std::sort(v.begin(), v.end(), [](const Module& a, const Module& b) { return a.base < b.base; });
    g_mods = std::move(v);
}

const Module* FindModule(uintptr_t a, bool reload) {
    auto it = std::upper_bound(g_mods.begin(), g_mods.end(), a, [](uintptr_t x, const Module& m) { return x < m.base; });
    if (it != g_mods.begin() && a < std::prev(it)->end) return &*std::prev(it);
    // A module loaded since the list was made (a driver part loaded late): once a second at most.
    if (reload && (Qpc() - g_modsAt) * g_msPerTick > 1000.0) {
        LoadModules();
        return FindModule(a, false);
    }
    return nullptr;
}

void LoadStubs() {
    static const char* const kNtdll[] = {
        "NtWaitForSingleObject", "NtWaitForMultipleObjects", "NtWaitForMultipleObjects32", "NtWaitForAlertByThreadId",
        "NtWaitForKeyedEvent", "NtDelayExecution", "NtYieldExecution", "NtSignalAndWaitForSingleObject",
        "NtRemoveIoCompletion", "NtRemoveIoCompletionEx", "NtReadFile", "NtWriteFile", "NtCreateFile", "NtOpenFile",
        "NtQueryAttributesFile", "NtQueryFullAttributesFile", "NtQueryInformationFile", "NtQueryDirectoryFile",
        "NtQueryDirectoryFileEx", "NtFlushBuffersFile", "NtSetInformationFile", "NtDeviceIoControlFile",
        "NtFsControlFile", "NtReadFileScatter"};
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
        for (auto n : kNtdll)
            if (auto p = GetProcAddress(nt, n)) g_stubs.push_back({reinterpret_cast<uintptr_t>(p), n});
    if (HMODULE u = GetModuleHandleW(L"win32u.dll"))
        if (auto p = GetProcAddress(u, "NtUserMsgWaitForMultipleObjectsEx"))
            g_stubs.push_back({reinterpret_cast<uintptr_t>(p), "NtUserMsgWaitForMultipleObjectsEx"});
}

const char* StubAt(uintptr_t rip) {
    for (auto& s : g_stubs)
        if (rip >= s.at && rip < s.at + 0x20) return s.name;  // x64 system call stubs are 32 bytes
    return nullptr;
}

// The function holding `a` (its .pdata entry): its start RVA and image base, false without one. Guarded: a module can
// unload between the module list and the lookup (the game closing), and its unwind data with it.
bool LookupGuarded(uintptr_t a, uint32_t& begin, uintptr_t& base) {
    __try {
        DWORD64 b = 0;
        auto* rf = RtlLookupFunctionEntry(a, &b, nullptr);
        if (!rf) return false;
        begin = rf->BeginAddress;
        base = static_cast<uintptr_t>(b);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool LookupFunction(uintptr_t a, uint32_t& begin, uintptr_t& base) {
    crashlog::ExpectedFault expected;  // a module unloading as the game closes: the guard handles it
    return LookupGuarded(a, begin, base);
}

// The start of the function holding `a`, as an RVA of `m`; the address's own RVA without one.
uint32_t FuncRva(uintptr_t a, const Module& m, bool& known) {
    uint32_t begin = 0;
    uintptr_t base = 0;
    known = LookupFunction(a, begin, base);
    if (known && base == m.base) return begin;
    return static_cast<uint32_t>(a - m.base);
}

Frame MakeFrame(uintptr_t a, const Module* m) {
    Frame f;
    if (!m) return f;
    bool known = false;
    f.module = m->name;
    f.kind = m->kind;
    f.func = FuncRva(a, *m, known);
    return f;
}

// The frames of a copied stack: rip, then the return addresses found in it (in a module, inside a function with
// unwind data, right after a call), innermost first.
std::vector<Frame> Frames(const CONTEXT& ctx, const uint64_t* stack, size_t words) {
    std::vector<Frame> out;
    Frame top = MakeFrame(ctx.Rip, FindModule(ctx.Rip, true));
    if (const char* s = StubAt(ctx.Rip)) top.stub = s;
    out.push_back(std::move(top));
    for (size_t i = 0; i < words && out.size() < 16; ++i) {
        uintptr_t v = stack[i];
        if (v < 0x10000) continue;
        const Module* m = FindModule(v, false);
        if (!m) continue;
        uint32_t begin = 0;
        uintptr_t base = 0;
        if (!LookupFunction(v, begin, base) || !AfterCall(v)) continue;
        out.push_back(MakeFrame(v, m));
    }
    return out;
}

// One thread's sample, named. `heldMs`: how long the thread was suspended.
bool Sample(HANDLE th, stalllogic::Named& named, double& heldMs) {
    static uint64_t stack[2048];  // static: nothing allocated while the thread is suspended (sampler thread only)
    CONTEXT ctx{};
    size_t words = 0;
    int64_t t0 = Qpc();
    bool ok = CopyThread(th, ctx, stack, std::size(stack), words);
    heldMs = (Qpc() - t0) * g_msPerTick;
    if (!ok) return false;
    named = stalllogic::Classify(Frames(ctx, stack, words));
    return true;
}

HANDLE RenderThread() {
    static DWORD s_id = 0;
    static HANDLE s_h = nullptr;
    unsigned long game = 0, render = 0, present = 0;
    perf::ThreadIds(game, render, present);
    if (!render) render = present;  // EndScene and Present on one thread: perf only names it the Present thread
    if (!render || render == game) return nullptr;
    if (render != s_id) {
        if (s_h) CloseHandle(s_h);
        s_h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, render);
        s_id = render;
    }
    return s_h;
}

DWORD WINAPI Sampler(LPVOID) {
    // Above the game's threads so the samples land on time while the game keeps every core busy; it sleeps otherwise.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    LoadStubs();
    uint64_t seenSeq = 0;
    int samples = 0;
    for (;;) {
        uint64_t seq = g_seq.load();
        int64_t start = g_start.load();
        // Not while loading, and never once the game window is gone (the game closing: no frame ends while its DLLs
        // unload, 2026-12-11).
        HWND w = reinterpret_cast<HWND>(fixes::borderless::Window());
        if (!start || g_skip.load(std::memory_order_relaxed) || !MainThread() || g_closing.load() ||
            (w && !IsWindow(w))) {
            Sleep(50);
            continue;
        }
        if (seq != seenSeq) seenSeq = seq, samples = 0;
        double trigger = stalllogic::TriggerMs(g_usualMs.load(std::memory_order_relaxed));
        double elapsed = (Qpc() - start) * g_msPerTick;
        if (elapsed < trigger) {
            Sleep(static_cast<DWORD>(std::max(1.0, trigger - elapsed)));
            continue;
        }
        if (samples >= stalllogic::kMaxSamples) {
            Sleep(20);
            continue;
        }
        int64_t w0 = Qpc();
        stalllogic::Named named;
        double held = 0, held2 = 0;
        if (g_seq.load() != seq) continue;
        if (!Sample(MainThread(), named, held)) {
            Sleep(20);  // not readable (the thread changed meanwhile)
            continue;
        }
        if (named.wait) {
            // The main thread waits on another thread: most often the render thread (Present, the driver).
            stalllogic::Named r;
            if (HANDLE rt = RenderThread(); rt && Sample(rt, r, held2)) named.label = "render thread: " + r.label;
        }
        ++samples;
        double work = (Qpc() - w0) * g_msPerTick;
        {
            std::lock_guard lock(g_mutex);
            ++g_minuteSamples;
            g_minuteHeldMs += held + held2;
            g_minuteWorkMs += work;
            if (g_seq.load() == seq) {
                g_entries.push_back({seq, std::move(named.label)});
                g_count.fetch_add(1);
            }
        }
        double next = stalllogic::IntervalMs(samples) - work;
        Sleep(static_cast<DWORD>(std::max(1.0, next)));
    }
}
}  // namespace

void Install() {
    QueryPerformanceFrequency(&g_freq);
    g_msPerTick = 1000.0 / static_cast<double>(g_freq.QuadPart);
    g_exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&Install), &g_self);
    if (HANDLE t = CreateThread(nullptr, 0, Sampler, nullptr, 0, nullptr)) CloseHandle(t);
}

void OnFrameStart(bool loading) {
    if (!g_msPerTick) return;
    int64_t now = Qpc();
    uint64_t seq = g_seq.fetch_add(1);  // the frame that just ended
    int64_t prev = g_start.exchange(now);
    double ms = prev ? (now - prev) * g_msPerTick : 0;
    g_skip.store(loading, std::memory_order_relaxed);
    if (ms > 0 && ms < 100 && !loading) g_ema = g_ema > 0 ? g_ema + (ms - g_ema) * 0.05 : ms;
    g_usualMs.store(g_ema, std::memory_order_relaxed);
    g_lastText.clear();
    if (!g_count.load()) return;
    stalllogic::Tally t;
    {
        std::lock_guard lock(g_mutex);
        for (auto& e : g_entries)
            if (e.seq == seq) t.Add(e.label);
        g_entries.clear();
        g_count.store(0);
        if (t.total && ms >= stalllogic::kStallMs && !loading) g_minute.Add(t.Top());
    }
    if (t.total) g_lastText = std::format("waiting in: {} ({} sample{})", t.Text(), t.total, t.total == 1 ? "" : "s");
}

std::string LastFrameText() { return g_lastText; }
void Stop() { g_closing = true; }

std::string MinuteText() {
    std::lock_guard lock(g_mutex);
    std::string s = g_minute.total ? stalllogic::MinuteText(g_minute) : std::string("stalls: 0");
    if (g_minuteSamples)
        s += std::format(" (sampler: {} samples, {:.2f} ms, main thread held {:.2f} ms)", g_minuteSamples, g_minuteWorkMs,
                         g_minuteHeldMs);
    g_minute = {};
    g_minuteSamples = 0;
    g_minuteHeldMs = g_minuteWorkMs = 0;
    return s;
}
}  // namespace diag::stall
