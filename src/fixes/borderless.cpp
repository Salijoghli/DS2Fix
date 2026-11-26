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
#include <dxgi1_2.h>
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

HWND g_window = nullptr;
bool g_verbose = false;  // [Borderless] DiagnosticLog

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

// Different factory objects can have different vtables, so originals are remembered per vtable.
struct VtblOriginal {
    void** vtbl;
    void* original;
};
VtblOriginal g_createSwapChain[8];
VtblOriginal g_createSwapChainForHwnd[8];

void* OriginalFor(VtblOriginal (&table)[8], void* object) {
    void** vtbl = *reinterpret_cast<void***>(object);
    for (auto& e : table)
        if (e.vtbl == vtbl) return e.original;
    return nullptr;
}

// Hooks `slot` on the object's vtable once and remembers the original for that vtable.
bool HookSlot(VtblOriginal (&table)[8], void* object, int slot, void* replacement) {
    void** vtbl = *reinterpret_cast<void***>(object);
    for (auto& e : table)
        if (e.vtbl == vtbl) return false;  // already hooked
    for (auto& e : table) {
        if (e.vtbl) continue;
        void* orig = SwapVtable(object, slot, replacement);
        if (!orig) return false;
        e = {vtbl, orig};
        return true;
    }
    return false;
}

void AfterSwapChainCreated(IDXGIFactory* factory, IDXGISwapChain* swap, HWND hwnd) {
    SwapVtable(swap, kSwapChainSetFullscreenState, reinterpret_cast<void*>(&HookSetFullscreenState));
    SwapVtable(swap, kSwapChainResizeTarget, reinterpret_cast<void*>(&HookResizeTarget));
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    if (hwnd == g_window && g_window) FitToMonitor(g_window);
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChain(IDXGIFactory* factory, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                              IDXGISwapChain** out) {
    auto original = reinterpret_cast<CreateSwapChain_t>(OriginalFor(g_createSwapChain, factory));
    if (!original) return E_FAIL;  // can't happen: we only install on vtables we recorded
    DXGI_SWAP_CHAIN_DESC d = *desc;
    d.Windowed = TRUE;
    d.Flags &= ~DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    HRESULT hr = original(factory, device, &d, out);
    if (FAILED(hr) || !*out) {
        logger::Info("Borderless: CreateSwapChain failed ({:#x})", static_cast<uint32_t>(hr));
        return hr;
    }
    AfterSwapChainCreated(factory, *out, d.OutputWindow);
    logger::Info("Borderless: windowed swap chain {}x{} (game asked for {})", d.BufferDesc.Width, d.BufferDesc.Height,
                 desc->Windowed ? "windowed" : "fullscreen");
    return hr;
}

using CreateSwapChainForHwnd_t = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                             const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*,
                                                             IDXGISwapChain1**);
constexpr int kFactory2CreateSwapChainForHwnd = 15;

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForHwnd(IDXGIFactory2* factory, IUnknown* device, HWND hwnd,
                                                     const DXGI_SWAP_CHAIN_DESC1* desc,
                                                     const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fs, IDXGIOutput* output,
                                                     IDXGISwapChain1** out) {
    auto original = reinterpret_cast<CreateSwapChainForHwnd_t>(OriginalFor(g_createSwapChainForHwnd, factory));
    if (!original) return E_FAIL;
    DXGI_SWAP_CHAIN_DESC1 d = *desc;
    d.Flags &= ~DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    bool askedFullscreen = fs && !fs->Windowed;
    HRESULT hr = original(factory, device, hwnd, &d, nullptr /* windowed */, output, out);
    if (FAILED(hr) || !*out) {
        logger::Info("Borderless: CreateSwapChainForHwnd failed ({:#x})", static_cast<uint32_t>(hr));
        return hr;
    }
    AfterSwapChainCreated(factory, *out, hwnd);
    logger::Info("Borderless: windowed swap chain (ForHwnd) {}x{} (game asked for {})", d.Width, d.Height,
                 askedFullscreen ? "fullscreen" : "windowed");
    return hr;
}

void HookFactory(void* factory, const char* source) {
    bool a = HookSlot(g_createSwapChain, factory, kFactoryCreateSwapChain, reinterpret_cast<void*>(&HookCreateSwapChain));
    bool b = false;
    IDXGIFactory2* f2 = nullptr;
    if (SUCCEEDED(static_cast<IUnknown*>(factory)->QueryInterface(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&f2))) && f2) {
        b = HookSlot(g_createSwapChainForHwnd, f2, kFactory2CreateSwapChainForHwnd,
                     reinterpret_cast<void*>(&HookCreateSwapChainForHwnd));
        f2->Release();
    }
    logger::Info("Borderless: factory from {} {}", source, a || b ? "hooked" : "already hooked");
}

HRESULT WINAPI HookCreateDXGIFactory(REFIID riid, void** out) {
    HRESULT hr = g_CreateDXGIFactory(riid, out);
    if (SUCCEEDED(hr) && *out) HookFactory(*out, "CreateDXGIFactory");
    return hr;
}

HRESULT WINAPI HookCreateDXGIFactory1(REFIID riid, void** out) {
    HRESULT hr = g_CreateDXGIFactory1(riid, out);
    if (SUCCEEDED(hr) && *out) HookFactory(*out, "CreateDXGIFactory1");
    return hr;
}

// The swap chain is normally created on the factory that owns the D3D11 device (device -> adapter -> parent),
// not the one from CreateDXGIFactory1 (which the game uses to enumerate adapters), so hook that one too.
using D3D11CreateDevice_t = HRESULT(WINAPI*)(IDXGIAdapter*, UINT, HMODULE, UINT, const void*, UINT, UINT, IUnknown**,
                                            void*, IUnknown**);
D3D11CreateDevice_t g_D3D11CreateDevice;

HRESULT WINAPI HookD3D11CreateDevice(IDXGIAdapter* adapter, UINT driver, HMODULE sw, UINT flags, const void* levels,
                                     UINT numLevels, UINT sdk, IUnknown** device, void* level, IUnknown** context) {
    HRESULT hr = g_D3D11CreateDevice(adapter, driver, sw, flags, levels, numLevels, sdk, device, level, context);
    if (g_verbose)
        logger::Info("Borderless[diag]: D3D11CreateDevice(adapter={}, driver={}) -> {:#x}, device={}", adapter ? "set" : "null",
                     driver, static_cast<uint32_t>(hr), device && *device ? "yes" : "no");
    if (FAILED(hr) || !device || !*device) return hr;
    IDXGIDevice* dxgiDevice = nullptr;
    IDXGIAdapter* devAdapter = nullptr;
    IDXGIFactory* factory = nullptr;
    if (SUCCEEDED((*device)->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice))) &&
        SUCCEEDED(dxgiDevice->GetAdapter(&devAdapter)) &&
        SUCCEEDED(devAdapter->GetParent(__uuidof(IDXGIFactory), reinterpret_cast<void**>(&factory)))) {
        HookFactory(factory, "D3D11 device");
    } else {
        logger::Write("Borderless: could not get the D3D11 device's DXGI factory");
    }
    if (factory) factory->Release();
    if (devAdapter) devAdapter->Release();
    if (dxgiDevice) dxgiDevice->Release();
    return hr;
}

FARPROC WINAPI HookGetProcAddress(HMODULE mod, LPCSTR name) {
    FARPROC p = g_GetProcAddress(mod, name);
    static int logged = 0;
    if (g_verbose && logged < 200) {
        ++logged;
        char modName[MAX_PATH] = "?";
        GetModuleFileNameA(mod, modName, MAX_PATH);
        const char* base = std::strrchr(modName, '\\');
        if (IS_INTRESOURCE(name))
            logger::Info("Borderless[diag]: GetProcAddress({}, #{}) -> {}", base ? base + 1 : modName,
                         reinterpret_cast<uintptr_t>(name), p ? "ok" : "null");
        else
            logger::Info("Borderless[diag]: GetProcAddress({}, {}) -> {}", base ? base + 1 : modName, name, p ? "ok" : "null");
    }
    if (!p || IS_INTRESOURCE(name)) return p;  // ordinal lookup
    if (std::strcmp(name, "CreateDXGIFactory1") == 0) {
        g_CreateDXGIFactory1 = reinterpret_cast<CreateDXGIFactory_t>(p);
        return reinterpret_cast<FARPROC>(&HookCreateDXGIFactory1);
    }
    if (std::strcmp(name, "CreateDXGIFactory") == 0) {
        g_CreateDXGIFactory = reinterpret_cast<CreateDXGIFactory_t>(p);
        return reinterpret_cast<FARPROC>(&HookCreateDXGIFactory);
    }
    if (std::strcmp(name, "D3D11CreateDevice") == 0) {
        g_D3D11CreateDevice = reinterpret_cast<D3D11CreateDevice_t>(p);
        return reinterpret_cast<FARPROC>(&HookD3D11CreateDevice);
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
    g_verbose = config::GetBool(L"Borderless", L"DiagnosticLog", false);
    bool ok = HookImport("USER32.dll", "CreateWindowExA", &HookCreateWindowExA, g_CreateWindowExA);
    ok &= HookImport("USER32.dll", "SetWindowLongA", &HookSetWindowLongA, g_SetWindowLongA);
    ok &= HookImport("USER32.dll", "SetWindowLongPtrW", &HookSetWindowLongPtrW, g_SetWindowLongPtrW);
    ok &= HookImport("USER32.dll", "SetWindowPos", &HookSetWindowPos, g_SetWindowPos);
    ok &= HookImport("KERNEL32.dll", "GetProcAddress", &HookGetProcAddress, g_GetProcAddress);
    logger::Write(ok ? "Borderless: installed" : "Borderless: installed with missing imports (see above)");
}
}  // namespace fixes::borderless
