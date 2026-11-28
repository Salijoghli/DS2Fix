// Borderless fullscreen.
//
// The game renders with Direct3D 9: the renderer calls Direct3DCreate9 (0x14074E2E1) and fills
// D3DPRESENT_PARAMETERS with Windowed = !fullscreen option. (dxgi.dll / d3d11.dll are only used to query the
// adapter.) It creates its window with CreateWindowExA and changes the style with SetWindowLongA /
// SetWindowLongPtrW / SetWindowPos.
//
// We hook those imports:
//   - the main window always gets a popup style (no frame), covers its whole monitor and is never topmost
//   - the shared D3D9 hooks (d3d9hook.cpp) force Windowed = TRUE in CreateDevice and Reset, so the device
//     never takes exclusive fullscreen
// The game's resolution setting becomes the back buffer size; Present scales it to the window.

#include "fixes/borderless.h"

#include <windows.h>

#include "config.h"
#include "fixes/borderless_style.h"
#include "d3d9hook.h"
#include "iat.h"
#include "log.h"

namespace fixes::borderless {
namespace {
using CreateWindowExA_t = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
using SetWindowLongA_t = LONG(WINAPI*)(HWND, int, LONG);
using SetWindowLongPtrW_t = LONG_PTR(WINAPI*)(HWND, int, LONG_PTR);
using SetWindowPos_t = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);


CreateWindowExA_t g_CreateWindowExA;
SetWindowLongA_t g_SetWindowLongA;
SetWindowLongPtrW_t g_SetWindowLongPtrW;
SetWindowPos_t g_SetWindowPos;

HWND g_window = nullptr;

RECT MonitorRect(HWND hwnd, POINT fallback) {
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY)
                        : MonitorFromPoint(fallback, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    return mi.rcMonitor;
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

template <class T>
bool HookImport(const char* dll, const char* fn, void* replacement, T& original) {
    original = reinterpret_cast<T>(iat::Hook(dll, fn, replacement));
    if (!original) logger::Info("Borderless: import {}!{} not found", dll, fn);
    return original != nullptr;
}
}  // namespace

HWND__* Window() { return g_window; }

void Install() {
    if (!config::GetBool(L"Borderless", L"Enabled", true)) {
        logger::Info("Borderless: disabled in ini");
        return;
    }
    bool ok = HookImport("USER32.dll", "CreateWindowExA", &HookCreateWindowExA, g_CreateWindowExA);
    ok &= HookImport("USER32.dll", "SetWindowLongA", &HookSetWindowLongA, g_SetWindowLongA);
    ok &= HookImport("USER32.dll", "SetWindowLongPtrW", &HookSetWindowLongPtrW, g_SetWindowLongPtrW);
    ok &= HookImport("USER32.dll", "SetWindowPos", &HookSetWindowPos, g_SetWindowPos);
    d3d9hook::SetForceWindowed(true);  // the shared D3D9 hooks force a windowed device
    logger::Write(ok ? "Borderless: installed" : "Borderless: installed with missing imports (see above)");
}
}  // namespace fixes::borderless
