#pragma once
// Resolution / borderless scaling probe (one section of a combined test session). Inactive unless the flag file
// DS2Fix_restest is in the game folder at launch: then it deletes the flag file and, once the game window is active
// and the device exists (plus "delay=<s>" from the flag file, counted from the first frame), logs "ResTest:" lines:
//   state     the client size the game asked for (its Video Resolution option), the window rectangle, the real client
//             size, the back buffer, scaled or not, the Present destination rectangle, swap effect and back buffer
//             count, the HUD's Scaleform viewport; and the startup size: what the game had, what the options file
//             (or res=) says, whether DS2Fix put it in (fixes/resolution.cpp)
//   cursor    in a menu (opens the pause menu with Esc if it finds gameplay, and closes it again at the end): moves
//             the pointer once (a movie reports _xmouse only after a move), then puts the Windows cursor on known
//             client points (centre, four points inside the picture, one on a black bar if
//             there are bars) and checks what the game's GetCursorPos import gives against the mapping worked out
//             here (back buffer pixel under the point, client origin added; 1 px tolerance), then after 0.4 s what
//             every Scaleform movie the game talked to in the last 2 s reports as _root._xmouse / _ymouse, against
//             the stage point expected from Stage.visibleRect (logged; a movie whose mouse never moves is "not fed")
//   setcursor the game's SetCursorPos import at the middle of its window must put the Windows cursor in the middle of
//             the picture (1 px)
// "ResTest: RESULT PASS|FAIL" after each run (PASS: every GetCursorPos / SetCursorPos check right, and at least one
// movie followed the pointer at every point inside the picture when any was readable; a point on a black bar is
// logged only: the movies keep their last pointer there). Afterwards it watches the back buffer size for 15 minutes:
// when it changes (Options > Video applies a new resolution live, fixes/resolution.cpp), the state and cursor checks
// run again ("run 2", ...).
// [Borderless] off: the state is the game's own window (exclusive fullscreen or its window; the display line says
// "(borderless off)") with the device's back buffer, and the cursor / movie checks run the same (nothing maps the
// pointer there, so the game must see client pixels) - only while the back buffer equals the client area, else
// state only.
// "live=<w>x<h>,<w>x<h>" (up to 6): after each finished run, the next size is asked for through the game's
// setDisplayResolution (what the options slider calls), then back to the size of run 1: "ResTest: live change to
// WxH asked for", then "ResTest: live change to WxH: device reset WxH (as asked) ... run N" and run N, or
// "no device reset after 12 s" and "RESULT FAIL". The probe's sizes are never saved to options.dopt (the options
// writer keeps the size the file had, unless the player picks one in Options > Video); "live changes done" at the end.
// "vsync=0,1" / "fullscreen=0,1" (after the live sizes): each value is set through the options screen's own path
// (updateVSync / setDisplayFullscreen, fixes/displaymode.cpp), then back to the value at the start: "ResTest: VSync
// on asked for", "... applied N s after asking", then checks - VSync: the present interval in effect (ONE / IMMEDIATE)
// and the frame rate over 2 s (frame cap lifted) against the monitor's refresh rate (with v-sync: not above it;
// without: logged); Fullscreen: swap effect COPY has 1 back buffer, the device windowed under borderless (exclusive
// when asked with borderless off), the window framed or full-screen as asked, never topmost, covering the monitor /
// centred in the work area with the client at the back buffer size, then a full run (state, cursor, movies). A
// "RESULT PASS|FAIL" per step; "toggles done" with what the options file keeps (the probe's values are never saved).
// To set the resolution for a session: "res=<w>x<h>" in the flag file (e.g. "delay=20 res=1920x1200"; read at
// DllMain, never saved: the options file keeps its size), or the game's option (Options > Video, live), or options.dopt
// while the game is closed (height at 0x25, width at 0x29, little-endian uint32).
#include <string>

namespace restest {
// After the fixes. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace restest
