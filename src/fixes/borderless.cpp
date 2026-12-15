// Borderless fullscreen.
//
// The game renders with Direct3D 9: the renderer calls Direct3DCreate9 (0x14074E2E1) and fills
// D3DPRESENT_PARAMETERS with Windowed = !fullscreen option. (dxgi.dll / d3d11.dll are only used to query the
// adapter.) It creates its window with CreateWindowExA and changes the style with SetWindowLongA /
// SetWindowLongPtrW / SetWindowPos.
//
// We hook those imports:
//   - the shared D3D9 hooks (d3d9hook.cpp) force Windowed = TRUE in CreateDevice and Reset, so the device
//     never takes exclusive fullscreen
//   - the game's Fullscreen option (Options > Video) picks the window: on, a popup window (no frame) covering its
//     whole monitor; off, a normal framed window whose client area is the Video Resolution, centred in the monitor's
//     work area (at most the work area: a larger resolution is fitted into it, as below). The game's window style
//     says which (GameWantsFrame: it sets 0x90000000 for fullscreen, 0x10CA0000 for windowed, at CreateWindowExA and
//     at every mode change, 0x14074B3C4). The option changes live (fixes/displaymode.cpp): the game sets the new
//     style, then resets the device, then sizes the window; DS2Fix places the window as soon as the style changes, so
//     the Reset already sees the new client area. Never topmost either way.
//
// The game's resolution option (Options > Video > Video Resolution) becomes the back buffer size:
//   - At startup the game creates its window at the option's size (0x14074ADC4: AdjustWindowRect of the option, then
//     CreateWindowExA), then takes the back buffer size from GetClientRect of that window (0x1409E25BC, called from
//     0x14074AF77) and creates the device with it (0x14074E278). Because the window is made to cover the monitor, the
//     back buffer used to be the monitor size whatever the option said. So GetClientRect (the exe's import, for the
//     game window) answers with the size the game works at: before the device exists the client size of the window
//     the game asked for, after that the back buffer size. At the native resolution that is the real client size,
//     so nothing changes there.
//   - A live change in the options resets the device with the new size directly (0x1409E831D -> 0x14074B3C4 ->
//     0x14074E7F8), then sizes the window (SetWindowPos, kept at the monitor size).
//   - While the back buffer differs from the window's client area, Present shows it fitted into the window with its
//     aspect kept (centred; black bars painted with GDI where it does not reach). The present parameters get
//     D3DSWAPEFFECT_COPY with one back buffer (Present with a destination rectangle needs it) and
//     D3DPRESENTFLAG_VIDEO (lets the driver filter when it scales). With multisampling (no COPY possible) Direct3D
//     stretches it over the whole window instead.
//   - The mouse: the game reads the pointer with GetCursorPos (0x14075268C, screen coordinates, then minus the client
//     origin; as they are while its fullscreen bit is set, which displaymode.cpp keeps clear: the bit went stale on a
//     live Fullscreen change) and centres it with SetCursorPos (0x140752738, and
//     0x140C9CA3D for the pad-driven pointer). Both imports are mapped between window pixels and back buffer pixels,
//     so the game, Scaleform and everything on the game's side see a window of the back buffer's size.
// DS2Fix's own overlay (ImGui) takes its display size from the back buffer too (menu.cpp).

#include "fixes/borderless.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>

#include "config.h"
#include "fixes/borderless_style.h"
#include "d3d9hook.h"
#include "fixes/resolution.h"
#include "iat.h"
#include "input.h"
#include "log.h"

namespace fixes::borderless {
namespace {
using CreateWindowExA_t = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
using SetWindowLongA_t = LONG(WINAPI*)(HWND, int, LONG);
using SetWindowLongPtrW_t = LONG_PTR(WINAPI*)(HWND, int, LONG_PTR);
using SetWindowPos_t = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);
using GetClientRect_t = BOOL(WINAPI*)(HWND, LPRECT);
using GetCursorPos_t = BOOL(WINAPI*)(LPPOINT);
using SetCursorPos_t = BOOL(WINAPI*)(int, int);

CreateWindowExA_t g_CreateWindowExA;
SetWindowLongA_t g_SetWindowLongA;
SetWindowLongPtrW_t g_SetWindowLongPtrW;
SetWindowPos_t g_SetWindowPos;
GetClientRect_t g_GetClientRect;
GetCursorPos_t g_GetCursorPos;
SetCursorPos_t g_SetCursorPos;

HWND g_window = nullptr;
DWORD g_gameStyle = 0;                   // the style the game wants for its window (before ours)
DWORD g_gameEx = 0;                      // the extended style the game wants
std::atomic<bool> g_framed{false};       // the window is the framed (windowed) one, not the full-screen popup
std::atomic<int> g_askW{0}, g_askH{0};  // client size the game asked for its window (its resolution option)
// Set by the present parameters filter (render thread, at CreateDevice / Reset).
std::atomic<bool> g_fitted{false};  // Present gets a destination rectangle (COPY swap effect)
std::atomic<int> g_swapEffect{0}, g_bufferCount{0};
UINT g_savedBufferCount = 0;  // the game's back buffer count while we use 1
bool g_addedVideoFlag = false;
// Present (render thread).
RECT g_lastDest{};
std::atomic<bool> g_destValid{false};
int g_paintCountdown = 0;

RECT MonitorRect(HWND hwnd, POINT fallback) {
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY)
                        : MonitorFromPoint(fallback, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    return mi.rcMonitor;
}

RECT WorkRect(HWND hwnd, POINT fallback) {
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY)
                        : MonitorFromPoint(fallback, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    return mi.rcWork;
}

DWORD WindowStyle(DWORD gameStyle) { return GameWantsFrame(gameStyle) ? gameStyle : BorderlessStyle(gameStyle); }
DWORD WindowExStyle(DWORD gameStyle, DWORD gameEx) {
    return GameWantsFrame(gameStyle) ? gameEx & ~static_cast<DWORD>(WS_EX_TOPMOST) : BorderlessExStyle(gameEx);
}

// Client size of a window of style `style` and outer size w x h, as the game sizes it (AdjustWindowRect, no menu).
void ClientOf(DWORD style, int w, int h, int& cw, int& ch) {
    RECT a{0, 0, 0, 0};
    AdjustWindowRect(&a, style, FALSE);
    cw = w - (a.right - a.left);
    ch = h - (a.bottom - a.top);
}

void NoteAsked(int cw, int ch, const char* how) {
    if (cw <= 0 || ch <= 0) return;
    bool changed = g_askW.exchange(cw) != cw;
    changed |= g_askH.exchange(ch) != ch;
    if (changed) logger::Info("Borderless: the game asks for a {}x{} client area ({})", cw, ch, how);
}

bool RealClient(HWND hwnd, RECT& r) {
    return GetClientRect(hwnd, &r) && r.right > r.left && r.bottom > r.top;  // DS2Fix's import: not hooked
}

// The size the game's side sees as its client area: the back buffer once the device exists, before that the client
// size the game asked for. False if unknown.
bool GameSize(int& w, int& h) {
    unsigned bw = 0, bh = 0;
    if (d3d9hook::BackBufferSize(bw, bh)) {
        w = static_cast<int>(bw);
        h = static_cast<int>(bh);
        return true;
    }
    w = g_askW.load();
    h = g_askH.load();
    return w > 0 && h > 0;
}

// Where the back buffer is shown in the real client area, and whether it differs from it.
struct Map {
    int cw = 0, ch = 0;  // real client size
    int bw = 0, bh = 0;  // the game's size (back buffer)
    Fit fit;             // back buffer rectangle in client pixels
    bool scaled = false;
};
bool CurrentMap(Map& m) {
    if (!g_window) return false;
    RECT r;
    if (!RealClient(g_window, r)) return false;
    m.cw = r.right - r.left;
    m.ch = r.bottom - r.top;
    if (!GameSize(m.bw, m.bh)) return false;
    m.scaled = m.bw != m.cw || m.bh != m.ch;
    m.fit = g_fitted.load() ? FitRect(m.cw, m.ch, m.bw, m.bh) : Fit{0, 0, m.cw, m.ch};
    return true;
}

// The window rectangle (screen) for the game's mode: the monitor for fullscreen; for windowed a framed window whose
// client area is the game's size (back buffer; before the device: the size it asked for), centred in the work area.
// `outerW/H` > 0: the framed window's outer size as the game gave it (CreateWindowExA), used before any size is known.
Placement TargetRect(HWND hwnd, POINT fallback, int outerW = 0, int outerH = 0) {
    if (!GameWantsFrame(g_gameStyle)) {
        RECT r = MonitorRect(hwnd, fallback);
        return {r.left, r.top, r.right - r.left, r.bottom - r.top};
    }
    int cw = 0, ch = 0, w = outerW, h = outerH;
    if (GameSize(cw, ch)) {
        RECT a{0, 0, cw, ch};
        AdjustWindowRectEx(&a, WindowStyle(g_gameStyle), FALSE, WindowExStyle(g_gameStyle, g_gameEx));
        w = a.right - a.left;
        h = a.bottom - a.top;
    }
    RECT wa = WorkRect(hwnd, fallback);
    if (w <= 0 || h <= 0) w = wa.right - wa.left, h = wa.bottom - wa.top;
    return CentredIn(wa.left, wa.top, wa.right, wa.bottom, w, h);
}

void NoteMode(const Placement& p) {
    bool framed = GameWantsFrame(g_gameStyle);
    if (g_framed.exchange(framed) != framed || !g_window)
        logger::Info("Borderless: {} at {},{} {}x{} (the game's Fullscreen option is {})",
                     framed ? "framed window" : "full-screen window", p.x, p.y, p.w, p.h, framed ? "off" : "on");
}

// After the game changed its window style: the window gets the place for the new mode now, before the game's device
// Reset (which sizes the back buffer fit from the client area) and its SetWindowPos.
void PlaceAfterStyleChange() {
    if (!g_window || g_framed.load() == GameWantsFrame(g_gameStyle)) return;
    Placement p = TargetRect(g_window, {});
    NoteMode(p);
    g_SetWindowPos(g_window, HWND_NOTOPMOST, p.x, p.y, p.w, p.h, SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

POINT ClientOrigin() {
    POINT o{0, 0};
    ClientToScreen(g_window, &o);
    return o;
}

// ---- window ----

HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h, HWND parent,
                                HMENU menu, HINSTANCE inst, LPVOID param) {
    bool isMain = !g_window && !parent && !(style & WS_CHILD);
    Placement p;
    if (isMain) {
        int cw = 0, ch = 0;
        ClientOf(style, w, h, cw, ch);
        g_gameStyle = style;
        g_gameEx = ex;
        logger::Info("Borderless: the game creates its window at {}x{} (style {:#x}: client {}x{}; {})", w, h, style, cw,
                     ch, GameWantsFrame(style) ? "windowed" : "fullscreen");
        NoteAsked(cw, ch, "its window");
        p = TargetRect(nullptr, {x == CW_USEDEFAULT ? 0 : x, y == CW_USEDEFAULT ? 0 : y}, w, h);
        style = WindowStyle(g_gameStyle);
        ex = WindowExStyle(g_gameStyle, g_gameEx);
        x = p.x, y = p.y, w = p.w, h = p.h;
    }
    HWND hwnd = g_CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    if (isMain && hwnd) {
        NoteMode(p);
        g_window = hwnd;
        logger::Info("Borderless: game window {:#x} created at {},{} {}x{}", reinterpret_cast<uintptr_t>(hwnd), x, y, w, h);
    }
    return hwnd;
}

LONG_PTR FilterStyle(HWND hwnd, int index, LONG_PTR value) {
    if (hwnd != g_window) return value;
    if (index == GWL_STYLE) {
        g_gameStyle = static_cast<DWORD>(value);
        return WindowStyle(g_gameStyle);
    }
    if (index == GWL_EXSTYLE) {
        g_gameEx = static_cast<DWORD>(value);
        return WindowExStyle(g_gameStyle, g_gameEx);
    }
    return value;
}

LONG WINAPI HookSetWindowLongA(HWND hwnd, int index, LONG value) {
    LONG r = g_SetWindowLongA(hwnd, index, static_cast<LONG>(FilterStyle(hwnd, index, value)));
    if (hwnd == g_window && index == GWL_STYLE) PlaceAfterStyleChange();
    return r;
}

LONG_PTR WINAPI HookSetWindowLongPtrW(HWND hwnd, int index, LONG_PTR value) {
    LONG_PTR r = g_SetWindowLongPtrW(hwnd, index, FilterStyle(hwnd, index, value));
    if (hwnd == g_window && index == GWL_STYLE) PlaceAfterStyleChange();
    return r;
}

BOOL WINAPI HookSetWindowPos(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags) {
    if (hwnd == g_window) {
        if (after == HWND_TOPMOST) after = HWND_TOP;
        if (!(flags & SWP_NOSIZE) && cx > 0 && cy > 0) {
            int cw = 0, ch = 0;
            ClientOf(g_gameStyle, cx, cy, cw, ch);
            NoteAsked(cw, ch, "window resized");
        }
        if (!(flags & SWP_NOMOVE) || !(flags & SWP_NOSIZE)) {
            Placement p = TargetRect(hwnd, {});
            NoteMode(p);
            x = p.x, y = p.y, cx = p.w, cy = p.h;
            flags &= ~(SWP_NOMOVE | SWP_NOSIZE);
        }
    }
    return g_SetWindowPos(hwnd, after, x, y, cx, cy, flags);
}

// ---- what the game sees of its window: the back buffer's size (see the top) ----

BOOL WINAPI HookGetClientRect(HWND hwnd, LPRECT rect) {
    BOOL ok = g_GetClientRect(hwnd, rect);
    int w = 0, h = 0;
    if (ok && rect && hwnd && hwnd == g_window && rect->right > rect->left && rect->bottom > rect->top && GameSize(w, h))
        *rect = RECT{0, 0, w, h};  // the same as the real one at the native resolution
    return ok;
}

// Screen -> the game's screen coordinates: the client origin plus back buffer pixels.
BOOL WINAPI HookGetCursorPos(LPPOINT pt) {
    BOOL ok = g_GetCursorPos(pt);
    Map m;
    if (!ok || !pt || !CurrentMap(m) || !m.scaled) return ok;
    POINT o = ClientOrigin();
    pt->x = o.x + ClientToBuffer(pt->x - o.x, m.fit.x, m.fit.w, m.bw);
    pt->y = o.y + ClientToBuffer(pt->y - o.y, m.fit.y, m.fit.h, m.bh);
    return ok;
}

// The game's screen coordinates -> screen.
BOOL WINAPI HookSetCursorPos(int x, int y) {
    Map m;
    if (CurrentMap(m) && m.scaled) {
        POINT o = ClientOrigin();
        x = o.x + BufferToClient(x - o.x, m.fit.x, m.fit.w, m.bw);
        y = o.y + BufferToClient(y - o.y, m.fit.y, m.fit.h, m.bh);
    }
    return g_SetCursorPos(x, y);
}

// ---- Direct3D: present parameters and the destination rectangle ----

void OnPresentParams(D3DPRESENT_PARAMETERS* pp, HWND__* window) {
    if (!g_window || window != g_window) return;
    RECT r;
    if (!RealClient(g_window, r)) return;
    int cw = r.right - r.left, ch = r.bottom - r.top;
    // A live resolution change (Options > Video): the game resets with its client size, which we keep at the
    // monitor's; the back buffer gets the size it asked for instead (resolution::LiveTarget), as at startup.
    if (int lw = 0, lh = 0; pp->Windowed && fixes::resolution::LiveTarget(lw, lh) &&
                            (static_cast<int>(pp->BackBufferWidth) != lw || static_cast<int>(pp->BackBufferHeight) != lh)) {
        logger::Info("Borderless: live resolution change: back buffer {}x{} instead of {}x{}", lw, lh,
                     pp->BackBufferWidth, pp->BackBufferHeight);
        pp->BackBufferWidth = static_cast<UINT>(lw);
        pp->BackBufferHeight = static_cast<UINT>(lh);
    }
    int bw = pp->BackBufferWidth ? static_cast<int>(pp->BackBufferWidth) : cw;
    int bh = pp->BackBufferHeight ? static_cast<int>(pp->BackBufferHeight) : ch;
    bool scaled = bw != cw || bh != ch;
    bool fitted = scaled && pp->MultiSampleType == D3DMULTISAMPLE_NONE;
    if (fitted) {
        pp->SwapEffect = D3DSWAPEFFECT_COPY;  // a destination rectangle at Present needs COPY
        if (pp->BackBufferCount > 1) {
            g_savedBufferCount = pp->BackBufferCount;
            pp->BackBufferCount = 1;  // COPY allows one
        }
        if (!(pp->Flags & D3DPRESENTFLAG_VIDEO)) {
            pp->Flags |= D3DPRESENTFLAG_VIDEO;  // lets the driver filter when it scales
            g_addedVideoFlag = true;
        }
    } else {  // back to the game's own values (it doesn't rewrite these two at Reset)
        if (g_savedBufferCount) pp->BackBufferCount = g_savedBufferCount;
        g_savedBufferCount = 0;
        if (g_addedVideoFlag) pp->Flags &= ~static_cast<DWORD>(D3DPRESENTFLAG_VIDEO);
        g_addedVideoFlag = false;
    }
    g_fitted = fitted;
    g_swapEffect = static_cast<int>(pp->SwapEffect);
    g_bufferCount = static_cast<int>(pp->BackBufferCount);
    g_paintCountdown = 0;
    if (!scaled) {
        logger::Info("Borderless: back buffer {}x{} = the window's client area", bw, bh);
    } else if (fitted) {
        Fit f = FitRect(cw, ch, bw, bh);
        logger::Info("Borderless: back buffer {}x{} shown at {},{} {}x{} in the {}x{} window (aspect kept{}); swap "
                     "effect COPY, 1 back buffer",
                     bw, bh, f.x, f.y, f.w, f.h, cw, ch, f.w < cw || f.h < ch ? ", black bars" : "");
    } else {
        logger::Info("Borderless: back buffer {}x{} stretched over the {}x{} window (multisampling {}: no COPY swap "
                     "effect, so no aspect-kept fit)",
                     bw, bh, cw, ch, static_cast<int>(pp->MultiSampleType));
    }
}

void PaintBars(const Map& m) {
    HDC dc = GetDC(g_window);
    if (!dc) return;
    auto black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    const Fit& f = m.fit;
    const RECT bars[4] = {{0, 0, m.cw, f.y},
                          {0, f.y + f.h, m.cw, m.ch},
                          {0, f.y, f.x, f.y + f.h},
                          {f.x + f.w, f.y, m.cw, f.y + f.h}};
    for (const RECT& b : bars)
        if (b.right > b.left && b.bottom > b.top) FillRect(dc, &b, black);
    ReleaseDC(g_window, dc);
}

bool PresentDest(RECT* dest) {
    Map m;
    if (!g_fitted.load() || !CurrentMap(m) || !m.scaled) {
        g_destValid = false;
        return false;
    }
    RECT r{m.fit.x, m.fit.y, m.fit.x + m.fit.w, m.fit.y + m.fit.h};
    if (!EqualRect(&r, &g_lastDest)) g_paintCountdown = 0;
    g_lastDest = r;
    g_destValid = true;
    // Present never draws on the bars: paint them black now and then (something else may have drawn there).
    if ((m.fit.w < m.cw || m.fit.h < m.ch) && --g_paintCountdown <= 0) {
        PaintBars(m);
        g_paintCountdown = 30;
    }
    *dest = r;
    return true;
}

template <class T>
bool HookImport(const char* dll, const char* fn, void* replacement, T& original) {
    iat::Hook(dll, fn, replacement, original);
    if (!original) logger::Info("Borderless: import {}!{} not found", dll, fn);
    return original != nullptr;
}
}  // namespace

HWND__* Window() { return g_window; }

bool Enabled() { return g_CreateWindowExA != nullptr; }

bool GameClientSize(int& w, int& h) {
    if (!g_window) return false;
    RECT r;
    if (!RealClient(g_window, r)) return false;
    if (!GameSize(w, h)) {
        w = r.right - r.left;
        h = r.bottom - r.top;
    }
    return true;
}

Status GetStatus() {
    Status s;
    s.window = g_window;
    s.framed = g_framed.load();
    s.askW = g_askW.load();
    s.askH = g_askH.load();
    if (!g_window) return s;
    RECT wr{};
    GetWindowRect(g_window, &wr);
    s.winX = wr.left, s.winY = wr.top, s.winW = wr.right - wr.left, s.winH = wr.bottom - wr.top;
    Map m;
    if (CurrentMap(m)) {
        s.clientW = m.cw, s.clientH = m.ch, s.scaled = m.scaled;
        s.fitX = m.fit.x, s.fitY = m.fit.y, s.fitW = m.fit.w, s.fitH = m.fit.h;
    }
    unsigned bw = 0, bh = 0;
    if (d3d9hook::BackBufferSize(bw, bh)) s.bbW = static_cast<int>(bw), s.bbH = static_cast<int>(bh);
    s.fitted = g_fitted.load();
    s.swapEffect = g_swapEffect.load();
    s.bufferCount = g_bufferCount.load();
    s.presentDest = g_destValid.load();
    return s;
}

bool GameGetCursorPos(long& x, long& y) {
    POINT p{};
    BOOL ok = g_GetCursorPos ? HookGetCursorPos(&p) : input::CursorPos(p);
    x = p.x, y = p.y;
    return ok != FALSE;
}

bool GameSetCursorPos(int x, int y) { return (g_SetCursorPos ? HookSetCursorPos(x, y) : SetCursorPos(x, y)) != FALSE; }

void Install() {
    if (!config::GetBool(L"Borderless", L"Enabled", true)) {
        logger::Info("Borderless: disabled in ini");
        return;
    }
    bool ok = HookImport("USER32.dll", "CreateWindowExA", &HookCreateWindowExA, g_CreateWindowExA);
    ok &= HookImport("USER32.dll", "SetWindowLongA", &HookSetWindowLongA, g_SetWindowLongA);
    ok &= HookImport("USER32.dll", "SetWindowLongPtrW", &HookSetWindowLongPtrW, g_SetWindowLongPtrW);
    ok &= HookImport("USER32.dll", "SetWindowPos", &HookSetWindowPos, g_SetWindowPos);
    ok &= HookImport("USER32.dll", "GetClientRect", &HookGetClientRect, g_GetClientRect);
    input::HookCursorPosImport(reinterpret_cast<void*>(&HookGetCursorPos), reinterpret_cast<void**>(&g_GetCursorPos));
    if (!g_GetCursorPos) logger::Write("Borderless: import USER32.dll!GetCursorPos not found");
    ok &= g_GetCursorPos != nullptr;
    ok &= HookImport("USER32.dll", "SetCursorPos", &HookSetCursorPos, g_SetCursorPos);
    d3d9hook::SetForceWindowed(true);  // the shared D3D9 hooks force a windowed device
    d3d9hook::SetPresentParamsFilter(&OnPresentParams);
    d3d9hook::SetPresentDest(&PresentDest);
    logger::Write(ok ? "Borderless: installed" : "Borderless: installed with missing imports (see above)");
}
}  // namespace fixes::borderless
