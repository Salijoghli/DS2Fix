#pragma once
// Pure window-style helpers for borderless mode (unit tested).
#include <windows.h>

namespace fixes::borderless {
// Styles that draw a border, caption or sizing frame.
inline constexpr DWORD kFrameStyles = WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_BORDER | WS_DLGFRAME;
inline constexpr DWORD kFrameExStyles = WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE;

// Keeps flags like WS_VISIBLE / WS_CLIPCHILDREN, removes the frame, makes it a popup.
constexpr DWORD BorderlessStyle(DWORD style) { return (style & ~kFrameStyles) | WS_POPUP; }
// Also drops WS_EX_TOPMOST so alt-tab and overlays behave.
constexpr DWORD BorderlessExStyle(DWORD ex) { return ex & ~(kFrameExStyles | WS_EX_TOPMOST); }
}  // namespace fixes::borderless

namespace fixes::borderless {
// Where a back buffer of bw x bh goes in a client area of cw x ch: as large as fits with its aspect kept, centred
// (bars left/right or top/bottom if the aspects differ). Pure (unit tested).
struct Fit {
    int x = 0, y = 0, w = 0, h = 0;
};
constexpr Fit FitRect(int cw, int ch, int bw, int bh) {
    if (cw <= 0 || ch <= 0 || bw <= 0 || bh <= 0) return {0, 0, cw, ch};
    // width-limited if cw/bw <= ch/bh
    Fit f;
    if (static_cast<long long>(cw) * bh <= static_cast<long long>(ch) * bw) {
        f.w = cw;
        f.h = static_cast<int>((static_cast<long long>(bh) * cw * 2 + bw) / (2LL * bw));  // rounded
    } else {
        f.h = ch;
        f.w = static_cast<int>((static_cast<long long>(bw) * ch * 2 + bh) / (2LL * bh));
    }
    if (f.w > cw) f.w = cw;
    if (f.h > ch) f.h = ch;
    f.x = (cw - f.w) / 2;
    f.y = (ch - f.h) / 2;
    return f;
}
// Client pixel c (along one axis) -> the back buffer pixel under its centre, for a fit starting at `start` with length
// `len` showing a back buffer of `size` pixels. Clamped to the back buffer (a pointer on a bar maps to the nearest
// edge). Identity when start = 0 and len = size.
constexpr int ClientToBuffer(int c, int start, int len, int size) {
    if (len <= 0 || size <= 0) return c;
    if (c < start) return 0;
    long long v = ((2LL * (c - start) + 1) * size) / (2LL * len);
    return static_cast<int>(v > size - 1 ? size - 1 : v);
}
// Back buffer pixel -> the client pixel under its centre (the inverse).
constexpr int BufferToClient(int b, int start, int len, int size) {
    if (len <= 0 || size <= 0) return b;
    if (b < 0) b = 0;
    return start + static_cast<int>(((2LL * b + 1) * len) / (2LL * size));
}
}  // namespace fixes::borderless
