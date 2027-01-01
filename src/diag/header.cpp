// The header block at the top of DS2Fix.log (see diag.h). Runs in DllMain under the loader lock: only calls into
// modules DS2Fix itself imports (kernel32, user32, advapi32), no LoadLibrary, no COM / Direct3D.

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "buildcheck.h"
#include "diag/diag.h"
#include "diag/internal.h"
#include "ds2fix_version.h"
#include "fixes/resolution.h"
#include "fixes/resolution_file.h"
#include "log.h"
#include "memory.h"
#include "settings.h"
#include "versionlogic.h"

namespace diag {
namespace {
std::vector<std::string> g_header;
std::string g_gpuKey;
std::wstring g_gameDir;
std::wstring g_optionsPath;
std::mutex g_lateMutex;
std::vector<std::string> g_late;
ULONGLONG g_startTick = 0;
std::string g_unknownExe;  // warning written after the header

// The Steam exe DS2Fix's patch table was made from (patches.h expected RVAs).

std::wstring RegString(HKEY root, const wchar_t* key, const wchar_t* value) {
    wchar_t buf[512]{};
    DWORD size = sizeof buf;
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, buf, &size) !=
        ERROR_SUCCESS)
        return {};
    return buf;
}
DWORD RegDword(HKEY root, const wchar_t* key, const wchar_t* value) {
    DWORD v = 0, size = sizeof v;
    if (RegGetValueW(root, key, value, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS) return 0;
    return v;
}
uint64_t RegQword(HKEY root, const wchar_t* key, const wchar_t* value) {
    uint64_t v = 0;
    DWORD size = sizeof v;
    if (RegGetValueW(root, key, value, RRF_RT_REG_QWORD | RRF_RT_REG_DWORD | RRF_RT_REG_BINARY, nullptr, &v, &size) !=
        ERROR_SUCCESS)
        return 0;
    return v;
}

bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool AnyMatch(const std::wstring& pattern) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return true;
}

std::string Lower(std::string s) {
    for (auto& c : s) c = diaglogic::LowerA(c);
    return s;
}

std::string Mb(uint64_t bytes) {
    return bytes >= (1ull << 30) ? std::format("{:.1f} GB", bytes / double(1ull << 30))
                                 : std::format("{} MB", bytes >> 20);
}

void Add(const std::string& s) { g_header.push_back(s); }

void GameLines() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    WIN32_FILE_ATTRIBUTE_DATA a{};
    uint64_t size = 0;
    if (GetFileAttributesExW(exe, GetFileExInfoStandard, &a)) size = (uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    auto base = memory::ModuleBase();
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    uint32_t ts = nt->FileHeader.TimeDateStamp;
    std::time_t tt = ts;
    std::tm tm{};
    gmtime_s(&tm, &tt);
    char built[32];
    std::strftime(built, sizeof built, "%Y-%m-%d", &tm);
    buildcheck::SetExe(size, ts);
    auto build = buildcheck::GetBuild();  // DS2Fix_buildtest: publicbeta
    bool known = build == buildcheck::Build::Supported;
    Add(std::format("Game      {}", Utf8(exe)));
    Add(std::format("          {} bytes, PE time stamp {:#x} ({}), {}", size, ts, built,
                    known ? "the Steam build DS2Fix is made for"
                    : build == buildcheck::Build::PublicBeta
                        ? "Steam's publicbeta branch, NOT the build DS2Fix is made for (features off: see Game build)"
                        : "NOT the build DS2Fix is made for (patches may be missing; see the patch summary)"));
    // Store: from the files next to the exe and the folder.
    std::string dir = Lower(Utf8(g_gameDir));
    std::vector<std::string> hints;
    if (Exists(g_gameDir + L"steam_api64.dll")) hints.push_back("steam_api64.dll");
    if (dir.find("\\steamapps\\") != std::string::npos) hints.push_back("steamapps folder");
    bool gog = AnyMatch(g_gameDir + L"goggame-*.info") || Exists(g_gameDir + L"Galaxy64.dll");
    bool epic = dir.find("epic games") != std::string::npos || AnyMatch(g_gameDir + L"EOSSDK-Win64*.dll") ||
                Exists(g_gameDir + L".egstore");
    const char* store = gog ? "GOG" : epic ? "Epic" : !hints.empty() ? "Steam" : "unknown";
    std::string why;
    for (auto& h : hints) why += (why.empty() ? "" : ", ") + h;
    Add(std::format("          store: {}{}", store, why.empty() || gog || epic ? "" : " (" + why + ")"));
    if (!known)
        g_unknownExe = std::format("Game exe is not the build DS2Fix is made for ({} bytes, time stamp {:#x}{})", size, ts,
                                   build == buildcheck::Build::PublicBeta ? ", Steam's publicbeta branch" : "");
}

void WindowsLines() {
    using RtlGetVersion_t = LONG(WINAPI*)(OSVERSIONINFOW*);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    OSVERSIONINFOW v{sizeof v};
    if (auto fn = reinterpret_cast<RtlGetVersion_t>(GetProcAddress(ntdll, "RtlGetVersion"))) fn(&v);
    const wchar_t* key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::string product = Utf8(RegString(HKEY_LOCAL_MACHINE, key, L"ProductName"));
    if (v.dwBuildNumber >= 22000)
        if (auto p = product.find("Windows 10"); p != std::string::npos) product.replace(p, 10, "Windows 11");
    std::string display = Utf8(RegString(HKEY_LOCAL_MACHINE, key, L"DisplayVersion"));
    DWORD ubr = RegDword(HKEY_LOCAL_MACHINE, key, L"UBR");
    std::string wine;
    using WineVersion_t = const char*(__cdecl*)();
    if (auto fn = reinterpret_cast<WineVersion_t>(GetProcAddress(ntdll, "wine_get_version")))
        wine = std::format(", running on Wine / Proton {}", fn());
    Add(std::format("Windows   {}{} ({}.{}.{}.{}){}", product.empty() ? "Windows" : product,
                    display.empty() ? "" : " " + display, v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, ubr,
                    wine));
}

void HardwareLines() {
    int r[4]{};
    char brand[49]{};
    __cpuid(r, 0x80000000);
    if (static_cast<unsigned>(r[0]) >= 0x80000004)
        for (int i = 0; i < 3; ++i) __cpuid(reinterpret_cast<int*>(brand + 16 * i), 0x80000002 + i);
    std::string cpu = brand;
    cpu.erase(0, cpu.find_first_not_of(' '));
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    MEMORYSTATUSEX ms{sizeof ms};
    GlobalMemoryStatusEx(&ms);
    Add(std::format("CPU       {} ({} logical processors)", cpu.empty() ? "unknown" : cpu, si.dwNumberOfProcessors));
    Add(std::format("RAM       {} ({} free at start); page file / commit limit {}", Mb(ms.ullTotalPhys),
                    Mb(ms.ullAvailPhys), Mb(ms.ullTotalPageFile)));

    // GPUs: display adapters, driver version and VRAM from their registry key.
    std::vector<std::wstring> seen;
    std::vector<std::string> gpus;
    DISPLAY_DEVICEW dd{sizeof dd};
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i, dd = {sizeof dd}) {
        std::wstring name = dd.DeviceString;
        if (std::find(seen.begin(), seen.end(), name) != seen.end() || name.empty()) continue;
        seen.push_back(name);
        std::wstring regKey = dd.DeviceKey;  // \Registry\Machine\System\CurrentControlSet\Control\Video\{..}\0000
        constexpr std::wstring_view kPre = L"\\Registry\\Machine\\";
        std::string driver, vram;
        if (regKey.size() > kPre.size() && _wcsnicmp(regKey.c_str(), kPre.data(), kPre.size()) == 0) {
            std::wstring sub = regKey.substr(kPre.size());
            driver = Utf8(RegString(HKEY_LOCAL_MACHINE, sub.c_str(), L"DriverVersion"));
            std::string date = Utf8(RegString(HKEY_LOCAL_MACHINE, sub.c_str(), L"DriverDate"));
            if (!date.empty()) driver += " (" + date + ")";
            if (uint64_t mem = RegQword(HKEY_LOCAL_MACHINE, sub.c_str(), L"HardwareInformation.qwMemorySize"))
                vram = Mb(mem);
            else if (uint64_t mem32 = RegDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"HardwareInformation.MemorySize"))
                vram = Mb(mem32);
        }
        gpus.push_back(Utf8(name) + " " + driver);
        Add(std::format("GPU       {}{}, driver {}{}", Utf8(name),
                        (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) ? " (primary)" : "",
                        driver.empty() ? "unknown" : driver, vram.empty() ? "" : ", VRAM " + vram));
    }

    std::sort(gpus.begin(), gpus.end());
    for (auto& g : gpus) g_gpuKey += g + ";";

    // Monitors: mode, refresh rate, scaling.
    using DpiFor_t = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static DpiFor_t dpiFor = nullptr;
    if (HMODULE shcore = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) dpiFor = reinterpret_cast<DpiFor_t>(GetProcAddress(shcore, "GetDpiForMonitor"));
    DWORD sysDpi = RegDword(HKEY_CURRENT_USER, L"Control Panel\\Desktop\\WindowMetrics", L"AppliedDPI");
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR m, HDC, LPRECT, LPARAM) -> BOOL {
            MONITORINFOEXW mi{};
            mi.cbSize = sizeof mi;
            if (!GetMonitorInfoW(m, &mi)) return TRUE;
            DEVMODEW dm{};
            dm.dmSize = sizeof dm;
            EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm);
            UINT dpiX = 96, dpiY = 96;
            if (!dpiFor || FAILED(dpiFor(m, 0, &dpiX, &dpiY))) dpiX = 96;
            const int scale = static_cast<int>(dpiX * 100 / 96);
            DISPLAY_DEVICEW md{sizeof md};
            std::wstring monName = EnumDisplayDevicesW(mi.szDevice, 0, &md, 0) ? md.DeviceString : L"";
            Add(std::format("Monitor   {}{}: {}x{} at {} Hz, {} bpp, position ({}, {}){}{}", Utf8(mi.szDevice),
                            (mi.dwFlags & MONITORINFOF_PRIMARY) ? " (primary)" : "", dm.dmPelsWidth, dm.dmPelsHeight,
                            dm.dmDisplayFrequency, dm.dmBitsPerPel, mi.rcMonitor.left, mi.rcMonitor.top,
                            scale != 100 ? std::format(", scaling {}%", scale) : "",
                            monName.empty() ? "" : ", " + Utf8(monName)));
            return TRUE;
        },
        0);
    if (sysDpi) Add(std::format("Scaling   Windows display scaling {}% (system DPI {})", sysDpi * 100 / 96, sysDpi));
}

void OptionsLines() {
    g_optionsPath = fixes::resolution::OptionsFile(g_gameDir);
    if (g_optionsPath.empty()) {
        Add("Options   no options.dopt found (first start?)");
        return;
    }
    std::vector<uint8_t> d;
    HANDLE f = CreateFileW(g_optionsPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        d.resize(4096);
        DWORD got = 0;
        if (!ReadFile(f, d.data(), static_cast<DWORD>(d.size()), &got, nullptr)) got = 0;
        d.resize(got);
        CloseHandle(f);
    }
    auto r = fixes::resolution::ParseOptions(d.data(), d.size());
    Add(std::format("Options   {}", Utf8(g_optionsPath)));
    if (!r.ok) {
        Add(std::format("          not understood ({} bytes)", d.size()));
        return;
    }
    std::string raw;
    for (size_t i = 9; i < 0x21 && i < d.size(); ++i) raw += std::format("{:02x}", d[i]);
    Add(std::format("          video resolution {}x{}, fullscreen {}, file version {}; option bytes 09-20: {}",
                    r.width, r.height, r.fullscreen ? "on" : "off", r.version, raw));
}

void SettingsLines() {
    std::wstring ini = g_gameDir + L"DS2Fix.ini";
    if (!Exists(ini)) {
        Add("Settings  DS2Fix.ini not found: every setting at its default");
        return;
    }
    std::vector<std::string> changed;
    for (auto& s : settings::All()) {
        if (s.kind == settings::Kind::Action) continue;
        auto v = settings::Read(s), def = settings::Default(s);
        if (settings::Format(s, v) == settings::Format(s, def) && v.text == def.text) continue;
        changed.push_back(std::format("[{}] {} = {}", settings::Narrow(s.section), settings::Narrow(s.key),
                                      settings::Format(s, v)));
    }
    if (changed.empty()) {
        Add("Settings  all at their defaults");
        return;
    }
    Add(std::format("Settings  {} changed from the default:", changed.size()));
    std::string line;
    for (auto& c : changed) {
        if (!line.empty() && line.size() + c.size() > 100) Add("          " + line), line.clear();
        line += (line.empty() ? "" : ", ") + c;
    }
    if (!line.empty()) Add("          " + line);
}
// No C++ objects here: __try needs a function without unwinding.
bool Guarded(void (*fn)()) {
    __try {
        fn();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

diaglogic::DateTime Now() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond};
}

std::string RunTime() {
    ULONGLONG s = (GetTickCount64() - g_startTick) / 1000;
    if (s >= 3600) return std::format("{} h {:02} min", s / 3600, s / 60 % 60);
    return std::format("{} min {:02} s", s / 60, s % 60);
}

void AddLateInfo(const std::string& line) {
    std::lock_guard lock(g_lateMutex);
    g_late.push_back(line);
}
std::vector<std::string> LateInfo() {
    std::lock_guard lock(g_lateMutex);
    return g_late;
}

std::wstring GameDir() { return g_gameDir; }
std::wstring OptionsFilePath() { return g_optionsPath; }
std::vector<std::string> HeaderLines() { return g_header; }
const std::string& GpuKey() { return g_gpuKey; }
const std::string& DisplayVersion() {
    static const std::string v = versionlogic::Display(DS2FIX_VERSION, DS2FIX_NEWEST_TAG);
    return v;
}

void WriteHeader(const std::wstring& gameDir) {
    g_startTick = GetTickCount64();
    g_gameDir = gameDir;
    SYSTEMTIME t;
    GetLocalTime(&t);
    TIME_ZONE_INFORMATION tz{};
    DWORD tzr = GetTimeZoneInformation(&tz);
    long bias = -(tz.Bias + (tzr == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : 0));
    Add(std::format("DS2Fix    {} (commit {}, built {}; shown in game as {})", DS2FIX_VERSION, DS2FIX_COMMIT,
                    DS2FIX_BUILD_DATE, DisplayVersion()));
    Add(std::format("Started   {:04}-{:02}-{:02} {:02}:{:02}:{:02} (UTC{}{:02}:{:02}), process id {}", t.wYear, t.wMonth,
                    t.wDay, t.wHour, t.wMinute, t.wSecond, bias < 0 ? '-' : '+', std::abs(bias) / 60,
                    std::abs(bias) % 60, GetCurrentProcessId()));
    // Each part on its own: a failure in one (an odd registry) must not lose the others.
    for (auto part : {GameLines, WindowsLines, HardwareLines, OptionsLines, SettingsLines})
        if (!Guarded(part)) Add("          (this part of the header could not be read)");
    const std::string rule(78, '=');
    logger::WriteRaw(rule);
    for (auto& l : g_header) logger::WriteRaw(l);
    logger::WriteRaw("Later in the log: \"D3D9: adapter\" (the GPU the game uses), \"Modules:\" (overlays), "
                     "\"patches:\", \"Health:\" and \"Perf:\" (frame costs) every 60 s.");
    logger::WriteRaw(rule);
    if (!g_unknownExe.empty()) logger::Warn("{}", g_unknownExe);
    buildcheck::LogSimulation();
}
}  // namespace diag
