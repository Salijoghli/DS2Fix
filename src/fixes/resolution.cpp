// Startup resolution: the game starts at the Video Resolution from its options file.
//
// The game creates its window and Direct3D device early in its startup (0x1400A3507 -> 0x14074ADC4), with the size
// in its options object (+0x40 width, +0x44 height), copied at 0x1400A324F. At that point the options file
// (options.dopt, read through Steam Remote Storage by 0x14077E7AC) has not been read yet, so the object holds its
// defaults: the desktop size (GetSystemMetrics, 0x14077E568). The option chosen in Options > Video is saved, but the
// game starts at the desktop resolution anyway, and the options screen then shows the desktop resolution too (it
// shows the options object). The options screen can't apply a resolution live either: it stores the choice
// (setDisplayResolution, 0x1401AB66C) and shows "restart" text; its applyDisplayChanges call has no handler in the exe.
//
// So DS2Fix reads the file itself (in DllMain, from Steam's folder for this app and the signed-in account, else
// Documents\My Games\Darksiders2) and, at 0x1400A324F, puts its width / height into the options object before the
// game copies them. The game then creates its window and device at that size and its options object, options screen
// and save all agree. The code hook must be in place before the game gets there (~0.2 s after DllMain, before
// InitHooks is done), so it is installed from the game's own SteamAPI_Init call (import hook), which comes earlier in
// the same startup function, on the game's main thread.
// Test sessions: the flag file DS2Fix_restest with "res=<w>x<h>" uses that size instead (the file is not changed).

#include "fixes/resolution.h"

#include <windows.h>
#include <shlobj.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "fixes/resolution_file.h"
#include "iat.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::resolution {
namespace {
using SteamAPI_Init_t = bool (*)();
SteamAPI_Init_t g_SteamAPI_Init = nullptr;
SafetyHookMid g_hook;
std::atomic<bool> g_installed{false};

int g_wantW = 0, g_wantH = 0;  // 0 = nothing to apply
std::wstring g_source;
int g_gameW = 0, g_gameH = 0;  // what the game had at startup
bool g_applied = false;

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

bool ReadBytes(const std::wstring& path, std::vector<uint8_t>& out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    uint8_t buf[512];
    size_t n = std::fread(buf, 1, sizeof buf, f);
    std::fclose(f);
    out.assign(buf, buf + n);
    return n > 0;
}

std::wstring RegString(HKEY root, const wchar_t* key, const wchar_t* value) {
    wchar_t buf[MAX_PATH]{};
    DWORD size = sizeof buf;
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return {};
    return buf;
}

DWORD RegDword(HKEY root, const wchar_t* key, const wchar_t* value) {
    DWORD v = 0, size = sizeof v;
    if (RegGetValueW(root, key, value, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS) return 0;
    return v;
}

// Newest <dir>\*\<tail> (e.g. userdata\*\388410\remote\options.dopt).
std::wstring NewestUnder(const std::wstring& dir, const std::wstring& tail) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return {};
    std::wstring best;
    FILETIME bestTime{};
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        std::wstring p = dir + L"\\" + fd.cFileName + L"\\" + tail;
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) continue;
        if (best.empty() || CompareFileTime(&a.ftLastWriteTime, &bestTime) > 0) {
            best = p;
            bestTime = a.ftLastWriteTime;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best;
}

// The options file the game reads: Steam Remote Storage (Steam's folder for the app and the signed-in account), else
// the local copy in Documents.
std::wstring FindOptionsFile(const std::wstring& gameDir) {
    std::wstring tail = std::wstring(L"388410\\remote\\options.dopt");
    std::wstring steam = RegString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    DWORD user = RegDword(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser");
    for (auto& c : steam)
        if (c == L'/') c = L'\\';
    if (!steam.empty() && user) {
        std::wstring p = steam + L"\\userdata\\" + std::to_wstring(user) + L"\\" + tail;
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    if (!steam.empty())
        if (auto p = NewestUnder(steam + L"\\userdata", tail); !p.empty()) return p;
    // <library>\steamapps\common\<game>\ -> <library>\userdata (the library in the Steam folder)
    std::wstring dir = gameDir;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    for (int i = 0; i < 3 && !dir.empty(); ++i) dir = dir.substr(0, dir.find_last_of(L"\\/"));
    if (!dir.empty())
        if (auto p = NewestUnder(dir + L"\\userdata", tail); !p.empty()) return p;
    wchar_t docs[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)))
        if (auto p = NewestUnder(std::wstring(docs) + L"\\My Games\\Darksiders2", L"options.dopt"); !p.empty()) return p;
    return {};
}

// "res=<w>x<h>" in the restest flag file (read, not deleted: the probe deletes it later).
bool TestOverride(const std::wstring& gameDir, int& w, int& h) {
    std::vector<uint8_t> data;
    if (!ReadBytes(gameDir + L"DS2Fix_restest", data)) return false;
    std::string s(data.begin(), data.end());
    auto at = s.find("res=");
    if (at == std::string::npos) return false;
    int a = 0, b = 0;
    if (std::sscanf(s.c_str() + at + 4, "%dx%d", &a, &b) != 2 || a < 640 || b < 480 || a > 16384 || b > 16384) return false;
    w = a, h = b;
    return true;
}

// Reads the options object's size and puts ours in; false if it can't be read.
bool SwapSize(uint8_t* options, bool& fullscreen) {
    __try {
        int* wh = reinterpret_cast<int*>(options + 0x40);
        g_gameW = wh[0];
        g_gameH = wh[1];
        fullscreen = options[0x48] != 0;
        if (g_wantW > 0 && (wh[0] != g_wantW || wh[1] != g_wantH)) {
            wh[0] = g_wantW;
            wh[1] = g_wantH;
            g_applied = true;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnStartupSize(SafetyHookContext& ctx) {
    static bool done = false;  // the startup runs once
    if (done) return;
    done = true;
    bool fullscreen = false;
    if (!SwapSize(reinterpret_cast<uint8_t*>(ctx.rbx), fullscreen)) {
        logger::Write("Resolution: options object unreadable at startup, unchanged");
        return;
    }
    logger::Info("Resolution: the game starts at {}x{} (fullscreen option {}){}", g_gameW, g_gameH, fullscreen ? 1 : 0,
                 g_applied ? std::format(" -> {}x{} from {}", g_wantW, g_wantH, Narrow(g_source))
                 : g_wantW > 0 ? std::string(" = the options file")
                               : std::string(" (no options file read: unchanged)"));
}

void InstallHook() {
    if (g_installed.exchange(true)) return;
    uintptr_t at = memory::Resolve(patches::kStartupResolution);
    if (!at) {
        logger::Write("Resolution: startup size copy not found, the game starts at its own size");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnStartupSize);
    if (!g_hook) logger::Info("Resolution: failed to hook {:#x}", at);
}

bool HookSteamAPI_Init() {
    bool r = g_SteamAPI_Init();
    InstallHook();  // the game's main thread, before it gets to its window
    return r;
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    int w = 0, h = 0;
    if (TestOverride(gameDir, w, h)) {
        g_wantW = w, g_wantH = h;
        g_source = L"the DS2Fix_restest flag file (res=)";
    } else if (std::wstring path = FindOptionsFile(gameDir); !path.empty()) {
        std::vector<uint8_t> data;
        FileResolution r = ReadBytes(path, data) ? ParseOptions(data.data(), data.size()) : FileResolution{};
        if (r.ok) {
            g_wantW = r.width, g_wantH = r.height;
            g_source = path;
            logger::Info("Resolution: options file {}: {}x{}, fullscreen {} (version {})", Narrow(path), r.width, r.height,
                         r.fullscreen ? 1 : 0, r.version);
        } else {
            logger::Info("Resolution: options file {} not understood ({} bytes), the game starts at its own size",
                         Narrow(path), data.size());
        }
    } else {
        logger::Write("Resolution: no options file found (first start?), the game starts at its own size");
    }
    if (!g_wantW) return;
    g_SteamAPI_Init = reinterpret_cast<SteamAPI_Init_t>(
        iat::Hook("steam_api64.dll", "SteamAPI_Init", reinterpret_cast<void*>(&HookSteamAPI_Init)));
    if (!g_SteamAPI_Init) logger::Write("Resolution: steam_api64.dll!SteamAPI_Init import not found (hooked late)");
}

void Install() {
    if (g_wantW) InstallHook();  // no-op if SteamAPI_Init did it; else as early as we can (maybe too late)
}

bool StartupInfo(int& gameW, int& gameH, int& wantW, int& wantH, bool& applied) {
    gameW = g_gameW, gameH = g_gameH, wantW = g_wantW, wantH = g_wantH, applied = g_applied;
    return g_gameW > 0;
}
}  // namespace fixes::resolution
