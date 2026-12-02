// Automatic save backups (see savebackup.h).

#include "fixes/savebackup.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "diag/perf.h"
#include "iat.h"
#include "log.h"
#include "savebackuplogic.h"

namespace fixes::savebackup {
bool Enabled();
namespace {
namespace sbl = savebackuplogic;

constexpr size_t kMaxSave = 64u << 20;  // larger files are not backed up (a save is ~170 KB)

std::atomic<bool> g_enabled{true};
std::atomic<int> g_keep{sbl::kKeepDefault};
std::atomic<int> g_testEnabled{-1}, g_testKeep{0};
// Dev mode (devtools.cpp): the game's writes to a save slot go to DevDir() instead, Steam Cloud writes of a slot are
// dropped, deletes and replaces of a slot are skipped. Never switched off by itself.
std::atomic<bool> g_devGuard{false};

int Keep() {
    int t = g_testKeep.load();
    return t > 0 ? t : g_keep.load();
}

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Widen(const char* s) {
    if (!s || !*s) return {};
    int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s, -1, w.data(), n);
    return w;
}

std::wstring FullPath(const std::wstring& p) {
    std::wstring in = p;
    std::replace(in.begin(), in.end(), L'/', L'\\');
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetFullPathNameW(in.c_str(), static_cast<DWORD>(std::size(buf)), buf, nullptr);
    return n && n < std::size(buf) ? std::wstring(buf, n) : in;
}

bool ReadAll(const std::wstring& path, std::vector<uint8_t>& out, bool* missing = nullptr) {
    if (missing) *missing = false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (missing) *missing = e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
        return false;
    }
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart >= 0 && static_cast<uint64_t>(size.QuadPart) <= kMaxSave;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = out.empty() || (ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size());
    }
    CloseHandle(f);
    return ok;
}

bool WriteAll(const std::wstring& path, const std::vector<uint8_t>& data) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = data.empty() || (WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &put, nullptr) && put == data.size());
    ok = FlushFileBuffers(f) && ok;
    CloseHandle(f);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// Creates `dir` and missing parents.
bool MakeDirs(const std::wstring& dir) {
    DWORD a = GetFileAttributesW(dir.c_str());
    if (a != INVALID_FILE_ATTRIBUTES) return (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::wstring_view parent = sbl::Parent(dir);
    if (!parent.empty() && parent.size() < dir.size() && parent.back() != L':') MakeDirs(std::wstring(parent));
    return CreateDirectoryW(dir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

// One slot's backups in `dir`.
std::vector<sbl::Entry> ListBackups(const std::wstring& dir, int slot) {
    std::vector<sbl::Entry> v;
    WIN32_FIND_DATAW fd;
    std::wstring pat = dir + L"\\dssave" + std::to_wstring(slot) + L" *.dsav";
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        int s = -1;
        if (!sbl::ParseBackupName(fd.cFileName, &s, nullptr) || s != slot) continue;
        v.push_back({fd.cFileName, (static_cast<uint64_t>(fd.ftCreationTime.dwHighDateTime) << 32) |
                                       fd.ftCreationTime.dwLowDateTime});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return v;
}

// Leftover "<name>.dsav.tmp" files from a backup cut off by the game closing.
void RemoveTemps(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\dssave* *.dsav.tmp").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// ---- worker

struct Job {
    std::wstring save;  // full path of the slot file
    int slot = 0;
    std::vector<uint8_t> data;  // its contents before the game's write
    const char* reason = "";
    SYSTEMTIME time{};
};

struct Queue {
    std::mutex m;
    std::condition_variable cv, idle;
    std::deque<Job> jobs;
    bool busy = false, started = false;
};
Queue& Q() {
    static Queue* q = new Queue;  // never destroyed: the worker may still wait on it at process exit
    return *q;
}

void Process(Job& j) {
    std::wstring dir = sbl::BackupDirFor(j.save);
    std::string slotName = Utf8(std::wstring(sbl::FileName(j.save)));
    if (!MakeDirs(dir)) {
        logger::Info("SaveBackup: FAILED to create {} (error {}); {} not backed up", Utf8(dir), GetLastError(), slotName);
        return;
    }
    static std::vector<std::wstring> cleaned;
    if (std::find(cleaned.begin(), cleaned.end(), dir) == cleaned.end()) {
        RemoveTemps(dir);
        cleaned.push_back(dir);
    }
    std::vector<sbl::Entry> list = ListBackups(dir, j.slot);
    sbl::SortNewestFirst(list);
    if (!list.empty()) {
        std::vector<uint8_t> last;
        if (ReadAll(dir + L"\\" + list[0].name, last) && last == j.data) {
            logger::Info("SaveBackup: {} unchanged since backup \"{}\", no new copy ({})", slotName, Utf8(list[0].name),
                         j.reason);
            return;
        }
    }
    sbl::Stamp t{j.time.wYear, j.time.wMonth, j.time.wDay, j.time.wHour, j.time.wMinute, j.time.wSecond};
    int level = sbl::LevelOf(j.data.data(), j.data.size());
    std::wstring name;
    for (int dup = 1; dup < 100; ++dup) {
        name = sbl::BackupName(j.slot, t, level, dup);
        if (!Exists(dir + L"\\" + name)) break;
    }
    std::wstring dest = dir + L"\\" + name, tmp = dest + L".tmp";
    if (!WriteAll(tmp, j.data) || !MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        logger::Info("SaveBackup: FAILED to write {} (error {}); {} not backed up", Utf8(dest), GetLastError(), slotName);
        DeleteFileW(tmp.c_str());
        return;
    }
    logger::Info("SaveBackup: {} backed up before {} ({} bytes{}) -> {}", slotName, j.reason, j.data.size(),
                 level ? std::format(", level {}", level) : std::string(), Utf8(dest));
    int keep = Keep();
    std::vector<std::wstring> prune = sbl::ToPrune(ListBackups(dir, j.slot), keep);
    for (auto& n : prune) {
        if (DeleteFileW((dir + L"\\" + n).c_str()))
            logger::Info("SaveBackup: pruned \"{}\" (keeping the newest {} of slot {})", Utf8(n), keep, j.slot);
        else
            logger::Info("SaveBackup: could not delete old backup \"{}\" (error {})", Utf8(n), GetLastError());
    }
}

void Worker() {
    Queue& q = Q();
    for (;;) {
        Job j;
        {
            std::unique_lock lk(q.m);
            q.cv.wait(lk, [&] { return !q.jobs.empty(); });
            j = std::move(q.jobs.front());
            q.jobs.pop_front();
            q.busy = true;
        }
        Process(j);
        {
            std::lock_guard lk(q.m);
            q.busy = false;
        }
        q.idle.notify_all();
    }
}

// Called by the hooks before the game writes, replaces or deletes `rawPath`. Cheap for any other file.
void Before(const std::wstring& rawPath, const char* reason) {
    diag::perf::CpuScope perfScope(diag::perf::kOurSave);
    if (rawPath.empty() || !Enabled()) return;
    int slot = sbl::SlotOf(rawPath);
    if (slot < 0) return;
    DWORD err = GetLastError();  // the game's own error handling must not see ours
    Job j;
    j.save = FullPath(rawPath);
    j.slot = slot;
    j.reason = reason;
    GetLocalTime(&j.time);
    bool missing = false;
    if (!ReadAll(j.save, j.data, &missing)) {
        if (!missing)
            logger::Info("SaveBackup: could not read {} before {} (error {}); not backed up", Utf8(j.save), reason,
                         GetLastError());
        SetLastError(err);
        return;
    }
    if (j.data.empty()) {
        SetLastError(err);
        return;
    }
    Queue& q = Q();
    {
        std::lock_guard lk(q.m);
        q.jobs.push_back(std::move(j));
        if (!q.started) {
            q.started = true;
            std::thread(Worker).detach();
        }
    }
    q.cv.notify_one();
    SetLastError(err);
}

// ---- dev mode guard

std::wstring DevDirImpl() {
    wchar_t tmp[MAX_PATH] = {};
    DWORD n = GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = (n && n < MAX_PATH) ? std::wstring(tmp) : std::wstring(L".\\");
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    return dir + L"DS2Fix dev saves";
}

// The file a write to `raw` goes to while the guard is on: "" = not a save slot (or the guard is off).
void HookSteamWrite();

std::wstring DevTarget(const std::wstring& raw) {
    if (!g_devGuard || raw.empty()) return {};
    int slot = sbl::SlotOf(raw);
    if (slot < 0) return {};
    // Guard switched on before Steam was up (a DS2Fix_devtest at launch): block the cloud write that follows this save.
    HookSteamWrite();
    std::wstring dir = DevDirImpl();
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\dssave" + std::to_wstring(slot) + L".dsav";
}

void LogRedirect(const std::wstring& raw, const std::wstring& to, const char* how) {
    logger::Info("SaveBackup: dev mode, {} of {} redirected to {} (the real save is left alone)", how, Utf8(raw),
                 Utf8(to));
}

// ---- hooks

using Fopen_t = void*(__cdecl*)(const char*, const char*);
using Wfopen_t = void*(__cdecl*)(const wchar_t*, const wchar_t*);
using WfopenS_t = int(__cdecl*)(void**, const wchar_t*, const wchar_t*);
using CreateFileA_t = HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateFileW_t = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using MoveFileA_t = BOOL(WINAPI*)(LPCSTR, LPCSTR);
using CopyFileA_t = BOOL(WINAPI*)(LPCSTR, LPCSTR, BOOL);
using DeleteFileA_t = BOOL(WINAPI*)(LPCSTR);
using DeleteFileW_t = BOOL(WINAPI*)(LPCWSTR);

Fopen_t g_fopen;
Wfopen_t g_wfopen;
WfopenS_t g_wfopenS;
CreateFileA_t g_createA;
CreateFileW_t g_createW;
MoveFileA_t g_moveA;
CopyFileA_t g_copyA;
DeleteFileA_t g_deleteA;
DeleteFileW_t g_deleteW;

constexpr DWORD kWriteAccess = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA;

void* __cdecl HookFopen(const char* path, const char* mode) {
    if (path && sbl::IsWriteMode(mode)) {
        std::wstring raw = Widen(path), to = DevTarget(raw);
        if (!to.empty()) {
            // The FILE* must come from the game's own CRT (MSVCR120), which then writes to it.
            Wfopen_t wf = g_wfopen ? g_wfopen
                                   : reinterpret_cast<Wfopen_t>(
                                         GetProcAddress(GetModuleHandleW(L"MSVCR120.dll"), "_wfopen"));
            if (wf) {
                LogRedirect(raw, to, "save (fopen)");
                return wf(to.c_str(), Widen(mode).c_str());
            }
            logger::Info("SaveBackup: dev mode, save write to {} BLOCKED (no _wfopen to redirect it)", path);
            return nullptr;
        }
        Before(raw, "save (fopen)");
    }
    return g_fopen(path, mode);
}
void* __cdecl HookWfopen(const wchar_t* path, const wchar_t* mode) {
    if (path && sbl::IsWriteMode(mode)) {
        std::wstring to = DevTarget(path);
        if (!to.empty()) {
            LogRedirect(path, to, "save (_wfopen)");
            return g_wfopen(to.c_str(), mode);
        }
        Before(path, "save (_wfopen)");
    }
    return g_wfopen(path, mode);
}
int __cdecl HookWfopenS(void** file, const wchar_t* path, const wchar_t* mode) {
    if (path && sbl::IsWriteMode(mode)) {
        std::wstring to = DevTarget(path);
        if (!to.empty()) {
            LogRedirect(path, to, "save (_wfopen_s)");
            return g_wfopenS(file, to.c_str(), mode);
        }
        Before(path, "save (_wfopen_s)");
    }
    return g_wfopenS(file, path, mode);
}
HANDLE WINAPI HookCreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags,
                              HANDLE tmpl) {
    if (path && (access & kWriteAccess)) {
        std::wstring raw = Widen(path), to = DevTarget(raw);
        if (!to.empty()) {
            LogRedirect(raw, to, "save (CreateFileA)");
            return g_createW ? g_createW(to.c_str(), access, share, sa, disp, flags, tmpl)
                             : CreateFileW(to.c_str(), access, share, sa, disp, flags, tmpl);
        }
        Before(raw, "save (CreateFileA)");
    }
    return g_createA(path, access, share, sa, disp, flags, tmpl);
}
HANDLE WINAPI HookCreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags,
                              HANDLE tmpl) {
    if (path && (access & kWriteAccess)) {
        std::wstring to = DevTarget(path);
        if (!to.empty()) {
            LogRedirect(path, to, "save (CreateFileW)");
            return g_createW(to.c_str(), access, share, sa, disp, flags, tmpl);
        }
        Before(path, "save (CreateFileW)");
    }
    return g_createW(path, access, share, sa, disp, flags, tmpl);
}
BOOL WINAPI HookMoveFileA(LPCSTR from, LPCSTR to) {
    if (to) {
        std::wstring raw = Widen(to), dev = DevTarget(raw);
        if (!dev.empty()) {
            LogRedirect(raw, dev, "replace (MoveFileA)");
            return MoveFileExW(Widen(from ? from : "").c_str(), dev.c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
        }
        Before(raw, "replace (MoveFileA)");
    }
    return g_moveA(from, to);
}
BOOL WINAPI HookCopyFileA(LPCSTR from, LPCSTR to, BOOL failIfExists) {
    if (to) {
        std::wstring raw = Widen(to), dev = DevTarget(raw);
        if (!dev.empty()) {
            LogRedirect(raw, dev, "replace (CopyFileA)");
            return CopyFileW(Widen(from ? from : "").c_str(), dev.c_str(), failIfExists);
        }
        if (!failIfExists) Before(raw, "replace (CopyFileA)");
    }
    return g_copyA(from, to, failIfExists);
}
BOOL WINAPI HookDeleteFileA(LPCSTR path) {
    if (path) {
        std::wstring raw = Widen(path);
        if (!DevTarget(raw).empty()) {
            logger::Info("SaveBackup: dev mode, delete of {} skipped", path);
            return TRUE;
        }
        Before(raw, "delete (DeleteFileA)");
    }
    return g_deleteA(path);
}
BOOL WINAPI HookDeleteFileW(LPCWSTR path) {
    if (path) {
        if (!DevTarget(path).empty()) {
            logger::Info("SaveBackup: dev mode, delete of {} skipped", Utf8(path));
            return TRUE;
        }
        Before(path, "delete (DeleteFileW)");
    }
    return g_deleteW(path);
}

// Steam Cloud: the game also writes each save with ISteamRemoteStorage::FileWrite(name, data, size) (vtable slot 0;
// the save code's `jmp [rax]` at 0x1407829E0). Hooked only once the dev guard is switched on.
// Never destroyed (no static destructor): the game's SteamAPI_Shutdown unloads steamclient64.dll, where FileWrite
// lives, before DS2Fix's static destructors run at exit, and a SafetyHookInline destructor writes the saved bytes back
// into the hooked function, by then unmapped memory: an access violation in DS2Fix after "the game is closing".
using SteamRemoteStorage_t = void*(__cdecl*)();
SafetyHookInline& g_steamWriteHook = *new SafetyHookInline;

bool __fastcall SteamFileWriteDetour(void* self, const char* name, const void* data, int size) {
    if (g_devGuard && name && sbl::SlotOf(Widen(name)) >= 0) {
        logger::Info("SaveBackup: dev mode, Steam Cloud write of {} ({} bytes) dropped (the cloud copy is left alone)",
                     name, size);
        return true;
    }
    return g_steamWriteHook.call<bool>(self, name, data, size);
}

void* SteamRemoteStorageNow() {
    HMODULE api = GetModuleHandleW(L"steam_api64.dll");
    auto get = api ? reinterpret_cast<SteamRemoteStorage_t>(GetProcAddress(api, "SteamRemoteStorage")) : nullptr;
    __try {
        return get ? get() : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void HookSteamWrite() {
    static std::mutex s_mutex;  // the game thread (a guarded save) and the game's SteamRemoteStorage call
    std::lock_guard lock(s_mutex);
    if (g_steamWriteHook) return;
    static int s_failLogged = 0;
    void* rs = SteamRemoteStorageNow();
    void* fn = rs ? (*reinterpret_cast<void***>(rs))[0] : nullptr;
    if (fn) g_steamWriteHook = safetyhook::create_inline(fn, reinterpret_cast<void*>(&SteamFileWriteDetour));
    if (g_steamWriteHook || s_failLogged++ < 2)  // retried at each guarded save until Steam is up
        logger::Info("SaveBackup: dev mode Steam Cloud write block {}",
                     g_steamWriteHook ? "armed" : rs ? "NOT armed (hook failed)" : "not armed yet (no Steam remote storage)");
}

// The exe's import of steam_api64.dll!SteamRemoteStorage: the game asks for the remote storage interface before any
// cloud write, so with the dev guard on the write block is armed right there (Steam is up by then), not only at the
// first guarded save.
SteamRemoteStorage_t g_remoteStorage = nullptr;
void* __cdecl HookRemoteStorage() {
    void* rs = g_remoteStorage ? g_remoteStorage() : nullptr;
    if (rs && g_devGuard && !g_steamWriteHook) HookSteamWrite();
    return rs;
}

std::string g_armed;

template <class T>
void HookOne(const char* dll, const char* fn, T& original, T replacement) {
    original = reinterpret_cast<T>(iat::Hook(dll, fn, reinterpret_cast<void*>(replacement)));
    if (!original) return;
    if (!g_armed.empty()) g_armed += ", ";
    g_armed += fn;
}
}  // namespace

bool Enabled() {
    int t = g_testEnabled.load();
    return t >= 0 ? t != 0 : g_enabled.load();
}

void Reload() {
    g_enabled = config::GetBool(L"SaveBackup", L"Enabled", true);
    g_keep = std::clamp(config::GetInt(L"SaveBackup", L"Keep", sbl::kKeepDefault), sbl::kKeepMin, sbl::kKeepMax);
}

void Install() {
    Reload();
    HookOne("MSVCR120.dll", "fopen", g_fopen, &HookFopen);
    HookOne("MSVCR120.dll", "_wfopen", g_wfopen, &HookWfopen);
    HookOne("MSVCR120.dll", "_wfopen_s", g_wfopenS, &HookWfopenS);
    HookOne("KERNEL32.dll", "CreateFileA", g_createA, &HookCreateFileA);
    HookOne("KERNEL32.dll", "CreateFileW", g_createW, &HookCreateFileW);
    HookOne("KERNEL32.dll", "MoveFileA", g_moveA, &HookMoveFileA);
    HookOne("KERNEL32.dll", "CopyFileA", g_copyA, &HookCopyFileA);
    HookOne("KERNEL32.dll", "DeleteFileA", g_deleteA, &HookDeleteFileA);
    HookOne("KERNEL32.dll", "DeleteFileW", g_deleteW, &HookDeleteFileW);
    g_remoteStorage = reinterpret_cast<SteamRemoteStorage_t>(
        iat::Hook("steam_api64.dll", "SteamRemoteStorage", reinterpret_cast<void*>(&HookRemoteStorage)));
    logger::Info("SaveBackup: {} (keep {} per slot); watching {}", g_enabled.load() ? "on" : "off", g_keep.load(),
                 g_armed.empty() ? std::string("nothing (imports not found)") : g_armed);
    if (!g_fopen) logger::Info("SaveBackup: WARNING fopen import not found; the game's save writes are not seen");
}

bool Armed() { return g_fopen != nullptr; }

void SetDevGuard(bool on, const char* why) {
    bool was = g_devGuard.exchange(on);
    if (on) HookSteamWrite();
    if (was != on)
        logger::Info("SaveBackup: dev mode save guard {} ({}){}", on ? "ON" : "OFF", why ? why : "",
                     on ? "; save slot writes go to " + Utf8(DevDirImpl()) + ", Steam Cloud writes are dropped"
                        : std::string("; the game saves to the real slot again"));
}
void SetDevGuardEarly(const char* why) {
    if (!g_devGuard.exchange(true))
        logger::Info("SaveBackup: dev mode save guard ON ({}); save slot writes go to the dev saves folder, Steam "
                     "Cloud writes are dropped (the block is armed when the game first asks Steam for its cloud "
                     "storage{})",
                     why ? why : "", g_remoteStorage ? "" : "; that import was NOT found, so at the first guarded save");
}
bool DevGuard() { return g_devGuard; }
bool HookSteamWriteForTest() {
    HookSteamWrite();
    return static_cast<bool>(g_steamWriteHook);
}
std::wstring DevDir() { return DevDirImpl(); }
std::string ArmedList() { return g_armed; }

void SetTestOverride(int enabled, int keep) {
    g_testEnabled = enabled;
    g_testKeep = keep;
}

bool WaitIdle(unsigned ms) {
    Queue& q = Q();
    std::unique_lock lk(q.m);
    return q.idle.wait_for(lk, std::chrono::milliseconds(ms), [&] { return q.jobs.empty() && !q.busy; });
}
}  // namespace fixes::savebackup
