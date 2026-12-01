// Run-time diagnostics (see diag.h): frame statistics at Present, the hang watchdog, the health line, the module list,
// the patch summary, dump naming and the exit summary.

#include <windows.h>
#include <d3d9.h>
#include <dbghelp.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <format>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "d3d9hook.h"
#include "diag/diag.h"
#include "diag/internal.h"
#include "diag/perf.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace diag {
namespace {
// ---- frame statistics (game thread at Present; read by the watchdog under the mutex)
struct Frames {
    uint64_t frames = 0;        // presents in the period
    double maxMs = 0;           // longest frame in the period (not while loading)
    int spikes = 0;             // frames over kSpikeMs (not while loading)
    double worstFps = 1e9;      // the lowest one-second frame rate in the period (not while loading)
    double secStart = 0;        // current one-second window
    int secFrames = 0;
    bool secLoading = false;    // a loading screen was up in the current second
};
constexpr double kSpikeMs = 50.0;
std::mutex g_framesMutex;
Frames g_frames;
double g_lastPresent = 0;
LARGE_INTEGER g_freq{};
std::atomic<int> g_longFrames{0};  // frames over 1 s logged this run (capped)

// Device state, asked for by the watchdog, read at the next Present.
std::atomic<bool> g_wantDeviceCheck{true};
std::atomic<long> g_deviceState{D3D_OK};
std::atomic<uint32_t> g_textureMemMb{0};
std::atomic<bool> g_adapterLogged{false};

// ---- watchdog
std::atomic<HANDLE> g_mainThread{nullptr};
std::atomic<DWORD> g_mainThreadId{0};
std::atomic<int> g_testStallMs{0};
std::atomic<bool> g_testIgnoreFocus{false};
std::mutex g_infoMutex;
WatchdogInfo g_info;

// ---- modules: a cache of loaded module ranges, so a hang report can name addresses without the loader lock
struct Module {
    std::wstring path;
    uintptr_t base = 0, end = 0;
};
std::mutex g_modMutex;
std::vector<Module> g_modules;
std::set<std::wstring> g_listed;  // non-system modules already logged

// ---- patches
std::mutex g_patchMutex;
std::set<std::string> g_patchFound, g_patchMoved, g_patchMissing;

double NowSec() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) / double(g_freq.QuadPart);
}

const char* State() {
    if (fixes::framelimiter::Loading()) return "loading";
    if (fixes::gamestate::InGameplay()) return "gameplay";
    if (fixes::framelimiter::Paused()) return "paused / in a menu";
    if (fixes::gamestate::InMenu()) return "in a menu";
    return "cutscene, dialogue or title screen";
}

std::string DriverVersion(const LARGE_INTEGER& v) {
    return std::format("{}.{}.{}.{}", HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
}

void LogAdapter(IDirect3DDevice9* dev) {
    IDirect3D9* d3d = nullptr;
    D3DDEVICE_CREATION_PARAMETERS cp{};
    if (FAILED(dev->GetDirect3D(&d3d)) || !d3d) return;
    D3DADAPTER_IDENTIFIER9 id{};
    if (SUCCEEDED(dev->GetCreationParameters(&cp)) && SUCCEEDED(d3d->GetAdapterIdentifier(cp.AdapterOrdinal, 0, &id))) {
        std::string line = std::format(
            "D3D9: adapter {} of {}: {} (vendor {:#06x}, device {:#06x}), driver {} {}, {} MB texture memory available",
            cp.AdapterOrdinal, d3d->GetAdapterCount(), id.Description, id.VendorId, id.DeviceId,
            id.Driver, DriverVersion(id.DriverVersion), dev->GetAvailableTextureMem() >> 20);
        logger::Info("{}", line);
        AddLateInfo(line.substr(6));
    }
    d3d->Release();
}

void OnPresent(IDirect3DDevice9* dev) {
    double now = NowSec();
    if (!g_adapterLogged.exchange(true)) LogAdapter(dev);
    if (g_wantDeviceCheck.exchange(false)) {
        g_deviceState = dev->TestCooperativeLevel();
        g_textureMemMb = dev->GetAvailableTextureMem() >> 20;
    }
    bool loading = fixes::framelimiter::Loading();
    double dtMs = g_lastPresent > 0 ? (now - g_lastPresent) * 1000.0 : 0;
    g_lastPresent = now;
    {
        std::lock_guard lock(g_framesMutex);
        auto& f = g_frames;
        ++f.frames;
        if (!loading && dtMs > 0) {
            f.maxMs = std::max(f.maxMs, dtMs);
            if (dtMs > kSpikeMs) ++f.spikes;
        }
        if (loading) f.secLoading = true;
        if (f.secStart == 0) f.secStart = now;
        ++f.secFrames;
        if (now - f.secStart >= 1.0) {
            if (!f.secLoading) f.worstFps = std::min(f.worstFps, f.secFrames / (now - f.secStart));
            f.secStart = now, f.secFrames = 0, f.secLoading = false;
        }
    }
    // A single very long frame outside loading screens: worth a line of its own (a short freeze).
    if (!loading && dtMs >= 1000 && g_longFrames.fetch_add(1) < 20)
        logger::Plain("Stall: a frame took {:.1f} s ({})", dtMs / 1000, State());
}

void OnTick() {
    if (!g_mainThreadId.load()) {
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE,
                              GetCurrentThreadId());
        g_mainThread = h;
        g_mainThreadId = GetCurrentThreadId();
    }
    if (int ms = g_testStallMs.exchange(0); ms > 0) {
        logger::Info("Diagnostics: test stall of the game thread for {} ms (DS2Fix_diagtest)", ms);
        Sleep(static_cast<DWORD>(ms));
    }
}

// ---- modules
std::wstring WindowsDir() {
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    return w;
}

bool StartsWithI(const std::wstring& s, const std::wstring& pre) {
    return !pre.empty() && s.size() >= pre.size() && _wcsnicmp(s.c_str(), pre.c_str(), pre.size()) == 0;
}

// Overlays, injectors and the like (by file name).
const char* Notable(const std::wstring& path, bool inGameDir) {
    std::wstring n = path.substr(path.find_last_of(L"\\/") + 1);
    for (auto& c : n) c = towlower(c);
    struct K {
        const wchar_t* part;
        const char* what;
    };
    static const K kKnown[] = {
        {L"reshade", "ReShade"},
        {L"rtsshooks", "RivaTuner Statistics Server (MSI Afterburner overlay)"},
        {L"rtss", "RivaTuner Statistics Server"},
        {L"specialk", "Special K"},
        {L"gameoverlayrenderer", "Steam overlay"},
        {L"discordhook", "Discord overlay"},
        {L"discord_overlay", "Discord overlay"},
        {L"nvspcap", "NVIDIA overlay / ShadowPlay"},
        {L"nvcamera", "NVIDIA Ansel / filters"},
        {L"nvgpucomp", "NVIDIA app"},
        {L"overwolf", "Overwolf"},
        {L"graphics-hook", "OBS game capture"},
        {L"medal", "Medal"},
        {L"eosovh", "Epic overlay"},
        {L"igo64", "EA overlay"},
        {L"uplay_overlay", "Ubisoft overlay"},
        {L"msiafterburner", "MSI Afterburner"},
        {L"fraps", "Fraps"},
        {L"bdcam", "Bandicam"},
        {L"action_x64", "Mirillis Action"},
        {L"xsplit", "XSplit"},
        {L"amdxcffx", "AMD overlay"},
        {L"lossless", "Lossless Scaling"},
        {L"dxvk", "DXVK"},
    };
    for (auto& k : kKnown)
        if (n.find(k.part) != std::wstring::npos) return k.what;
    if (inGameDir && (n == L"d3d9.dll" || n == L"dxgi.dll" || n == L"d3d11.dll" || n == L"opengl32.dll" ||
                      n == L"winmm.dll" || n == L"version.dll" || n == L"xinput1_3.dll"))
        return "proxy DLL in the game folder (another mod, ReShade, DXVK, ...)";
    return nullptr;
}

std::vector<Module> Snapshot() {
    std::vector<Module> v;
    HMODULE mods[1024];
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return v;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); ++i) {
        wchar_t p[MAX_PATH]{};
        MODULEINFO mi{};
        if (!GetModuleFileNameExW(GetCurrentProcess(), mods[i], p, MAX_PATH)) continue;
        GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof mi);
        uintptr_t b = reinterpret_cast<uintptr_t>(mi.lpBaseOfDll);
        v.push_back({p, b, b + mi.SizeOfImage});
    }
    return v;
}

// Updates the cache; returns the lines for non-system modules not logged before.
std::vector<std::string> NewModuleLines(bool& anyNotable) {
    auto snap = Snapshot();
    std::wstring win = WindowsDir(), game = GameDir();
    std::vector<std::string> out;
    std::lock_guard lock(g_modMutex);
    g_modules = snap;
    for (auto& m : snap) {
        bool inGame = StartsWithI(m.path, game);
        const char* note = Notable(m.path, inGame);
        bool system = StartsWithI(m.path, win);
        if ((system && !note) || !g_listed.insert(m.path).second) continue;
        if (note) anyNotable = true;
        std::wstring name = m.path.substr(m.path.find_last_of(L"\\/") + 1);
        std::wstring dir = inGame ? L"game folder" : m.path.substr(0, m.path.find_last_of(L"\\/"));
        out.push_back(std::format("{} ({}){}", Utf8(name), Utf8(dir), note ? std::format(" [{}]", note) : ""));
    }
    return out;
}

std::string DescribeCached(uintptr_t a) {
    std::lock_guard lock(g_modMutex);
    for (auto& m : g_modules)
        if (a >= m.base && a < m.end)
            return std::format("{}+{:#x}", Utf8(m.path.substr(m.path.find_last_of(L"\\/") + 1)), a - m.base);
    return std::format("{:#x}", a);
}

// Whether the bytes before `ret` are a call (E8 rel32, FF /2 forms): a return address, not some pointer.
bool AfterCall(uintptr_t ret) {
    uint8_t b[7]{};
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ret - 7), b, 7, nullptr)) return false;
    if (b[2] == 0xE8) return true;                                       // call rel32
    if (b[5] == 0xFF && (b[6] & 0x38) == 0x10) return true;              // call reg / [reg]
    if (b[4] == 0xFF && (b[5] & 0x38) == 0x10) return true;              // call [reg+disp8]
    if (b[1] == 0xFF && (b[2] & 0x38) == 0x10) return true;              // call [rip+disp32] / [reg+disp32]
    if (b[0] == 0xFF && (b[1] & 0x38) == 0x10) return true;              // call [reg+sib+disp32]
    return false;
}

void WriteHangDump() {
    wchar_t path[MAX_PATH];
    if (!NewDumpPath(L"hang", path, MAX_PATH)) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        logger::Warn("Hang dump could not be created ({})", GetLastError());
        return;
    }
    BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                                static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo),
                                nullptr, nullptr, nullptr);
    CloseHandle(f);
    std::wstring name = std::wstring(path).substr(std::wstring(path).find_last_of(L"\\/") + 1);
    if (ok) {
        logger::Plain("Hang dump written: {}", Utf8(name));
        std::lock_guard lock(g_infoMutex);
        g_info.dump = path;
    } else {
        logger::Warn("Hang dump failed ({})", GetLastError());
        DeleteFileW(path);
    }
    PruneDumps(L"hang");
    logger::Commit();
}

void ReportHang(double seconds, bool focusIgnored) {
    static uint64_t stack[2048];  // static: nothing allocated while the main thread is suspended
    SIZE_T got = 0;
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    bool haveCtx = false;
    HANDLE th = g_mainThread.load();
    if (th && SuspendThread(th) != static_cast<DWORD>(-1)) {
        // Between suspend and resume: no heap, no locks (the main thread may hold them).
        haveCtx = GetThreadContext(th, &ctx) != 0;
        if (haveCtx) ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ctx.Rsp), stack, sizeof stack, &got);
        ResumeThread(th);
    }
    int count;
    {
        std::lock_guard lock(g_infoMutex);
        count = ++g_info.hangs;
    }
    if (count > 5) return;  // a game that keeps freezing: the first ones say enough
    logger::Error("HANG: the game has not finished a frame for {:.0f} s ({}{}); main thread {} at {}", seconds, State(),
                  focusIgnored ? ", test" : ", window active", g_mainThreadId.load(),
                  haveCtx ? DescribeCached(ctx.Rip) : std::string("? (thread not readable)"));
    if (std::string where = fixes::devtools::WhereLine(); !where.empty()) logger::Plain("  {}", where);
    if (haveCtx) {
        auto base = memory::ModuleBase();
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
        uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
        std::string exe, other;
        int nExe = 0, nOther = 0;
        for (size_t i = 0; i < got / 8 && (nExe < 16 || nOther < 10); ++i) {
            uintptr_t v = stack[i];
            if (v > base + 0x1000 && v < end) {
                if (nExe < 16) exe += std::format(" +{:#x}", v - base), ++nExe;
            } else if (v > 0x10000 && nOther < 10) {
                std::string d = DescribeCached(v);  // in a module, and right after a call: a return address
                if (d.find('+') != std::string::npos && AfterCall(v)) other += " " + d, ++nOther;
            }
        }
        logger::Plain("  rip={:016x} rsp={:016x} rbp={:016x}", ctx.Rip, ctx.Rsp, ctx.Rbp);
        if (!exe.empty()) logger::Plain("  stack (exe offsets):{}", exe);
        if (!other.empty()) logger::Plain("  stack (other modules, return addresses):{}", other);
        std::lock_guard lock(g_infoMutex);
        g_info.stackLogged = true;
    }
    logger::Commit();
    bool first;
    {
        std::lock_guard lock(g_infoMutex);
        first = g_info.dump.empty();
    }
    if (first) WriteHangDump();
}

void HealthLine() {
    Frames f;
    {
        std::lock_guard lock(g_framesMutex);
        f = g_frames;
        g_frames = Frames{};
        g_frames.secStart = f.secStart, g_frames.secFrames = f.secFrames, g_frames.secLoading = f.secLoading;
    }
    PROCESS_MEMORY_COUNTERS_EX pm{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm), sizeof pm);
    MEMORYSTATUSEX ms{sizeof ms};
    GlobalMemoryStatusEx(&ms);
    auto gb = [](uint64_t b) { return std::format("{:.2f} GB", b / double(1ull << 30)); };
    long dev = g_deviceState.load();
    const char* devText = dev == D3D_OK ? "ok" : dev == D3DERR_DEVICELOST ? "lost" : dev == D3DERR_DEVICENOTRESET ? "needs reset"
                                                                                     : "error";
    std::string fps = f.frames ? std::format("fps {:.1f} avg, {} worst second; longest frame {:.0f} ms, {} over {:.0f} ms",
                                             f.frames / kHealthSeconds,
                                             f.worstFps < 1e8 ? std::format("{:.0f}", f.worstFps) : std::string("-"),
                                             f.maxMs, f.spikes, kSpikeMs)
                               : std::string("no frames");
    logger::Plain("Health: {}; memory {} working set, {} private (peak {}), system RAM {} free; GPU {} MB free, device {}; "
                  "{}, up {}",
                  fps, gb(pm.WorkingSetSize), gb(pm.PrivateUsage), gb(pm.PeakWorkingSetSize), gb(ms.ullAvailPhys),
                  g_textureMemMb.load(), devText, State(), RunTime());
    {
        std::lock_guard lock(g_infoMutex);
        ++g_info.healthLines;
    }
    g_wantDeviceCheck = true;
}

void LogModules(bool first) {
    bool notable = false;
    auto lines = NewModuleLines(notable);
    if (lines.empty()) return;
    std::string head = first ? std::format("Modules: {} non-system modules in the game{}:", lines.size(),
                                           notable ? " (overlays / injectors marked [..])" : "")
                             : "Modules: loaded since the last list:";
    logger::Plain("{}", head);
    std::string line;
    for (auto& l : lines) {
        if (first || notable) AddLateInfo("module " + l);
        if (!line.empty() && line.size() + l.size() > 140) logger::Plain("  {}", line), line.clear();
        line += (line.empty() ? "" : ", ") + l;
    }
    if (!line.empty()) logger::Plain("  {}", line);
}

bool GameWindowActive() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId() && !IsIconic(fg);
}

DWORD WINAPI Watchdog(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);  // must run while the game spins
    uint64_t lastFrame = fixes::framelimiter::Frame();
    double stall = 0, last = NowSec(), nextHealth = last + kHealthSeconds, modulesAt = 0;
    bool inHang = false, modulesListed = false;
    for (;;) {
        Sleep(500);
        double now = NowSec(), dt = now - last;
        last = now;
        uint64_t frame = fixes::framelimiter::Frame();
        if (frame != lastFrame) {
            if (inHang) logger::Plain("Hang over: the game finishes frames again (after {:.0f} s)", stall);
            if (lastFrame == 0 || modulesAt == 0) modulesAt = now + 10;
            inHang = false;
            stall = 0;
            lastFrame = frame;
        } else if (frame > 0) {
            bool ignoreFocus = g_testIgnoreFocus.load();
            if ((ignoreFocus || GameWindowActive()) && !fixes::framelimiter::Loading() && !IsDebuggerPresent())
                stall += dt;
            if (stall >= kHangSeconds && !inHang) {
                inHang = true;
                ReportHang(stall, ignoreFocus);
            }
        }
        if (!modulesListed && modulesAt > 0 && now >= modulesAt) {
            LogModules(true);
            modulesListed = true;
        }
        if (now >= nextHealth) {
            nextHealth = now + kHealthSeconds;
            if (lastFrame > 0 && !inHang) {
                if (modulesListed) LogModules(false);
                HealthLine();
                perf::PerfLine();
                logger::Commit();
            }
        }
    }
}
}  // namespace

void InstallEarly() {
    QueryPerformanceFrequency(&g_freq);
    d3d9hook::AddListener(OnPresent, nullptr);
}

void Install(const std::wstring&) {
    QueryPerformanceFrequency(&g_freq);
    fixes::framelimiter::AddTickListener(OnTick);
    {
        auto snap = Snapshot();  // module ranges for a hang report before the first module list
        std::lock_guard lock(g_modMutex);
        g_modules = std::move(snap);
    }
    PruneDumps(L"crash");
    PruneDumps(L"hang");
    std::string summary = PatchSummary();
    if (GetPatchStats().missing.empty())
        logger::Plain("{}", summary);
    else
        logger::Warn("{}", summary);
    AddLateInfo(summary);
    if (HANDLE t = CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr)) CloseHandle(t);
    logger::Info("Diagnostics: watchdog on (a frame loop stalled for {:.0f} s with the window active is logged), health "
                 "line every {:.0f} s",
                 kHangSeconds, kHealthSeconds);
}

void OnExit() {
    logger::Plain("DS2Fix: the game is closing after {}", RunTime());
    for (auto& l : logger::SummaryLines()) logger::Plain("{}", l);
    logger::Commit();
}

bool NewDumpPath(const wchar_t* kind, wchar_t* out, size_t outChars) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::wstring dir = GameDir();  // set in DllMain; copying it is the only allocation
    int n = swprintf_s(out, outChars, L"%sDS2Fix_%s_%04d-%02d-%02d_%02d-%02d-%02d.dmp", dir.c_str(), kind, t.wYear,
                       t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return n > 0;
}

void PruneDumps(const wchar_t* kind) {
    std::wstring dir = GameDir(), prefix = std::wstring(L"DS2Fix_") + kind + L"_";
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + prefix + L"*.dmp").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do names.push_back(fd.cFileName);
    while (FindNextFileW(h, &fd));
    FindClose(h);
    for (auto& n : diaglogic::PruneOldest(names, prefix, L".dmp", diaglogic::kKeepDumps)) DeleteFileW((dir + n).c_str());
}

void NotePatch(const char* name, bool found, bool moved) {
    std::lock_guard lock(g_patchMutex);
    if (!found) {
        g_patchMissing.insert(name);
        return;
    }
    g_patchFound.insert(name);
    if (moved) g_patchMoved.insert(name);
}

PatchStats GetPatchStats() {
    std::lock_guard lock(g_patchMutex);
    PatchStats s;
    s.found = static_cast<int>(g_patchFound.size());
    s.moved = static_cast<int>(g_patchMoved.size());
    s.missing.assign(g_patchMissing.begin(), g_patchMissing.end());
    return s;
}

std::string PatchSummary() {
    auto s = GetPatchStats();
    std::string names;
    for (auto& n : s.missing) names += (names.empty() ? "" : ", ") + n;
    return std::format("patches: {} found, {} missing{}{} ({} code locations in the table; the others are looked up "
                       "later or only by test probes)",
                       s.found, s.missing.size(), names.empty() ? "" : " (" + names + ")",
                       s.moved ? std::format(", {} at another address than expected", s.moved) : "",
                       patches::kAll.size());
}

WatchdogInfo GetWatchdogInfo() {
    std::lock_guard lock(g_infoMutex);
    return g_info;
}
void SetTestIgnoreFocus(bool on) { g_testIgnoreFocus = on; }
void TestStall(double seconds) { g_testStallMs = static_cast<int>(seconds * 1000); }
}  // namespace diag
