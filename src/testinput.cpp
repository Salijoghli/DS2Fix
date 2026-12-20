// Test input layer (see testinput.h; the pure parts in testinputlogic.h).
//
// How the game reads input (Darksiders2.exe), and what each piece here answers:
//   - Keyboard and mouse: Raw Input. The window procedure (0x1400A19E4) handles WM_INPUT (0x1400A1CD7) only while
//     GetForegroundWindow is its window, then the input system (0x1407450B4) only while GetFocus is its window, and
//     reads the event with GetRawInputData. So a test event is a WM_INPUT posted to the window with a made-up handle
//     that DS2Fix's GetRawInputData hook (input.cpp) answers from a ring of events; GetForegroundWindow / GetFocus
//     answer with the game's window while it is in the background. DefWindowProcA never sees the made-up handle.
//   - Left / right Shift, Ctrl, Alt: the key handler (0x140751B38) asks GetAsyncKeyState which side is down: the
//     test key state answers.
//   - The pointer in the game's menus: GetCursorPos (0x140752660, only while GetFocus is its window), the cursor
//     recentred in gameplay with SetCursorPos (0x140752700): both use the test cursor while in the background.
//   - Text: WM_CHAR (the game's handler, DS2Fix's text entry and menu). The layer posts WM_KEYDOWN / WM_KEYUP like
//     Windows' legacy messages and the WM_CHAR itself (ToUnicodeEx with the test key state); TranslateMessage skips
//     the key messages it posted (lParam bit 25), so no second WM_CHAR comes. No legacy mouse messages: nothing reads
//     them (the window procedure and its subclass 0x140DA43A0 ignore them; DS2Fix's menu takes raw input).
//   - Pads: XInput; the virtual pad (input::SetFakePad, swingtest) is not blanked by input.cpp in the background.
//   - DirectInput: not used by this build of the game (no device is created), so nothing to answer there.

#include "testinput.h"

#include <d3d9.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <shlobj.h>

#include <atomic>
#include <cstring>
#include <format>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

#include "gfxmetrics.h"
#include "iat.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "testinputlogic.h"

namespace testinput {
namespace {
namespace tl = testinputlogic;

std::atomic<bool> g_active{false};
std::atomic<bool> g_padPlugged{false};  // DS2Fix_padtest: the virtual pad is in (InstallPad)
std::atomic<HWND> g_window{nullptr};  // the game's main window (first top-level window it creates)
UINT g_toolMsg = 0;                   // "DS2Fix.TestInput"

using CreateWindowExA_t = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
using HwndFn_t = HWND(WINAPI*)();
using SetFocus_t = HWND(WINAPI*)(HWND);
using SetForegroundWindow_t = BOOL(WINAPI*)(HWND);
using ShowWindow_t = BOOL(WINAPI*)(HWND, int);
using SetWindowPos_t = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);
using GetAsyncKeyState_t = SHORT(WINAPI*)(int);
using GetCursorPos_t = BOOL(WINAPI*)(LPPOINT);
using SetCursorPos_t = BOOL(WINAPI*)(int, int);
using TranslateMessage_t = BOOL(WINAPI*)(const MSG*);
using DefWindowProcA_t = LRESULT(WINAPI*)(HWND, UINT, WPARAM, LPARAM);

CreateWindowExA_t g_CreateWindowExA;
HwndFn_t g_GetForegroundWindow, g_GetFocus;
SetFocus_t g_SetFocus;
SetForegroundWindow_t g_SetForegroundWindow;
ShowWindow_t g_ShowWindow;
SetWindowPos_t g_SetWindowPos;
GetAsyncKeyState_t g_GetAsyncKeyState;
GetCursorPos_t g_GetCursorPos;
SetCursorPos_t g_SetCursorPos;
TranslateMessage_t g_TranslateMessage;
DefWindowProcA_t g_DefWindowProcA;

std::atomic<uint8_t> g_down[256] = {};  // the test key state (1 = down)
std::atomic<int> g_cx{0}, g_cy{0};      // the test cursor (screen pixels)
std::atomic<bool> g_cursorSet{false};
std::atomic<uint32_t> g_sent{0}, g_fromTools{0};
std::atomic<bool> g_noWindowLogged{false}, g_shownLogged{false}, g_focusLogged{false};

// ---- the ring of raw events the posted WM_INPUTs point at
constexpr uint64_t kFakeTag = 0x7E57000000000000ull;  // high bits of a made-up handle ("TEST")
constexpr uint64_t kFakeMask = 0xFFFF000000000000ull;
constexpr uint32_t kRing = 512;
struct Slot {
    uint32_t seq = 0;
    RAWINPUT raw{};
};
std::mutex g_ringMx;
Slot g_ring[kRing];
uint32_t g_seq = 0;

HRAWINPUT Store(const RAWINPUT& raw) {
    std::lock_guard lock(g_ringMx);
    uint32_t seq = ++g_seq;
    if (seq == 0) seq = ++g_seq;
    Slot& s = g_ring[seq % kRing];
    s.seq = seq;
    s.raw = raw;
    return reinterpret_cast<HRAWINPUT>(kFakeTag | seq);
}

bool ForegroundNow() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);  // DS2Fix's import: the real one
    return pid == GetCurrentProcessId();
}

bool Background() { return g_active.load(std::memory_order_relaxed) && g_window.load() && !ForegroundNow(); }

tl::Rect ClientScreenRect() {
    tl::Rect r;
    HWND w = g_window.load();
    RECT c{};
    if (!w || !GetClientRect(w, &c)) return r;  // DS2Fix's import: the real client area
    POINT o{0, 0};
    ClientToScreen(w, &o);
    r = {o.x, o.y, o.x + c.right, o.y + c.bottom};
    return r;
}

void EnsureCursor() {
    if (g_cursorSet.load()) return;
    tl::Rect r = ClientScreenRect();
    if (r.Empty()) return;
    g_cx = (r.left + r.right) / 2;
    g_cy = (r.top + r.bottom) / 2;
    g_cursorSet = true;
}

bool RealGetCursorPos(POINT& p) { return (g_GetCursorPos ? g_GetCursorPos(&p) : GetCursorPos(&p)) != FALSE; }
BOOL RealSetCursorPos(int x, int y) { return g_SetCursorPos ? g_SetCursorPos(x, y) : SetCursorPos(x, y); }

void SetDown(int vk, bool down) { g_down[vk & 0xFF].store(down ? 1 : 0, std::memory_order_relaxed); }
bool Down(int vk) { return g_down[vk & 0xFF].load(std::memory_order_relaxed) != 0; }

bool Post(UINT msg, WPARAM wp, LPARAM lp) {
    HWND w = g_window.load();
    if (!w) {
        if (!g_noWindowLogged.exchange(true)) logger::Write("TestInput: input before the game window exists: dropped");
        return false;
    }
    return PostMessageW(w, msg, wp, lp) != FALSE;
}

bool SendKey(const KEYBDINPUT& ki) {
    tl::Key k = tl::FromKeybd(ki.wVk, ki.wScan, ki.dwFlags, [](unsigned s) { return MapVirtualKeyW(s, MAPVK_VSC_TO_VK_EX); },
                              [](unsigned vk) { return MapVirtualKeyW(vk, MAPVK_VK_TO_VSC); });
    if (k.unicode) return k.up || Post(WM_CHAR, k.ch, 1);
    if (!k.vk) return false;
    bool altHeld = Down(tl::kVkLMenu) || Down(tl::kVkRMenu);
    bool wasDown = Down(k.vk);
    SetDown(k.vk, !k.up);
    if (k.rawVk != k.vk) {  // either side of a modifier
        int l = k.rawVk == tl::kVkShift ? tl::kVkLShift : k.rawVk == tl::kVkControl ? tl::kVkLControl : tl::kVkLMenu;
        SetDown(k.rawVk, Down(l) || Down(l + 1));
    }
    RAWINPUT raw{};
    raw.header.dwType = RIM_TYPEKEYBOARD;
    raw.header.dwSize = sizeof(RAWINPUTHEADER) + sizeof(RAWKEYBOARD);
    raw.header.wParam = RIM_INPUT;
    raw.data.keyboard.MakeCode = k.make;
    raw.data.keyboard.Flags = k.riFlags;
    raw.data.keyboard.VKey = k.rawVk;
    raw.data.keyboard.Message = tl::KeyMessage(k, altHeld);
    raw.data.keyboard.ExtraInformation = static_cast<ULONG>(ki.dwExtraInfo);
    bool ok = Post(WM_INPUT, RIM_INPUT, reinterpret_cast<LPARAM>(Store(raw)));
    uint32_t lp = tl::KeyMessageLParam(k, altHeld, wasDown);
    ok &= Post(raw.data.keyboard.Message, k.rawVk, static_cast<LPARAM>(lp));
    // TranslateMessage's part: the character(s) of a key press, from the test key state (no Alt: WM_SYSCHAR, unused).
    if (!k.up && !altHeld && k.vk != tl::kVkLMenu && k.vk != tl::kVkRMenu) {
        BYTE state[256] = {};
        for (int i = 0; i < 256; ++i) state[i] = Down(i) ? 0x80 : 0;
        wchar_t buf[4] = {};
        int n = ToUnicodeEx(k.vk, k.make, state, buf, 4, 0x4 /* keep the keyboard state */, GetKeyboardLayout(0));
        for (int i = 0; i < n && i < 4; ++i) Post(WM_CHAR, buf[i], static_cast<LPARAM>(lp & ~tl::kTestKeyMarker));
    }
    return ok;
}

bool SendMouse(const MOUSEINPUT& mi) {
    RAWINPUT raw{};
    raw.header.dwType = RIM_TYPEMOUSE;
    raw.header.dwSize = sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE);
    raw.header.wParam = RIM_INPUT;
    auto& m = raw.data.mouse;
    m.ulExtraInformation = static_cast<ULONG>(mi.dwExtraInfo);
    bool moved = false;
    if (mi.dwFlags & tl::kMouseMove) {
        EnsureCursor();
        int x = g_cx, y = g_cy;
        if (mi.dwFlags & tl::kMouseAbsolute) {
            bool virt = (mi.dwFlags & tl::kMouseVirtualDesk) != 0;
            int ox = virt ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0, oy = virt ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0;
            int w = GetSystemMetrics(virt ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
            int h = GetSystemMetrics(virt ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
            x = tl::FromNormalized(mi.dx, ox, w);
            y = tl::FromNormalized(mi.dy, oy, h);
            m.usFlags = MOUSE_MOVE_ABSOLUTE | (virt ? MOUSE_VIRTUAL_DESKTOP : 0);
        } else {
            x += mi.dx;
            y += mi.dy;
            m.usFlags = MOUSE_MOVE_RELATIVE;
        }
        m.lLastX = mi.dx;
        m.lLastY = mi.dy;
        tl::ClampToRect(x, y, ClientScreenRect());
        g_cx = x;
        g_cy = y;
        moved = true;
        if (ForegroundNow()) RealSetCursorPos(x, y);  // the game reads the Windows cursor while in front
    }
    m.usButtonFlags = tl::RawButtons(mi.dwFlags, mi.mouseData);
    if (m.usButtonFlags & (tl::kRiWheel | tl::kRiHWheel)) m.usButtonData = static_cast<USHORT>(mi.mouseData);
    tl::ButtonChanges(m.usButtonFlags, [](int vk, bool down) { SetDown(vk, down); });
    if (!moved && !m.usButtonFlags) return false;
    return Post(WM_INPUT, RIM_INPUT, reinterpret_cast<LPARAM>(Store(raw)));
}

// ---- screenshots: the back buffer after DS2Fix's overlay was drawn
std::mutex g_shotMx;
std::vector<uint32_t> g_shotIds;

std::wstring ShotDir() {
    wchar_t buf[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf))) return L"";
    std::wstring d = std::wstring(buf) + L"\\DS2Fix test shots\\";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}

struct CapCtx {
    IDirect3DDevice9* dev;
    gfxmetrics::Image* out;
    const char* error;
};

void DoCapture(void* p) {
    auto& c = *static_cast<CapCtx*>(p);
    IDirect3DSurface9 *back = nullptr, *resolved = nullptr, *sys = nullptr;
    D3DSURFACE_DESC d{};
    auto release = [&] {
        if (sys) sys->Release();
        if (resolved) resolved->Release();
        if (back) back->Release();
    };
    if (FAILED(c.dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back || FAILED(back->GetDesc(&d))) {
        c.error = "no back buffer";
        return release();
    }
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        c.error = "back buffer format not 8-bit RGB";
        return release();
    }
    IDirect3DSurface9* src = back;
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(c.dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) ||
            FAILED(c.dev->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE))) {
            c.error = "resolve";
            return release();
        }
        src = resolved;
    }
    if (FAILED(c.dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
        FAILED(c.dev->GetRenderTargetData(src, sys))) {
        c.error = "GetRenderTargetData";
        return release();
    }
    D3DLOCKED_RECT r;
    if (FAILED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        c.error = "LockRect";
        return release();
    }
    int w = static_cast<int>(d.Width), h = static_cast<int>(d.Height);
    *c.out = gfxmetrics::CropBgra(static_cast<const uint8_t*>(r.pBits), r.Pitch, w, h, 0, 0, w, h);
    sys->UnlockRect();
    release();
}

bool Guard(void (*fn)(void*), void* p) {
    __try {
        fn(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void AfterDraw(IDirect3DDevice9* dev) {
    std::vector<uint32_t> ids;
    {
        std::lock_guard lock(g_shotMx);
        if (g_shotIds.empty()) return;
        ids.swap(g_shotIds);
    }
    gfxmetrics::Image img;
    CapCtx ctx{dev, &img, nullptr};
    if (!Guard(DoCapture, &ctx)) ctx.error = "exception during capture";
    if (ctx.error || img.empty()) {
        logger::Info("TestInput: screenshot failed: {}", ctx.error ? ctx.error : "empty picture");
        return;
    }
    // Encoding and writing take longer than a frame: off the render thread.
    std::thread([img = std::move(img), ids = std::move(ids)] {
        auto bytes = gfxmetrics::EncodeBmp(img);
        std::wstring dir = ShotDir();
        for (uint32_t id : ids) {
            std::wstring path = dir + std::to_wstring(id) + L".bmp", tmp = path + L".tmp";
            {
                std::ofstream f(tmp, std::ios::binary);
                f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            }
            MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }).detach();
}

// ---- the game's imports (test session only)
// The game creates its window visible (WS_VISIBLE), and Windows activates a new process's first visible window when the
// launch gave it the right to (seen: the game in front from its first frame). So in a test session the main window is
// created hidden and shown here without activation, behind the other windows.
HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent,
                                HMENU menu, HINSTANCE inst, LPVOID param) {
    bool main = Active() && !g_window.load() && !parent && !(style & WS_CHILD);
    bool visible = (style & WS_VISIBLE) != 0;
    HWND hwnd = g_CreateWindowExA(ex, cls, title, main ? style & ~WS_VISIBLE : style, x, y, w, h, parent, menu, inst, param);
    HWND none = nullptr;
    if (hwnd && main && g_window.compare_exchange_strong(none, hwnd)) {
        if (visible) {
            g_ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            g_SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        logger::Info("TestInput: game window {:#x}{}", reinterpret_cast<uintptr_t>(hwnd),
                     visible ? " created hidden, shown without taking the focus, behind the other windows" : "");
    }
    return hwnd;
}

HWND WINAPI HookGetForegroundWindow() { return Background() ? g_window.load() : g_GetForegroundWindow(); }
HWND WINAPI HookGetFocus() { return Background() ? g_window.load() : g_GetFocus(); }

void NoteFocusRefused(const char* what) {
    if (!g_focusLogged.exchange(true))
        logger::Info("TestInput: the game asked for the focus ({}) while in the background: not given (logged once)", what);
}

HWND WINAPI HookSetFocus(HWND h) {
    if (Background()) {
        NoteFocusRefused("SetFocus");
        return g_window.load();
    }
    return g_SetFocus(h);
}

BOOL WINAPI HookSetForegroundWindow(HWND h) {
    if (Background()) {
        NoteFocusRefused("SetForegroundWindow");
        return FALSE;
    }
    return g_SetForegroundWindow(h);
}

BOOL WINAPI HookShowWindow(HWND h, int cmd) {
    if (!Active() || !h || h != g_window.load() || ForegroundNow()) return g_ShowWindow(h, cmd);
    int was = cmd;
    if (cmd == SW_SHOW) cmd = SW_SHOWNA;
    else if (cmd == SW_SHOWNORMAL || cmd == SW_SHOWMAXIMIZED || cmd == SW_RESTORE || cmd == SW_SHOWDEFAULT) cmd = SW_SHOWNOACTIVATE;
    BOOL r = g_ShowWindow(h, cmd);
    if (cmd != was && IsWindowVisible(h) && !g_shownLogged.exchange(true)) {
        g_SetWindowPos(h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        logger::Info("TestInput: game window shown without taking the focus (ShowWindow {} -> {}), behind the other windows",
                     was, cmd);
    }
    return r;
}

BOOL WINAPI HookSetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT flags) {
    if (Active() && h && h == g_window.load() && !ForegroundNow()) flags |= SWP_NOACTIVATE | SWP_NOZORDER;
    return g_SetWindowPos(h, after, x, y, cx, cy, flags);
}

SHORT WINAPI HookGetAsyncKeyState(int vk) {
    if (!Active()) return g_GetAsyncKeyState(vk);
    SHORT r = ForegroundNow() ? g_GetAsyncKeyState(vk) : 0;
    if (Down(vk)) r = static_cast<SHORT>(r | 0x8000);
    return r;
}

BOOL WINAPI HookGetCursorPos(LPPOINT p) { return p ? (CursorPos(*p) ? TRUE : FALSE) : g_GetCursorPos(p); }

BOOL WINAPI HookSetCursorPos(int x, int y) {
    MoveCursor(x, y);
    return TRUE;
}

BOOL WINAPI HookTranslateMessage(const MSG* m) {
    if (Active() && m && m->message >= WM_KEYDOWN && m->message <= WM_SYSKEYUP && (static_cast<uint64_t>(m->lParam) & tl::kTestKeyMarker))
        return FALSE;  // posted by the layer with its WM_CHAR
    return g_TranslateMessage(m);
}

LRESULT WINAPI HookDefWindowProcA(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT && IsFake(reinterpret_cast<HRAWINPUT>(lp))) return 0;
    return g_DefWindowProcA(h, msg, wp, lp);
}

template <class T>
bool HookImport(const char* fn, void* replacement, T& original) {
    iat::Hook("USER32.dll", fn, replacement, original);
    if (!original) logger::Info("TestInput: import USER32.dll!{} not found", fn);
    return original != nullptr;
}

// ---- sound: a test game is muted (2026-12-10: background test games must make no sound). The game's own
// audio session (this process's default session) is muted through the Windows audio session API, not through the
// game's options, so the player's settings are untouched. Windows remembers an app's session volume / mute between
// runs, so a marker file in the test shots folder says "muted by a test"; the next launch without a test session
// (a player launch) unmutes the session and deletes the marker, also after a test game crashed.
bool SetSessionMute(bool mute) {
    bool ok = false;
    HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                   reinterpret_cast<void**>(&en)))) {
        IMMDevice* dev = nullptr;
        if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev))) {
            IAudioSessionManager* mgr = nullptr;
            if (SUCCEEDED(dev->Activate(__uuidof(IAudioSessionManager), CLSCTX_ALL, nullptr,
                                        reinterpret_cast<void**>(&mgr)))) {
                ISimpleAudioVolume* vol = nullptr;
                if (SUCCEEDED(mgr->GetSimpleAudioVolume(nullptr, FALSE, &vol))) {
                    ok = SUCCEEDED(vol->SetMute(mute ? TRUE : FALSE, nullptr));
                    vol->Release();
                }
                mgr->Release();
            }
            dev->Release();
        }
        en->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return ok;
}

std::wstring MuteMarker() {
    wchar_t buf[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf))) return L"";
    std::wstring d = std::wstring(buf) + L"\\DS2Fix test shots\\";
    CreateDirectoryW(d.c_str(), nullptr);
    return d + L"muted_by_test";
}

// Test session: mute now and again for the first minute (the game opens its audio a few seconds after start; muting
// the default session before that still applies, the repeats cover a device change).
void MuteForTest() {
    std::thread([] {
        if (std::wstring m = MuteMarker(); !m.empty()) {
            if (HANDLE h = CreateFileW(m.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
                h != INVALID_HANDLE_VALUE)
                CloseHandle(h);
        }
        bool logged = false;
        for (int i = 0; i < 30; ++i) {
            bool ok = SetSessionMute(true);
            if (!logged) {
                logger::Write(ok ? "TestInput: game sound muted (test session; the next player launch unmutes it)"
                                 : "TestInput: could not mute the game sound yet");
                logged = ok;
            }
            Sleep(2000);
        }
    }).detach();
}
}  // namespace

// A launch without a test session: undo a test's mute (marker present) once.
void UnmuteAfterTest() {
    std::wstring m = MuteMarker();
    if (m.empty() || GetFileAttributesW(m.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::thread([m] {
        bool ok = SetSessionMute(false);
        if (ok) DeleteFileW(m.c_str());
        logger::Write(ok ? "TestInput: game sound unmuted (a test game had muted it)"
                         : "TestInput: could not unmute the game sound after a test (Windows volume mixer: unmute Darksiders II)");
    }).detach();
}

namespace {
void NoPowerThrottling() {
    PROCESS_POWER_THROTTLING_STATE s{};
    s.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    s.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    s.StateMask = 0;  // throttling off
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof(s));
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((gameDir + L"DS2Fix_*test").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && tl::IsProbeFlag(fd.cFileName)) flag = fd.cFileName;
        } while (flag.empty() && FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (flag.empty()) {
        UnmuteAfterTest();
        return;
    }
    MuteForTest();
    g_toolMsg = RegisterWindowMessageW(L"DS2Fix.TestInput");
    bool ok = HookImport("CreateWindowExA", reinterpret_cast<void*>(&HookCreateWindowExA), g_CreateWindowExA);
    ok &= HookImport("GetForegroundWindow", reinterpret_cast<void*>(&HookGetForegroundWindow), g_GetForegroundWindow);
    ok &= HookImport("GetFocus", reinterpret_cast<void*>(&HookGetFocus), g_GetFocus);
    ok &= HookImport("SetFocus", reinterpret_cast<void*>(&HookSetFocus), g_SetFocus);
    ok &= HookImport("SetForegroundWindow", reinterpret_cast<void*>(&HookSetForegroundWindow), g_SetForegroundWindow);
    ok &= HookImport("ShowWindow", reinterpret_cast<void*>(&HookShowWindow), g_ShowWindow);
    ok &= HookImport("SetWindowPos", reinterpret_cast<void*>(&HookSetWindowPos), g_SetWindowPos);
    ok &= HookImport("GetAsyncKeyState", reinterpret_cast<void*>(&HookGetAsyncKeyState), g_GetAsyncKeyState);
    ok &= HookImport("GetCursorPos", reinterpret_cast<void*>(&HookGetCursorPos), g_GetCursorPos);
    ok &= HookImport("SetCursorPos", reinterpret_cast<void*>(&HookSetCursorPos), g_SetCursorPos);
    ok &= HookImport("TranslateMessage", reinterpret_cast<void*>(&HookTranslateMessage), g_TranslateMessage);
    ok &= HookImport("DefWindowProcA", reinterpret_cast<void*>(&HookDefWindowProcA), g_DefWindowProcA);
    if (!g_CreateWindowExA || !g_GetForegroundWindow || !g_GetFocus || !g_SetFocus || !g_SetForegroundWindow ||
        !g_ShowWindow || !g_SetWindowPos || !g_GetAsyncKeyState || !g_GetCursorPos || !g_SetCursorPos ||
        !g_TranslateMessage || !g_DefWindowProcA) {
        logger::Write("TestInput: NOT installed (an import is missing); probes send real input (the game must be in front)");
        return;  // hooks already in place pass everything through while g_active is false (Background() is false)
    }
    NoPowerThrottling();
    menu::AddAfterDrawListener(&AfterDraw);
    g_active = true;
    std::string name(flag.begin(), flag.end());
    logger::Info("TestInput: test session ({}): probe and tool input goes in through DS2Fix (the game may stay in the "
                 "background; real input only while it is the active window), the window opens without the focus, "
                 "no power throttling{}",
                 name, ok ? "" : " (see above)");
}

// DllMain after input::InstallEarly: a DS2Fix_padtest flag file plugs the virtual pad in (slot 0, at rest) before the
// game looks for pads; the session tools then set its state (kPad messages: drv.pad, do.py pad: / ptap:).
void InstallPad(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_padtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES || !Active()) return;
    XINPUT_GAMEPAD g{};
    input::SetFakePad(&g);
    g_padPlugged = true;
    logger::Info("TestInput: virtual pad plugged in at start (slot 0); the session tools drive it (DS2Fix_padtest)");
}

bool Active() { return g_active.load(std::memory_order_relaxed); }

bool RequestShot(uint32_t id) {
    if (!Active()) return false;
    std::lock_guard lock(g_shotMx);
    if (g_shotIds.size() >= 16) return false;
    g_shotIds.push_back(id);
    return true;
}
bool Foreground() { return ForegroundNow(); }

bool Send(const INPUT& in) {
    if (!Active()) return false;
    bool ok = false;
    if (in.type == INPUT_KEYBOARD) ok = SendKey(in.ki);
    else if (in.type == INPUT_MOUSE) ok = SendMouse(in.mi);
    if (ok && g_sent.fetch_add(1) == 0) logger::Write("TestInput: first test input sent");
    return ok;
}

bool IsFake(HRAWINPUT h) { return (reinterpret_cast<uint64_t>(h) & kFakeMask) == kFakeTag; }

UINT FakeRawData(HRAWINPUT h, UINT cmd, void* data, UINT* size, UINT headerSize) {
    constexpr UINT kFail = static_cast<UINT>(-1);
    if (headerSize != sizeof(RAWINPUTHEADER) || !size || (cmd != RID_INPUT && cmd != RID_HEADER)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return kFail;
    }
    uint32_t seq = static_cast<uint32_t>(reinterpret_cast<uint64_t>(h) & 0xFFFFFFFF);
    RAWINPUT raw;
    {
        std::lock_guard lock(g_ringMx);
        const Slot& s = g_ring[seq % kRing];
        if (s.seq != seq) {
            SetLastError(ERROR_INVALID_HANDLE);
            return kFail;
        }
        raw = s.raw;
    }
    UINT need = cmd == RID_HEADER ? static_cast<UINT>(sizeof(RAWINPUTHEADER)) : raw.header.dwSize;
    if (!data) {
        *size = need;
        return 0;
    }
    if (*size < need) {
        *size = need;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return kFail;
    }
    std::memcpy(data, &raw, need);
    return need;
}

bool KeyDown(int vk) { return Active() && Down(vk); }

bool OnMessage(HWND, UINT msg, WPARAM wp, LPARAM lp) {
    if (!Active() || !g_toolMsg || msg != g_toolMsg) return false;
    tl::Msg m = tl::Decode(static_cast<uint64_t>(wp), static_cast<uint64_t>(lp));
    if (g_fromTools.fetch_add(1) == 0) logger::Write("TestInput: first message from the session tools");
    INPUT in{};
    switch (m.kind) {
        case tl::kKey:
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = m.vk;
            in.ki.wScan = m.scan;
            in.ki.dwFlags = m.flags;
            Send(in);
            break;
        case tl::kMouse:
            in.type = INPUT_MOUSE;
            in.mi.dx = m.x;
            in.mi.dy = m.y;
            in.mi.mouseData = m.data;
            in.mi.dwFlags = m.flags;
            Send(in);
            break;
        case tl::kShot: {
            std::lock_guard lock(g_shotMx);
            if (g_shotIds.size() < 16) g_shotIds.push_back(m.data);
            break;
        }
        case tl::kCursor:
            MoveCursor(m.x, m.y);
            break;
        case tl::kPad: {
            if (!g_padPlugged) break;  // the game looks for pads at startup only: DS2Fix_padtest at launch
            tl::PadState p = tl::PadOf(m);
            XINPUT_GAMEPAD g{};
            g.wButtons = p.buttons;
            g.bLeftTrigger = p.lt;
            g.bRightTrigger = p.rt;
            g.sThumbLX = p.lx;
            g.sThumbLY = p.ly;
            g.sThumbRX = p.rx;
            g.sThumbRY = p.ry;
            input::SetFakePad(&g);
            static int logs = 0;
            if (logs < 200) {
                ++logs;
                logger::Write(std::format("TestInput: virtual pad buttons {:#06x} LT {} RT {} L {},{} R {},{}",
                                          p.buttons, p.lt, p.rt, p.lx, p.ly, p.rx, p.ry));
            }
            break;
        }
        default:
            break;
    }
    return true;
}

bool CursorPos(POINT& p) {
    if (!Active() || ForegroundNow()) {
        bool ok = RealGetCursorPos(p);
        if (ok && Active()) {
            g_cx = p.x;
            g_cy = p.y;
            g_cursorSet = true;
        }
        return ok;
    }
    EnsureCursor();
    p.x = g_cx;
    p.y = g_cy;
    return true;
}

void MoveCursor(int x, int y) {
    if (Active()) {
        g_cx = x;
        g_cy = y;
        g_cursorSet = true;
    }
    if (!Active() || ForegroundNow()) RealSetCursorPos(x, y);
}
}  // namespace testinput
