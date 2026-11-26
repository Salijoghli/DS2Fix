// Borderless fullscreen.
//
// The game renders with Direct3D 9: the renderer calls Direct3DCreate9 (0x14074E2E1) and fills
// D3DPRESENT_PARAMETERS with Windowed = !fullscreen option. (dxgi.dll / d3d11.dll are only used to query the
// adapter.) It creates its window with CreateWindowExA and changes the style with SetWindowLongA /
// SetWindowLongPtrW / SetWindowPos.
//
// We hook those imports:
//   - the main window always gets a popup style (no frame), covers its whole monitor and is never topmost
//   - Direct3DCreate9 is wrapped so IDirect3D9::CreateDevice and IDirect3DDevice9::Reset always use
//     Windowed = TRUE, i.e. the device never takes exclusive fullscreen
// The game's resolution setting becomes the back buffer size; Present scales it to the window.

#include "fixes/borderless.h"

#include <windows.h>
#include <d3d9.h>

#include "config.h"
#include "fixes/borderless_style.h"
#include "iat.h"
#include "log.h"

namespace fixes::borderless {
namespace {
using CreateWindowExA_t = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
using SetWindowLongA_t = LONG(WINAPI*)(HWND, int, LONG);
using SetWindowLongPtrW_t = LONG_PTR(WINAPI*)(HWND, int, LONG_PTR);
using SetWindowPos_t = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);
using Direct3DCreate9_t = IDirect3D9*(WINAPI*)(UINT);
using CreateDevice_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*,
                                                   IDirect3DDevice9**);
using Reset_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);

// vtable slots
constexpr int kD3D9CreateDevice = 16;  // IDirect3D9
constexpr int kDeviceReset = 16;       // IDirect3DDevice9

CreateWindowExA_t g_CreateWindowExA;
SetWindowLongA_t g_SetWindowLongA;
SetWindowLongPtrW_t g_SetWindowLongPtrW;
SetWindowPos_t g_SetWindowPos;
Direct3DCreate9_t g_Direct3DCreate9;
CreateDevice_t g_CreateDevice;
Reset_t g_Reset;

HWND g_window = nullptr;

RECT MonitorRect(HWND hwnd, POINT fallback) {
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY)
                        : MonitorFromPoint(fallback, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    return mi.rcMonitor;
}

void FitToMonitor(HWND hwnd) {
    RECT r = MonitorRect(hwnd, {});
    g_SetWindowPos(hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOACTIVATE);
}

// Replaces one vtable entry; returns the original, or nullptr if it was already ours.
void* SwapVtable(void* object, int slot, void* replacement) {
    void** vtbl = *reinterpret_cast<void***>(object);
    void* original = vtbl[slot];
    if (original == replacement) return nullptr;
    DWORD old;
    VirtualProtect(&vtbl[slot], sizeof(void*), PAGE_READWRITE, &old);
    vtbl[slot] = replacement;
    VirtualProtect(&vtbl[slot], sizeof(void*), old, &old);
    return original;
}

// ---- window ----

HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent,
                                HMENU menu, HINSTANCE inst, LPVOID param) {
    bool isMain = !g_window && !parent && !(style & WS_CHILD);
    if (isMain) {
        RECT r = MonitorRect(nullptr, {x == CW_USEDEFAULT ? 0 : x, y == CW_USEDEFAULT ? 0 : y});
        style = BorderlessStyle(style);
        ex = BorderlessExStyle(ex);
        x = r.left;
        y = r.top;
        w = r.right - r.left;
        h = r.bottom - r.top;
    }
    HWND hwnd = g_CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    if (isMain && hwnd) {
        g_window = hwnd;
        logger::Info("Borderless: game window {:#x} created at {}x{}", reinterpret_cast<uintptr_t>(hwnd), w, h);
    }
    return hwnd;
}

LONG_PTR FilterStyle(HWND hwnd, int index, LONG_PTR value) {
    if (hwnd != g_window) return value;
    if (index == GWL_STYLE) return BorderlessStyle(static_cast<DWORD>(value));
    if (index == GWL_EXSTYLE) return BorderlessExStyle(static_cast<DWORD>(value));
    return value;
}

LONG WINAPI HookSetWindowLongA(HWND hwnd, int index, LONG value) {
    return g_SetWindowLongA(hwnd, index, static_cast<LONG>(FilterStyle(hwnd, index, value)));
}

LONG_PTR WINAPI HookSetWindowLongPtrW(HWND hwnd, int index, LONG_PTR value) {
    return g_SetWindowLongPtrW(hwnd, index, FilterStyle(hwnd, index, value));
}

BOOL WINAPI HookSetWindowPos(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags) {
    if (hwnd == g_window) {
        if (after == HWND_TOPMOST) after = HWND_TOP;
        if (!(flags & SWP_NOMOVE) || !(flags & SWP_NOSIZE)) {
            RECT r = MonitorRect(hwnd, {});
            x = r.left;
            y = r.top;
            cx = r.right - r.left;
            cy = r.bottom - r.top;
            flags &= ~(SWP_NOMOVE | SWP_NOSIZE);
        }
    }
    return g_SetWindowPos(hwnd, after, x, y, cx, cy, flags);
}

// ---- Direct3D 9 ----

// Returns true if the game asked for exclusive fullscreen.
bool MakeWindowed(D3DPRESENT_PARAMETERS* pp) {
    bool wasFullscreen = !pp->Windowed;
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;  // must be 0 when windowed
    return wasFullscreen;
}

HRESULT STDMETHODCALLTYPE HookReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* pp) {
    bool fs = pp && MakeWindowed(pp);
    HRESULT hr = g_Reset(device, pp);
    if (pp)
        logger::Info("Borderless: device reset {}x{} windowed (game asked for {}) -> {:#x}", pp->BackBufferWidth,
                     pp->BackBufferHeight, fs ? "fullscreen" : "windowed", static_cast<uint32_t>(hr));
    if (SUCCEEDED(hr) && g_window) FitToMonitor(g_window);
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDevice(IDirect3D9* d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                           D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    bool fs = pp && MakeWindowed(pp);
    HRESULT hr = g_CreateDevice(d3d, adapter, type, focus, flags, pp, out);
    if (pp)
        logger::Info("Borderless: device created {}x{} windowed (game asked for {}) -> {:#x}", pp->BackBufferWidth,
                     pp->BackBufferHeight, fs ? "fullscreen" : "windowed", static_cast<uint32_t>(hr));
    if (SUCCEEDED(hr) && out && *out) {
        if (auto o = SwapVtable(*out, kDeviceReset, reinterpret_cast<void*>(&HookReset)))
            g_Reset = reinterpret_cast<Reset_t>(o);
        if (g_window) FitToMonitor(g_window);
    }
    return hr;
}

IDirect3D9* WINAPI HookDirect3DCreate9(UINT sdk) {
    IDirect3D9* d3d = g_Direct3DCreate9(sdk);
    if (d3d) {
        if (auto o = SwapVtable(d3d, kD3D9CreateDevice, reinterpret_cast<void*>(&HookCreateDevice)))
            g_CreateDevice = reinterpret_cast<CreateDevice_t>(o);
    }
    return d3d;
}

template <class T>
bool HookImport(const char* dll, const char* fn, void* replacement, T& original) {
    original = reinterpret_cast<T>(iat::Hook(dll, fn, replacement));
    if (!original) logger::Info("Borderless: import {}!{} not found", dll, fn);
    return original != nullptr;
}
}  // namespace

void Install() {
    if (!config::GetBool(L"Borderless", L"Enabled", true)) {
        logger::Info("Borderless: disabled in ini");
        return;
    }
    bool ok = HookImport("USER32.dll", "CreateWindowExA", &HookCreateWindowExA, g_CreateWindowExA);
    ok &= HookImport("USER32.dll", "SetWindowLongA", &HookSetWindowLongA, g_SetWindowLongA);
    ok &= HookImport("USER32.dll", "SetWindowLongPtrW", &HookSetWindowLongPtrW, g_SetWindowLongPtrW);
    ok &= HookImport("USER32.dll", "SetWindowPos", &HookSetWindowPos, g_SetWindowPos);
    ok &= HookImport("d3d9.dll", "Direct3DCreate9", &HookDirect3DCreate9, g_Direct3DCreate9);
    logger::Write(ok ? "Borderless: installed" : "Borderless: installed with missing imports (see above)");
}
}  // namespace fixes::borderless
