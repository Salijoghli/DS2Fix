#include "fixes/renderer.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <format>
#include <mutex>

#include "config.h"
#include "d3d9hook.h"
#include "diag/diag.h"
#include "dxvktest.h"
#include "log.h"
#include "menu/menu.h"
#include "rendererlogic.h"
#include "timing.h"

namespace fixes::renderer {
namespace {
std::wstring g_dxvkDir;  // <game>\DS2Fix\dxvk\ (with the trailing backslash)
std::mutex g_mutex;
Status g_status;

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// ---- the Vulkan start guard (rendererlogic.h): a record on disk while a start on Vulkan is under way
using rendererlogic::Record;
using rendererlogic::State;
using rendererlogic::Why;
std::wstring g_recordPath;
std::mutex g_recordMutex;          // g_record and the file, except in NoteCrash
Record g_record;                   // what this run put (or will put) on record
std::string g_crashedText;         // the file's text if this start crashes, made ahead of time
std::atomic<bool> g_starting{false};   // this run's Starting record is on disk
std::atomic<bool> g_off{false};        // Vulkan is off on record, this run is on DirectX 9
std::atomic<bool> g_retry{false};      // the player asked for Vulkan again (from the next start)
std::atomic<double> g_firstPresent{-1};
std::atomic<unsigned long long> g_frames{0};

bool WriteFileText(const std::string& text) {
    HANDLE f = CreateFileW(g_recordPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    bool ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &n, nullptr) && n == text.size();
    FlushFileBuffers(f);  // a driver that takes Windows down with it must not take the record along
    CloseHandle(f);
    return ok;
}

Record ReadRecord() {
    HANDLE f = CreateFileW(g_recordPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    char buf[2048];
    DWORD n = 0;
    if (!ReadFile(f, buf, sizeof buf, &n, nullptr)) n = 0;
    CloseHandle(f);
    return rendererlogic::Parse({buf, n});
}

uint64_t ToU64(const FILETIME& t) { return static_cast<uint64_t>(t.dwHighDateTime) << 32 | t.dwLowDateTime; }

uint64_t Created(HANDLE process) {
    FILETIME created{}, x;
    return GetProcessTimes(process, &created, &x, &x, &x) ? ToU64(created) : 0;
}

// The Windows sign-in this process runs in: the sign-in's id plus the boot's number (ids start over at every boot;
// the boot number alone misses a shutdown with fast startup).
uint64_t SessionId() {
    uint64_t id = 0;
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        TOKEN_STATISTICS st{};
        DWORD n = 0;
        if (GetTokenInformation(token, TokenStatistics, &st, sizeof st, &n))
            id = static_cast<uint64_t>(static_cast<uint32_t>(st.AuthenticationId.HighPart)) << 32 | st.AuthenticationId.LowPart;
        CloseHandle(token);
    }
    DWORD boot = 0, size = sizeof boot;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management\\PrefetchParameters",
                 L"BootId", RRF_RT_REG_DWORD, nullptr, &boot, &size);
    return rendererlogic::Hash(std::format("{}/{}", id, boot));
}

// DXVK's dll (its size: another release) and the graphics cards with their drivers.
uint64_t SetupId() {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    GetFileAttributesExW((g_dxvkDir + L"d3d9.dll").c_str(), GetFileExInfoStandard, &fa);
    return rendererlogic::Hash(std::format("{}|{}", fa.nFileSizeLow, diag::GpuKey()));
}

bool WriterRuns(const Record& r) {
    if (!r.pid || r.pid == GetCurrentProcessId()) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, static_cast<DWORD>(r.pid));
    if (!p) return false;
    bool runs = WaitForSingleObject(p, 0) == WAIT_TIMEOUT && Created(p) == r.created;
    CloseHandle(p);
    return runs;
}

// Right before DXVK is loaded: from here on a death counts.
void BeginStart() {
    std::lock_guard lock(g_recordMutex);
    if (g_status.otherInstance) return;  // the other one's record stays
    g_record.state = State::Crashed;
    g_crashedText = rendererlogic::Write(g_record);
    g_record.state = State::Starting;
    if (WriteFileText(rendererlogic::Write(g_record)))
        g_starting = true;
    else
        logger::Warn("Renderer: {} could not be written ({}); a failed Vulkan start would not be noticed",
                     Narrow(rendererlogic::kFile), GetLastError());
}

void EndStart(const char* why) {
    if (!g_starting.exchange(false)) return;
    std::lock_guard lock(g_recordMutex);
    DeleteFileW(g_recordPath.c_str());
    logger::Info("Renderer: Vulkan start done ({})", why);
}

// Vulkan stays off from the next start on.
void PutOff(Why why) {
    g_starting = false;
    std::lock_guard lock(g_recordMutex);
    g_record.state = State::Off;
    g_record.why = why;
    g_record.told = false;
    WriteFileText(rendererlogic::Write(g_record));
    g_off = true;
}

void OnPresent(IDirect3DDevice9*) {
    if (!g_starting.load(std::memory_order_relaxed)) return;
    double now = timing::Seconds();
    if (g_firstPresent.load() < 0) g_firstPresent = now;
    unsigned long long n = ++g_frames;
    if (rendererlogic::Going(n, now - g_firstPresent.load(), false)) EndStart("the game draws");
}

using Create_t = IDirect3D9*(WINAPI*)(UINT);
constexpr DWORD kGccThrow = 0x20474343, kMsvcThrow = 0xE06D7363;

// DXVK throws a C++ exception out of Direct3DCreate9 when it finds no graphics card it can use (no vulkan-1.dll, a
// driver without a feature it requires), and nothing above it catches one: the game crashed. Once its exception is
// taken, unwinding its own (MinGW) frames raises further ones: those are taken too. Other faults are real crashes.
int Thrown(DWORD code, DWORD* first) {
    if (!*first && code != kGccThrow && code != kMsvcThrow) return EXCEPTION_CONTINUE_SEARCH;
    if (!*first) *first = code;
    return EXCEPTION_EXECUTE_HANDLER;
}
IDirect3D9* CallCreate(Create_t create, UINT sdk, DWORD* thrown) {
    __try {
        return create(sdk);
    } __except (Thrown(GetExceptionCode(), thrown)) {
        return nullptr;
    }
}

void FallBack(const std::string& why) {
    {
        std::lock_guard lock(g_mutex);
        g_status.fellBack = true;
        g_status.reason = why;
    }
    logger::Warn("Renderer: Vulkan (DXVK) not used, {}; running on DirectX 9", why);
}

void SetEnvIfUnset(const wchar_t* name, const std::wstring& value) {
    if (GetEnvironmentVariableW(name, nullptr, 0) == 0) SetEnvironmentVariableW(name, value.c_str());
}

// d3d9hook asks this for the IDirect3D9 on the game's Direct3DCreate9 call (game thread, not under the loader lock).
IDirect3D9* CreateDxvk(unsigned sdk) {
    std::wstring dll = g_dxvkDir + L"d3d9.dll";
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        FallBack(std::format("{} is missing", Narrow(dll)));
        return nullptr;
    }
    BeginStart();
    dxvktest::AtCreate();  // the probe's forced death
    // DXVK reads these when it starts (its config file, where it writes d3d9.log); a value the player set wins.
    SetEnvIfUnset(L"DXVK_CONFIG_FILE", g_dxvkDir + L"dxvk.conf");
    SetEnvIfUnset(L"DXVK_LOG_PATH", g_dxvkDir.substr(0, g_dxvkDir.size() - 1));
    // Full path: loads DXVK's d3d9.dll next to the system one the exe imported (a module of the same name, another
    // file); its own imports are searched from its folder first.
    HMODULE mod = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!mod) {
        FallBack(std::format("{} did not load (error {})", Narrow(dll), GetLastError()));
        EndStart("DXVK not loaded");
        return nullptr;
    }
    auto create = reinterpret_cast<Create_t>(GetProcAddress(mod, "Direct3DCreate9"));
    if (!create) {
        FallBack("its d3d9.dll has no Direct3DCreate9");
        EndStart("DXVK not loaded");
        return nullptr;
    }
    DWORD thrown = 0;
    IDirect3D9* d3d = CallCreate(create, sdk, &thrown);
    if (!d3d || !d3d->GetAdapterCount()) {
        FallBack(std::format("DXVK found no graphics card it can use{}: it needs a Vulkan 1.3 driver with newer extensions "
                             "(VK_KHR_maintenance5 and 6); its log in DS2Fix\\dxvk names what is missing",
                             thrown ? std::format(" (exception {:#x})", thrown) : ""));
        PutOff(Why::NoGpu);
        return nullptr;
    }
    {
        std::lock_guard lock(g_mutex);
        g_status.dxvkLoaded = true;
    }
    logger::Info("Renderer: Vulkan (DXVK) from {}", Narrow(dll));
    return d3d;
}

void OnDeviceFailed(long hr) {
    FallBack(std::format("CreateDevice on DXVK failed ({:#x})", static_cast<uint32_t>(hr)));
    PutOff(Why::NoGpu);
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    g_dxvkDir = gameDir + L"DS2Fix\\dxvk\\";
    g_recordPath = gameDir + rendererlogic::kFile;
    std::wstring value = config::GetString(L"Graphics", L"Renderer");
    // Default (no value): Vulkan while DXVK is installed.
    bool vulkan = _wcsicmp(value.c_str(), L"Vulkan") == 0 || (value.empty() && DxvkAvailable());
    if (!value.empty() && !vulkan && _wcsicmp(value.c_str(), L"DirectX9") != 0)
        logger::Warn("Renderer: [Graphics] Renderer = {} is not DirectX9 or Vulkan; using DirectX9", Narrow(value));
    g_status.askedVulkan = vulkan;
    logger::Info("Renderer: {}{}", vulkan ? "Vulkan (DXVK)" : "DirectX 9",
                 DxvkAvailable() ? "" : " (DS2Fix\\dxvk\\d3d9.dll not installed)");
    Record old = ReadRecord();
    if (!vulkan) {
        // The player's own choice: a later change back to Vulkan is tried again.
        if (old.state != State::None && !WriterRuns(old)) DeleteFileW(g_recordPath.c_str());
        return;
    }
    if (!DxvkAvailable()) {  // CreateDxvk says it is missing
        d3d9hook::SetCreateProvider(&CreateDxvk, &OnDeviceFailed);
        return;
    }
    rendererlogic::Now now{SessionId(), SetupId(), WriterRuns(old)};
    auto d = rendererlogic::Decide(old, now);
    using rendererlogic::Reason;
    g_record = d.next;
    if (!d.vulkan) {
        {
            std::lock_guard lock(g_mutex);
            g_status.fellBack = true;
            g_status.reason = rendererlogic::WhyText(d.next.why);
        }
        g_off = true;
        if (d.reason == Reason::Failed) WriteFileText(rendererlogic::Write(g_record));
        logger::Warn("Renderer: running on DirectX 9 instead of Vulkan ({}: {}). To try Vulkan again: Mod Settings > "
                     "General > Try Vulkan again, or delete {}",
                     d.reason == Reason::Failed ? "the last start" : "since an earlier start", g_status.reason,
                     Narrow(rendererlogic::kFile));
        return;
    }
    g_record.pid = GetCurrentProcessId();
    g_record.created = Created(GetCurrentProcess());
    g_record.session = now.session;
    g_record.setup = now.setup;
    g_status.otherInstance = d.reason == Reason::OtherInstance;
    if (d.reason == Reason::OtherInstance) logger::Info("Renderer: another game is starting on Vulkan right now");
    if (d.reason == Reason::SessionEnded)
        logger::Info("Renderer: the last Vulkan start ended together with the Windows session; trying Vulkan again");
    if (d.reason == Reason::NewSetup)
        logger::Info("Renderer: Vulkan was off ({}), but DXVK, the graphics card or its driver changed; trying it again",
                     rendererlogic::WhyText(old.why));
    d3d9hook::SetCreateProvider(&CreateDxvk, &OnDeviceFailed);
    d3d9hook::AddListener(&OnPresent, nullptr);
}

void NoteMenuShown() {
    EndStart("the menu is up");
    if (!g_off.load() || g_retry.load()) return;
    Why why;
    {
        std::lock_guard lock(g_recordMutex);
        why = g_record.why;
    }
    if (rendererlogic::SaveDirectX9(why)) {  // also for a record of an earlier version, whose player was told already
        config::SetString(L"Graphics", L"Renderer", L"DirectX9");
        if (_wcsicmp(config::GetString(L"Graphics", L"Renderer").c_str(), L"DirectX9") == 0) {
            g_off = false;  // a plain DirectX 9 start from now on
            {
                std::lock_guard lock(g_recordMutex);
                DeleteFileW(g_recordPath.c_str());
            }
            menu::Notify(rendererlogic::SavedToast(), 20);
            logger::Info("Renderer: {}: [Graphics] Renderer = DirectX9 saved, the player told (toast)",
                         rendererlogic::WhyText(why));
            return;
        }
        logger::Warn("Renderer: [Graphics] Renderer = DirectX9 could not be saved; DirectX 9 stays on through {}",
                     Narrow(rendererlogic::kFile));
    }
    {
        std::lock_guard lock(g_recordMutex);
        if (g_record.told) return;
        g_record.told = true;
        WriteFileText(rendererlogic::Write(g_record));
    }
    menu::Notify(rendererlogic::Toast(why), 20);
    logger::Info("Renderer: told the player (toast): {}", rendererlogic::WhyText(why));
}

void NoteClosing() { EndStart("the game is being closed"); }

void NoteCrash() {
    static std::atomic<bool> noted{false};
    if (g_starting.load() && !noted.exchange(true)) WriteFileText(g_crashedText);
}

bool VulkanOff() { return g_off.load(); }

std::string VulkanOffText() {
    std::lock_guard lock(g_recordMutex);
    return g_retry.load() ? std::string("Vulkan is tried again the next time the game starts.")
                          : std::format("The game runs on DirectX 9 because {}. Choose the row to try Vulkan again at the "
                                        "next start.", rendererlogic::WhyText(g_record.why));
}

void TryVulkanAgain() {
    if (!g_off.load() || g_retry.exchange(true)) return;
    std::lock_guard lock(g_recordMutex);
    DeleteFileW(g_recordPath.c_str());
    logger::Info("Renderer: the player wants Vulkan again: tried at the next start");
}

const char* TryAgainStatus() { return g_retry.load() ? "Tried at next start" : ""; }

bool DxvkAvailable() {
    if (g_dxvkDir.empty()) return false;
    return GetFileAttributesW((g_dxvkDir + L"d3d9.dll").c_str()) != INVALID_FILE_ATTRIBUTES;
}

Status GetStatus() {
    std::lock_guard lock(g_mutex);
    return g_status;
}
}  // namespace fixes::renderer
