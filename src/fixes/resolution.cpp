// Video Resolution: the game starts at the size from its options file, and a change in Options > Video applies at
// once (no restart).
//
// Startup. The game creates its window and Direct3D device early in its startup (0x1400A3507 -> 0x14074ADC4), with
// the size in its options object (+0x40 width, +0x44 height), copied at 0x1400A324F. At that point the options file
// (options.dopt, read through Steam Remote Storage by 0x14077E7AC) has not been read yet, so the object holds its
// defaults: the desktop size (GetSystemMetrics, 0x14077E568). The option chosen in Options > Video is saved, but the
// game starts at the desktop resolution anyway, and the options screen then shows the desktop resolution too (it
// shows the options object).
//
// So DS2Fix reads the file itself (in DllMain, from Steam's folder for this app and the signed-in account, else
// Documents\My Games\Darksiders2) and, at 0x1400A324F, puts its width / height into the options object before the
// game copies them. The game then creates its window and device at that size and its options object, options screen
// and save all agree. The same goes for Fullscreen (+0x48, read right after) and VSync (+0x49, handed to the
// renderer before the device is created): their defaults are fullscreen on, VSync off, and the file's values only
// reached the game's objects afterwards (VSync without a device reset, so the game ran without V-sync whatever the
// option said until the next reset), so DS2Fix puts the file's values in too. The code hook must be in place before the game gets there (~0.2 s after DllMain, before
// InitHooks is done), so it is installed from the game's own SteamAPI_Init call (import hook), which comes earlier in
// the same startup function, on the game's main thread.
//
// Test sessions: the flag file DS2Fix_restest (or DS2Fix_minimaptest) with "res=<w>x<h>" uses that size instead.
// That size is never saved: while it (or a probe's live change) is in effect, the options file writer (0x14077F380, hooked) writes the size
// the file had, until the player picks a resolution in Options > Video (that one is saved, as usual).
//
// Live change. The options screen's Video Resolution slider calls setDisplayResolution (0x1401AB66C) at every step;
// that only stores the size in the options object, and the movie shows "restart required" (m_VideoRestartText, while
// the slider differs from g_CurrentResolution); its applyDisplayChanges call has no handler in the exe. The engine
// can change the size while running, though: the app's size setter (0x1409E8164, vtable +0x110) stores it and sets a
// dirty bit, and the app's frame update runs its apply on the next frame (0x14011CDA8 -> 0x1409E81AC ->
// 0x14074B3C4 -> 0x14074E7F8): the renderer releases its screen targets, resets the device at the new size
// (exclusive fullscreen: the closest display mode), recreates them, sizes the window (SetWindowPos; borderless keeps
// it at the monitor size) and the UI manager gets the size (refreshGlobalScale). So setDisplayResolution is hooked
// and, once the slider has rested for kSettle seconds, DS2Fix calls that setter on the game thread. Not at every
// step: each arrow press would reset the device (a short black frame). Not at Esc either: the game's other options
// (gamma, volumes, ...) take effect as you change them, with no confirm step, so this one does too. When the reset
// is done, the options movie's g_CurrentResolution is set to the slider's index and its own UpdateApplyDisplayChanges
// hides the note. Fullscreen and VSync apply live too (displaymode.cpp); the note shows only while a change that
// cannot apply live is pending (a fault turned live changes of that option off). Esc saves the size as before.
// The game's own path had never been used (run 11 crashed in it): after the size change the UI manager re-inits
// every UI control (0x140C8F4C4 -> vtable +0x308, 0x140C9BC5C), and a Scaleform control's re-init (0x140A05A44)
// takes its movie through a getter that loads movies never loaded (every menu's SWF) and dereferences it without a
// null check (controls without a SWF). DS2Fix hooks that re-init: a control whose movie is not loaded only gets its
// screen rectangle recomputed (vtable +0x318, the part that needs no movie; the movie lays out at the new size when
// it loads), a loaded one runs the game's code. Both re-inits run under an exception guard: should anything still
// fault in there, the control's re-init is abandoned, it is logged and live changes are turned off for the session
// (the options screen shows "restart required" again, the size then applies at the next start).
// Everything else in DS2Fix follows the device Reset: d3d9hook's listeners (overlay, post effects: targets released
// before the Reset and found again after), borderless (cursor mapping and Present rectangle from the back buffer
// size at each call), HUD layout (viewports, measured again).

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

#include "buildcheck.h"
#include "inlinehook.h"

#include "d3d9hook.h"
#include "fixes/displaymode.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/resolution_file.h"
#include "gfx.h"
#include "iat.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smallfixlogic.h"
#include "timing.h"

namespace fixes::resolution {
namespace {
using SteamAPI_Init_t = bool (*)();
SteamAPI_Init_t g_SteamAPI_Init = nullptr;
SafetyHookMid g_hook;
std::atomic<bool> g_installed{false};

int g_wantW = 0, g_wantH = 0;  // 0 = nothing to apply
std::wstring g_source;
bool g_testOverride = false;   // g_want is the restest res= size, not the options file's
int g_fileW = 0, g_fileH = 0;  // the options file's size (0 = not read)
int g_fileFs = -1, g_fileVs = -1;  // the options file's Fullscreen / VSync (-1 = not read)
int g_gameFs = -1, g_gameVs = -1;  // what the game had at startup (its defaults)
int g_gameW = 0, g_gameH = 0;  // what the game had at startup
bool g_applied = false;
std::atomic<uint8_t*> g_options{nullptr};  // the options object (startup hook, options writer)

// The size the options file gets while a test size is in effect (0 = what the options object holds).
std::atomic<int> g_keepW{0}, g_keepH{0};

// ---- live change
bool g_waitLogged = false;  // game thread
constexpr double kSettle = 0.75;    // the slider rests this long before the device is reset
constexpr double kAfterLoad = 15.0;  // and no change sooner than this after a level load (0x1409E553F)
constexpr double kResetWait = 5.0;  // no device reset after this long: logged
using SetDisplayResolution_t = void(__fastcall*)(void*, int, int);
using DisplaySetSize_t = void(__fastcall*)(void*, uint16_t, uint16_t, uint16_t, uint16_t);
SafetyHookInline g_setResHook, g_writeHook, g_ctlReInitHook, g_movieReInitHook;
uintptr_t g_movieGetter = 0;              // the movie controls' movie getter (vtable +0x358)
std::atomic<bool> g_liveOff{false};       // a fault in the UI re-init: no more live changes this session
std::atomic<int> g_reInitSkipped{0}, g_reInitRun{0}, g_reInitFaults{0};
uintptr_t g_setResAddr = 0;
DisplaySetSize_t g_displaySetSize = nullptr;
void** g_appGlobal = nullptr;  // the game app singleton pointer (0x141EEC2C0)
std::atomic<DWORD> g_gameThread{0};
bool g_probeCall = false;  // setDisplayResolution called by the probe (game thread)
// Game thread.
int g_pendW = 0, g_pendH = 0;  // asked for, not handed to the app yet
double g_pendAt = 0;           // last slider step
int g_sentW = 0, g_sentH = 0;  // handed to the app, waiting for the device reset
std::atomic<int> g_liveW{0}, g_liveH{0};  // the same for LiveTarget (any thread)
double g_sentAt = 0;
std::atomic<int> g_requests{0}, g_resets{0};
std::atomic<int> g_lastW{0}, g_lastH{0};
// The options movie (from its ExternalInterface calls) and the slider index it asked for. Game thread.
void* g_uiRoot = nullptr;
int g_uiIndex = -1;
bool g_uiDirty = false;    // the note is checked on the next draw
bool g_uiApplied = false;  // the size was applied: the movie's g_CurrentResolution becomes the slider's index
int g_uiFsSeen = 0, g_uiVsSeen = 0;  // displaymode's applied counters the movie was told about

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

// "res=<w>x<h>" in the restest (or minimaptest) flag file (read, not deleted: the probe deletes it later).
bool TestOverride(const std::wstring& gameDir, int& w, int& h) {
    std::vector<uint8_t> data;
    if (!ReadBytes(gameDir + L"DS2Fix_restest", data) && !ReadBytes(gameDir + L"DS2Fix_minimaptest", data)) return false;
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
        g_gameFs = options[0x48] != 0;
        g_gameVs = options[0x49] != 0;
        if (g_wantW > 0 && (wh[0] != g_wantW || wh[1] != g_wantH)) {
            wh[0] = g_wantW;
            wh[1] = g_wantH;
            g_applied = true;
        }
        if (g_fileFs >= 0) options[0x48] = static_cast<uint8_t>(g_fileFs);
        if (g_fileVs >= 0) options[0x49] = static_cast<uint8_t>(g_fileVs);
        fullscreen = options[0x48] != 0;
        g_options = options;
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
    logger::Info("Resolution: the game starts with Fullscreen {}, VSync {}{}", fullscreen ? 1 : 0,
                 g_fileVs >= 0 ? g_fileVs : g_gameVs,
                 g_fileFs >= 0 ? std::format(" (from the options file; its defaults: Fullscreen {}, VSync {})", g_gameFs,
                                             g_gameVs)
                               : std::string(" (its defaults: no options file read)"));
    logger::Info("Resolution: the game starts at {}x{}{}", g_gameW, g_gameH,
                 g_applied ? std::format(" -> {}x{} from {}", g_wantW, g_wantH, Narrow(g_source))
                 : g_wantW > 0 ? std::format(", already the size from {}", Narrow(g_source))
                               : std::string(" (no options file read: unchanged)"));
    if (g_testOverride && g_keepW.load() > 0)
        logger::Info("Resolution: test size {}x{} is not saved: the options file keeps {}x{} unless the resolution is "
                     "changed in Options > Video",
                     g_wantW, g_wantH, g_keepW.load(), g_keepH.load());
}

void InstallHook() {
    if (g_installed.exchange(true)) return;
    uintptr_t at = memory::Resolve(patches::kStartupResolution);
    if (!at) {
        logger::Write("Resolution: startup size copy not found, the game starts at its own size");
        buildcheck::MarkOff(buildcheck::Feature::StartupResolution);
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

// ---- options file: a test size is not saved

bool ReadSize(const uint8_t* options, int& w, int& h) {
    __try {
        w = *reinterpret_cast<const int*>(options + 0x40);
        h = *reinterpret_cast<const int*>(options + 0x44);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteSize(uint8_t* options, int w, int h) {
    __try {
        *reinterpret_cast<int*>(options + 0x40) = w;
        *reinterpret_cast<int*>(options + 0x44) = h;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Swaps a toggle (+0x48 Fullscreen, +0x49 VSync) for `keep`; the old value in `was` (-1 if nothing was swapped).
bool SwapToggle(uint8_t* options, int offset, int keep, int& was) {
    was = -1;
    if (keep < 0) return false;
    __try {
        int v = options[offset] != 0 ? 1 : 0;
        if (v == keep) return false;
        options[offset] = static_cast<uint8_t>(keep);
        was = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void PutToggle(uint8_t* options, int offset, int v) {
    if (v < 0) return;
    __try {
        options[offset] = static_cast<uint8_t>(v);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

uintptr_t __fastcall OptionsWriteDetour(uint8_t* options, void* stream) {
    int keepW = g_keepW.load(), keepH = g_keepH.load(), w = 0, h = 0;
    bool swap = options && stream && keepW > 0 && ReadSize(options, w, h) && (w != keepW || h != keepH) &&
                WriteSize(options, keepW, keepH);
    int keepFs = -1, keepVs = -1, fs = -1, vs = -1;
    fixes::displaymode::KeptToggles(keepFs, keepVs);
    if (options && stream) {
        SwapToggle(options, 0x48, keepFs, fs);
        SwapToggle(options, 0x49, keepVs, vs);
    }
    if (options) g_options = options;
    auto r = g_writeHook.call<uintptr_t>(options, stream);
    if (swap) {
        WriteSize(options, w, h);
        logger::Info("Resolution: options saved with {}x{} (the size the file had; running at the test size {}x{})",
                     keepW, keepH, w, h);
    }
    if (fs >= 0 || vs >= 0) {
        PutToggle(options, 0x48, fs);
        PutToggle(options, 0x49, vs);
        logger::Info("Resolution: options saved with{}{} (what the file had; the probe's value is in effect)",
                     fs >= 0 ? std::format(" Fullscreen {}", keepFs) : std::string(),
                     vs >= 0 ? std::format(" VSync {}", keepVs) : std::string());
    }
    return r;
}

// ---- live change

void* App() {
    if (!g_appGlobal) return nullptr;
    __try {
        return *g_appGlobal;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The game's square pictures (smallfixlogic.h PictureSize) sized for the new screen height: the device reset that follows
// makes every render target again from the size its texture object holds (+0x58 / +0x5A, kind +0x50 = 4; 0x1407792E4).
// App +0x210: the inventory's picture (a target: its textures at +0x10 and +0x18); +0x218 / +0x220: the portal views
// (size +0x1D0 / +0x1D2, target +0x1C8, the viewport they are drawn with +0x1B8 / +0x1BC, set from the size once by the
// view's init 0x1409B598C: left at 1024 in a picture of 512, a portal showed the top left quarter of its view).
// Only where all of it still has one known size. Returns how many textures.
int ResizePictures(void* app, int size, int& old) {
    __try {
        auto* a = static_cast<uint8_t*>(app);
        auto at = [](void* p, size_t o) { return *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(p) + o); };
        uint8_t* views[2] = {at(a, 0x218), at(a, 0x220)};
        uint8_t* targets[3] = {at(a, 0x210), views[0] ? at(views[0], 0x1C8) : nullptr, views[1] ? at(views[1], 0x1C8) : nullptr};
        uint8_t* tex[6];
        for (int t = 0; t < 3; ++t)
            for (int i = 0; i < 2; ++i) {
                if (!targets[t]) return 0;
                uint8_t* x = tex[t * 2 + i] = at(targets[t], i ? 0x18 : 0x10);
                if (!x || *reinterpret_cast<int*>(x + 0x50) != 4) return 0;
                const int w = *reinterpret_cast<uint16_t*>(x + 0x58), h = *reinterpret_cast<uint16_t*>(x + 0x5A);
                if (w != h || w < 64 || w > 2048 || (w & (w - 1)) || (old && w != old)) return 0;
                old = w;
            }
        for (uint8_t* v : views)
            if (*reinterpret_cast<uint16_t*>(v + 0x1D0) != old || *reinterpret_cast<uint16_t*>(v + 0x1D2) != old ||
                *reinterpret_cast<int*>(v + 0x1B8) != old || *reinterpret_cast<int*>(v + 0x1BC) != old)
                return 0;
        if (old == size) return 6;
        for (uint8_t* x : tex) *reinterpret_cast<uint16_t*>(x + 0x58) = *reinterpret_cast<uint16_t*>(x + 0x5A) = static_cast<uint16_t>(size);
        for (uint8_t* v : views) {
            *reinterpret_cast<uint16_t*>(v + 0x1D0) = *reinterpret_cast<uint16_t*>(v + 0x1D2) = static_cast<uint16_t>(size);
            *reinterpret_cast<int*>(v + 0x1B8) = *reinterpret_cast<int*>(v + 0x1BC) = size;
        }
        return 6;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The same fields read back: n values into v (12 texture sides, then size and viewport of both views).
int ReadPictures(void* app, int (&v)[20]) {
    __try {
        auto at = [](void* p, size_t o) { return *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(p) + o); };
        uint8_t* views[2] = {at(app, 0x218), at(app, 0x220)};
        uint8_t* targets[3] = {at(app, 0x210), at(views[0], 0x1C8), at(views[1], 0x1C8)};
        int n = 0;
        for (uint8_t* t : targets)
            for (size_t o : {size_t{0x10}, size_t{0x18}})
                for (size_t side : {size_t{0x58}, size_t{0x5A}}) v[n++] = *reinterpret_cast<uint16_t*>(at(t, o) + side);
        for (uint8_t* w : views) {
            for (size_t o : {size_t{0x1D0}, size_t{0x1D2}}) v[n++] = *reinterpret_cast<uint16_t*>(w + o);
            for (size_t o : {size_t{0x1B8}, size_t{0x1BC}}) v[n++] = *reinterpret_cast<int*>(w + o);
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool CallSetSize(void* app, int w, int h) {
    __try {
        g_displaySetSize(app, static_cast<uint16_t>(w), static_cast<uint16_t>(h), 0, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall SetDisplayResolutionDetour(void* self, int w, int h) {
    int oldW = 0, oldH = 0;
    uint8_t* options = g_options.load();
    bool had = options && ReadSize(options, oldW, oldH);
    g_setResHook.call<void>(self, w, h);
    if (w < 640 || h < 480 || w > 16384 || h > 16384) return;
    if (g_probeCall) {
        if (g_keepW.load() == 0 && had && oldW > 0) {  // the probe's sizes are not saved: the file keeps this one
            g_keepW = oldW;
            g_keepH = oldH;
        }
    } else if (g_keepW.exchange(0) != 0) {
        g_keepH = 0;
        logger::Info("Resolution: {}x{} chosen in Options > Video: saved as usual from now on", w, h);
    }
    g_pendW = w;
    g_pendH = h;
    g_pendAt = timing::Seconds();
    g_requests.fetch_add(1);
}

// The options movie's Video calls (game thread): remember the movie (and the slider index for a resolution); the
// note is checked on its next draw.
bool OnExternal(void* root, const char* method, gfx::Value* args, unsigned n) {
    if (!root || !method || std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = args[0].Str();
    const char* fn = args[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0) return false;
    if (std::strcmp(fn, "setDisplayResolution") == 0 && n >= 4) {
        double index = -1;
        g_uiIndex = gfx::GetNumber(root, "_root.g_OptionLookup.resolution.sliderValue", index) ? static_cast<int>(index) : -1;
        g_uiApplied = false;
    } else if (std::strcmp(fn, "setOption") == 0) {
        const char* name = n >= 3 ? args[2].Str() : nullptr;
        if (!name || std::strcmp(name, "vsync") != 0) return false;
    } else if (std::strcmp(fn, "setDisplayFullscreen") != 0 && std::strcmp(fn, "queryGraphicsSettings") != 0) {
        return false;
    }
    g_uiRoot = root;
    g_uiDirty = true;
    return false;  // the game handles it as usual (and the hooks take it from there)
}

bool Toggle(void* root, const char* path, bool& v) {
    double d = 0;
    if (!gfx::GetNumber(root, path, d)) return false;
    v = d != 0;
    return true;
}

// The note: shown only while a pending change cannot apply live (the movie shows it when anything differs).
void CheckNote(void* root) {
    auto dm = fixes::displaymode::GetState();
    double slider = 0, cur = 0;
    bool fs = false, curFs = false, vs = false, curVs = false;
    bool resDiff = gfx::GetNumber(root, "_root.g_OptionLookup.resolution.sliderValue", slider) &&
                   gfx::GetNumber(root, "_root.g_CurrentResolution", cur) && static_cast<int>(slider) != static_cast<int>(cur);
    bool fsDiff = Toggle(root, "_root.g_OptionLookup.fullscreen.toggled", fs) &&
                  Toggle(root, "_root.g_CurrentFullscreen", curFs) && fs != curFs;
    bool vsDiff = Toggle(root, "_root.g_OptionLookup.vsync.toggled", vs) && Toggle(root, "_root.g_CurrentVSync", curVs) &&
                  vs != curVs;
    bool restart = (resDiff && (g_liveOff.load() || !g_setResAddr)) || (fsDiff && !dm.fullscreenLive) ||
                   (vsDiff && !dm.vsyncLive);
    gfx::SetBool(root, "_root.m_PageMC.m_OptionPane4.m_VideoRestartText._visible", restart);
}

// Draw listener: the options movie while it is up (game thread).
void OnDraw(void* root) {
    if (!root || root != g_uiRoot || GetCurrentThreadId() != g_gameThread.load()) return;
    bool told = false;
    if (g_uiApplied) {
        g_uiApplied = false;
        double slider = -1;
        if (g_uiIndex >= 0 && gfx::GetNumber(root, "_root.g_OptionLookup.resolution.sliderValue", slider) &&
            static_cast<int>(slider) == g_uiIndex) {  // else moved on meanwhile: a new size is coming
            bool set = gfx::SetNumber(root, "_root.g_CurrentResolution", g_uiIndex);
            told = true;
            logger::Info("Resolution: options screen told the resolution is current (index {}){}", g_uiIndex,
                         set ? "" : " - FAILED to set g_CurrentResolution");
        }
    }
    auto dm = fixes::displaymode::GetState();
    bool v = false;
    if (dm.fullscreenApplied != g_uiFsSeen) {
        g_uiFsSeen = dm.fullscreenApplied;
        if (dm.fullscreen >= 0 && Toggle(root, "_root.g_OptionLookup.fullscreen.toggled", v) && v == (dm.fullscreen == 1)) {
            gfx::SetBool(root, "_root.g_CurrentFullscreen", v);
            told = true;
            logger::Info("Resolution: options screen told Fullscreen {} is current", v ? "on" : "off");
        }
        g_uiDirty = true;
    }
    if (dm.vsyncApplied != g_uiVsSeen) {
        g_uiVsSeen = dm.vsyncApplied;
        if (dm.vsync >= 0 && Toggle(root, "_root.g_OptionLookup.vsync.toggled", v) && v == (dm.vsync == 1)) {
            gfx::SetBool(root, "_root.g_CurrentVSync", v);
            told = true;
            logger::Info("Resolution: options screen told VSync {} is current", v ? "on" : "off");
        }
        g_uiDirty = true;
    }
    if (told) {
        gfx::Call(root, "_root.UpdateApplyDisplayChanges");
        g_uiDirty = true;
    }
    if (g_uiDirty) {
        g_uiDirty = false;
        CheckNote(root);
    }
}

void OnTick() {
    g_gameThread = GetCurrentThreadId();
    double now = timing::Seconds();
    unsigned bw = 0, bh = 0;
    d3d9hook::BackBufferSize(bw, bh);
    if (g_sentW > 0) {
        if (static_cast<int>(bw) == g_sentW && static_cast<int>(bh) == g_sentH) {
            logger::Info("Resolution: now {}x{} (device reset after {:.2f} s; UI re-init: {} movie controls laid out, "
                         "{} without a loaded movie skipped, {} faults)",
                         bw, bh, now - g_sentAt, g_reInitRun.load(), g_reInitSkipped.load(), g_reInitFaults.load());
            g_resets.fetch_add(1);
            g_lastW = g_sentW;
            g_lastH = g_sentH;
            g_sentW = g_sentH = 0;
            g_liveW = g_liveH = 0;
            g_uiApplied = true;
        } else if (now - g_sentAt > kResetWait) {
            logger::Info("Resolution: asked the game for {}x{} {:.0f} s ago, the back buffer is still {}x{} (exclusive "
                         "fullscreen without that display mode, or the game did not apply it)",
                         g_sentW, g_sentH, kResetWait, bw, bh);
            g_lastW = static_cast<int>(bw);
            g_lastH = static_cast<int>(bh);
            g_sentW = g_sentH = 0;
            g_liveW = g_liveH = 0;
        }
    }
    // The last frame a level load was up (also without a pending change: a change asked for soon after waits).
    static double loadEnd = -1e9;
    const char* win = gamestate::ActiveWindowName();
    const bool loading = framelimiter::Loading() || (win && std::strstr(win, "loadingscreen"));
    if (loading) loadEnd = now;
    if (g_pendW <= 0 || now - g_pendAt < kSettle || g_sentW > 0) return;
    // Not while a level loads: the game creates the new level's textures then, and a device reset in the middle of
    // that crashed it (0x1409E553F, 2026-12-18: a change asked for just before a fast travel, applied 0.7 s into its
    // loading screen). It waits for the load to end.
    if (loading) {
        if (!g_waitLogged) logger::Info("Resolution: {}x{} waits for the level load to end", g_pendW, g_pendH);
        g_waitLogged = true;
        return;
    }
    // Nor right after one: the area goes on creating its resources after the loading screen (2026-12-20, regression:
    // a change 8 s after a fast travel's loading screen closed crashed at 0x1409E553F the same way).
    if (now - loadEnd < kAfterLoad) {
        static double logged = -1;
        if (logged != loadEnd) logger::Info("Resolution: {}x{} waits until {:.0f} s after the level load", g_pendW, g_pendH, kAfterLoad);
        logged = loadEnd;
        return;
    }
    g_waitLogged = false;
    if (g_liveOff.load()) {
        logger::Info("Resolution: {}x{} applies at the next start (live changes are off after a fault)", g_pendW, g_pendH);
        g_pendW = g_pendH = 0;
        return;
    }
    int w = g_pendW, h = g_pendH;
    g_pendW = g_pendH = 0;
    if (static_cast<int>(bw) == w && static_cast<int>(bh) == h) {
        g_uiApplied = true;  // back to the current size: nothing to reset
        return;
    }
    void* app = App();
    g_liveH = h;  // before the call: the reset may come inside it
    g_liveW = w;
    if (!app || !CallSetSize(app, w, h)) {
        g_liveW = g_liveH = 0;
        logger::Info("Resolution: could not hand {}x{} to the game (app {}), it applies at the next start", w, h, app);
        return;
    }
    logger::Info("Resolution: applying {}x{} now (was {}x{})", w, h, bw, bh);
    int old = 0;
    const int size = smallfix::PictureSize(h), n = ResizePictures(app, size, old);
    if (n <= 0)
        logger::Info("Resolution: the inventory's and portals' pictures were not recognised ({}), they keep their size", n);
    else if (old != size)
        logger::Info("Resolution: the inventory's Death and the portal views are drawn at {0}x{0} now (was {1}x{1})", size, old);
    g_sentW = w;
    g_sentH = h;
    g_sentAt = now;
}

// ---- UI re-init after a size change (see the top)

using ReInit_t = void(__fastcall*)(void*);

void** Vtbl(void* p) { return *reinterpret_cast<void***>(p); }

// The control's movie is loaded (never loads it). Controls with another getter (they take their parent control's
// movie, +0x18) count as loaded when that parent's is.
bool MovieLoaded(uint8_t* ctl) {
    __try {
        for (int depth = 0; ctl && depth < 4; ++depth) {
            if (reinterpret_cast<uintptr_t>(Vtbl(ctl)[0x358 / 8]) == g_movieGetter)
                return ctl[0x17A] != 0 && *reinterpret_cast<void**>(ctl + 0x188) != nullptr;
            ctl = *reinterpret_cast<uint8_t**>(ctl + 0x18);
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void NoteFault(const char* where, void* ctl) {
    g_reInitFaults.fetch_add(1);
    if (!g_liveOff.exchange(true))
        logger::Info("Resolution: fault in the game's UI re-init ({}, control {}) after a size change: abandoned; live "
                     "resolution changes are off for this session (restart to apply)",
                     where, ctl);
}

bool GuardedCall(ReInit_t fn, void* ctl) {
    __try {
        fn(ctl);
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

void __fastcall ControlReInitDetour(void* ctl) {
    if (!GuardedCall(g_ctlReInitHook.original<ReInit_t>(), ctl)) NoteFault("onReInit", ctl);
}

void __fastcall MovieReInitDetour(void* ctl) {
    if (!ctl) return;
    if (!MovieLoaded(static_cast<uint8_t*>(ctl))) {  // screen rectangle only (the game's first step)
        g_reInitSkipped.fetch_add(1);
        if (!GuardedCall(reinterpret_cast<ReInit_t>(Vtbl(ctl)[0x318 / 8]), ctl)) NoteFault("layout", ctl);
        return;
    }
    g_reInitRun.fetch_add(1);
    if (!GuardedCall(g_movieReInitHook.original<ReInit_t>(), ctl)) NoteFault("movie", ctl);
}

void InstallLive() {
    uintptr_t setRes = memory::Resolve(patches::kSetDisplayResolution);
    uintptr_t setSize = memory::Resolve(patches::kDisplaySetSize);
    uintptr_t write = memory::Resolve(patches::kOptionsWrite);
    if (write) {
        hooks::Inline(g_writeHook, reinterpret_cast<void*>(write), reinterpret_cast<void*>(&OptionsWriteDetour));
        if (!g_writeHook) logger::Write("Resolution: failed to hook the options writer (a test size could be saved)");
    }
    if (!setRes || !setSize) {
        logger::Write("Resolution: setDisplayResolution / display size setter not found: resolution changes need a restart");
        return;
    }
    // The UI re-init the size change runs: without these hooks a live change crashes (see the top), so no live
    // change without them.
    uintptr_t ctlReInit = memory::Resolve(patches::kUiControlReInit);
    uintptr_t movieReInit = memory::Resolve(patches::kUiMovieReInit);
    g_movieGetter = memory::Resolve(patches::kUiMovieGetter);
    if (ctlReInit && movieReInit && g_movieGetter) {
        hooks::Inline(g_ctlReInitHook, reinterpret_cast<void*>(ctlReInit), reinterpret_cast<void*>(&ControlReInitDetour));
        hooks::Inline(g_movieReInitHook, reinterpret_cast<void*>(movieReInit), reinterpret_cast<void*>(&MovieReInitDetour));
    }
    if (!g_ctlReInitHook || !g_movieReInitHook) {
        logger::Write("Resolution: UI re-init hooks missing: resolution changes need a restart (as in the game)");
        return;
    }
    g_appGlobal = reinterpret_cast<void**>(memory::RelTarget(setRes + 0xF, 3, 7));  // mov rcx, [rip+disp]
    g_displaySetSize = reinterpret_cast<DisplaySetSize_t>(setSize);
    hooks::Inline(g_setResHook, reinterpret_cast<void*>(setRes), reinterpret_cast<void*>(&SetDisplayResolutionDetour));
    if (!g_setResHook) {
        logger::Write("Resolution: failed to hook setDisplayResolution: resolution changes need a restart");
        return;
    }
    g_setResAddr = setRes;
    fixes::framelimiter::AddTickListener(&OnTick);
    gfx::Install();  // Invoke (the options movie's UpdateApplyDisplayChanges)
    if (gfx::InstallExternal()) gfx::AddExternalFilter(&OnExternal);
    fixes::hud::AddDrawListener(&OnDraw);
    logger::Write("Resolution: Options > Video resolution applies live");
}
}  // namespace

// The game doesn't say that it knows display scaling, so Windows gave it scaled screen sizes: 3840x1080 for a 7680x2160 monitor at 200 %.
// DXVK switches that off for the whole process when it starts, right after the window got such a size: the window then covered a quarter of the
// screen until the next resolution change. Said before the game asks for any size, everything is in real pixels from the start.
void RealPixels() {
    using Set_t = BOOL(WINAPI*)(HANDLE);
    HMODULE user = GetModuleHandleW(L"user32.dll");
    const auto set = user ? reinterpret_cast<Set_t>(GetProcAddress(user, "SetProcessDpiAwarenessContext")) : nullptr;  // Windows 10 1703
    const HANDLE perMonitor = reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-3));  // each monitor's own pixels; frames as AdjustWindowRect sizes them
    if (!set || !set(perMonitor)) SetProcessDPIAware();
}

void InstallEarly(const std::wstring& gameDir) {
    logger::Info("Display: the main screen is {}x{} in real pixels", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    if (std::wstring path = FindOptionsFile(gameDir); !path.empty()) {
        std::vector<uint8_t> data;
        FileResolution r = ReadBytes(path, data) ? ParseOptions(data.data(), data.size()) : FileResolution{};
        if (r.ok) {
            g_fileW = g_wantW = r.width;
            g_fileH = g_wantH = r.height;
            g_fileFs = r.fullscreen ? 1 : 0;
            g_fileVs = r.vsync ? 1 : 0;
            g_source = L"the options file " + path;
            logger::Info("Resolution: options file {}: {}x{}, fullscreen {}, vsync {} (version {})", Narrow(path), r.width,
                         r.height, r.fullscreen ? 1 : 0, r.vsync ? 1 : 0, r.version);
        } else {
            logger::Info("Resolution: options file {} not understood ({} bytes), the game starts at its own size",
                         Narrow(path), data.size());
        }
    } else {
        logger::Write("Resolution: no options file found (first start?), the game starts at its own size");
    }
    int w = 0, h = 0;
    if (TestOverride(gameDir, w, h)) {
        g_wantW = w, g_wantH = h;
        g_testOverride = true;
        g_source = L"a test flag file (DS2Fix_restest / DS2Fix_minimaptest res=)";
        if (g_fileW > 0 && (g_fileW != w || g_fileH != h)) {
            g_keepW = g_fileW;  // the file keeps its size (see the top)
            g_keepH = g_fileH;
        }
    }
    // Also with no size to apply: the startup hook finds the options object for the options writer hook.
    iat::Hook("steam_api64.dll", "SteamAPI_Init", reinterpret_cast<void*>(&HookSteamAPI_Init), g_SteamAPI_Init);
    if (!g_SteamAPI_Init) logger::Write("Resolution: steam_api64.dll!SteamAPI_Init import not found (hooked late)");
}

std::wstring OptionsFile(const std::wstring& gameDir) { return FindOptionsFile(gameDir); }

void Install() {
    InstallHook();  // no-op if SteamAPI_Init did it; else as early as we can (maybe too late)
    InstallLive();
}

void* OptionsObject() { return g_options.load(); }

bool StartupInfo(int& gameW, int& gameH, int& wantW, int& wantH, bool& applied) {
    gameW = g_gameW, gameH = g_gameH, wantW = g_wantW, wantH = g_wantH, applied = g_applied;
    return g_gameW > 0;
}

bool ProbeSetResolution(int w, int h, double later) {
    if (!g_setResAddr || GetCurrentThreadId() != g_gameThread.load()) return false;
    g_probeCall = true;
    reinterpret_cast<SetDisplayResolution_t>(g_setResAddr)(nullptr, w, h);  // through the hook, like the movie's call
    g_probeCall = false;
    if (later > 0 && g_pendW > 0) g_pendAt += later;
    return true;
}

bool PicturesFit(int screenH, std::string& text) {
    void* app = App();
    int v[20] = {};
    const int n = app ? ReadPictures(app, v) : 0, want = smallfix::PictureSize(screenH);
    int wrong = 0;
    for (int i = 0; i < n; ++i) wrong += v[i] != want;
    text = std::format("pictures {} (want {}, {} of {} values differ)", n ? v[0] : 0, want, wrong, n);
    return n == 20 && wrong == 0;
}

bool LiveTarget(int& w, int& h) {
    w = g_liveW.load();
    h = g_liveH.load();
    return w > 0 && h > 0;
}

LiveInfo GetLiveInfo() {
    LiveInfo i;
    i.available = g_setResAddr != 0;
    i.requests = g_requests.load();
    i.resets = g_resets.load();
    i.lastW = g_lastW.load();
    i.lastH = g_lastH.load();
    i.keepW = g_keepW.load();
    i.keepH = g_keepH.load();
    return i;
}
}  // namespace fixes::resolution
