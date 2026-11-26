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
