// Borderless fullscreen.
//
// The game creates its window with CreateWindowExA and changes its style with SetWindowLongA /
// SetWindowLongPtrW / SetWindowPos. The renderer loads dxgi.dll at runtime and gets CreateDXGIFactory1 via
// GetProcAddress (0x140D6C7DE), then creates its swap chain through IDXGIFactory::CreateSwapChain.
//
// We hook those imports:
//   - the main window always gets a popup style (no frame) and covers the whole monitor, never topmost
//   - CreateDXGIFactory(1) is wrapped so CreateSwapChain always creates a windowed swap chain
//   - IDXGISwapChain::SetFullscreenState / ResizeTarget become no-ops, and Alt+Enter is disabled
// The game's resolution setting becomes the render resolution; Windows scales it to the monitor.

#include "fixes/borderless.h"

#include <windows.h>
#include <dxgi.h>
#include <cstring>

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
using GetProcAddress_t = FARPROC(WINAPI*)(HMODULE, LPCSTR);
using CreateDXGIFactory_t = HRESULT(WINAPI*)(REFIID, void**);
using CreateSwapChain_t = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using SetFullscreenState_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, BOOL, IDXGIOutput*);
using ResizeTarget_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, const DXGI_MODE_DESC*);

// vtable slots (IUnknown 0-2, IDXGIObject 3-6, ...)
constexpr int kFactoryCreateSwapChain = 10;
constexpr int kSwapChainSetFullscreenState = 10;
constexpr int kSwapChainResizeTarget = 14;

CreateWindowExA_t g_CreateWindowExA;
SetWindowLongA_t g_SetWindowLongA;
SetWindowLongPtrW_t g_SetWindowLongPtrW;
SetWindowPos_t g_SetWindowPos;
GetProcAddress_t g_GetProcAddress;
CreateDXGIFactory_t g_CreateDXGIFactory;
CreateDXGIFactory_t g_CreateDXGIFactory1;
CreateSwapChain_t g_CreateSwapChain;
SetFullscreenState_t g_SetFullscreenState;
ResizeTarget_t g_ResizeTarget;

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

void* SwapVtable(void* object, int slot, void* replacement) {
    void** vtbl = *reinterpret_cast<void***>(object);
    void* original = vtbl[slot];
    if (original == replacement) return nullptr;  // already hooked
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

// ---- DXGI ----

HRESULT STDMETHODCALLTYPE HookSetFullscreenState(IDXGISwapChain*, BOOL fullscreen, IDXGIOutput*) {
    static bool logged = false;
    if (fullscreen && !logged) {
        logged = true;
        logger::Info("Borderless: ignored request for exclusive fullscreen");
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE HookResizeTarget(IDXGISwapChain*, const DXGI_MODE_DESC*) {
    if (g_window) FitToMonitor(g_window);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChain(IDXGIFactory* factory, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                              IDXGISwapChain** out) {
    DXGI_SWAP_CHAIN_DESC d = *desc;
    d.Windowed = TRUE;
    d.Flags &= ~DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    HRESULT hr = g_CreateSwapChain(factory, device, &d, out);
    if (FAILED(hr) || !*out) {
        logger::Info("Borderless: CreateSwapChain failed ({:#x})", static_cast<uint32_t>(hr));
        return hr;
    }
    if (auto o = SwapVtable(*out, kSwapChainSetFullscreenState, reinterpret_cast<void*>(&HookSetFullscreenState)))
        g_SetFullscreenState = reinterpret_cast<SetFullscreenState_t>(o);
    if (auto o = SwapVtable(*out, kSwapChainResizeTarget, reinterpret_cast<void*>(&HookResizeTarget)))
        g_ResizeTarget = reinterpret_cast<ResizeTarget_t>(o);
    factory->MakeWindowAssociation(d.OutputWindow, DXGI_MWA_NO_ALT_ENTER);
    if (d.OutputWindow == g_window && g_window) FitToMonitor(g_window);
    logger::Info("Borderless: windowed swap chain {}x{} (game asked for {})", d.BufferDesc.Width, d.BufferDesc.Height,
                 desc->Windowed ? "windowed" : "fullscreen");
    return hr;
}

void HookFactory(void* factory) {
    if (auto o = SwapVtable(factory, kFactoryCreateSwapChain, reinterpret_cast<void*>(&HookCreateSwapChain)))
        g_CreateSwapChain = reinterpret_cast<CreateSwapChain_t>(o);
}

HRESULT WINAPI HookCreateDXGIFactory(REFIID riid, void** out) {
    HRESULT hr = g_CreateDXGIFactory(riid, out);
    if (SUCCEEDED(hr) && *out) HookFactory(*out);
    return hr;
}

HRESULT WINAPI HookCreateDXGIFactory1(REFIID riid, void** out) {
    HRESULT hr = g_CreateDXGIFactory1(riid, out);
    if (SUCCEEDED(hr) && *out) HookFactory(*out);
    return hr;
}

FARPROC WINAPI HookGetProcAddress(HMODULE mod, LPCSTR name) {
    FARPROC p = g_GetProcAddress(mod, name);
    if (!p || IS_INTRESOURCE(name)) return p;  // ordinal lookup
    if (std::strcmp(name, "CreateDXGIFactory1") == 0) {
        g_CreateDXGIFactory1 = reinterpret_cast<CreateDXGIFactory_t>(p);
        return reinterpret_cast<FARPROC>(&HookCreateDXGIFactory1);
    }
    if (std::strcmp(name, "CreateDXGIFactory") == 0) {
        g_CreateDXGIFactory = reinterpret_cast<CreateDXGIFactory_t>(p);
        return reinterpret_cast<FARPROC>(&HookCreateDXGIFactory);
    }
    return p;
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
    ok &= HookImport("KERNEL32.dll", "GetProcAddress", &HookGetProcAddress, g_GetProcAddress);
    logger::Write(ok ? "Borderless: installed" : "Borderless: installed with missing imports (see above)");
}
}  // namespace fixes::borderless
