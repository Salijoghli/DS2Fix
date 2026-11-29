#pragma once
// Mouse cursor rules (src/fixes/cursor.cpp, src/menu/menu.cpp, src/cursortest.cpp). Pure, unit tested
// (tests/test_cursor.cpp) without a game.
//
// The game shows the Windows cursor itself: its window class has no cursor, it sets the arrow once at startup
// (SetCursor(LoadCursor(IDC_ARROW)), 0x1400A38BA) and answers WM_SETCURSOR with TRUE without setting a shape, so the
// shape stays whatever was set last on its window thread. Whether the cursor shows is the ShowCursor count, which the
// game drives every frame (ShowCursor(TRUE) until >= 0 in menus, ShowCursor(FALSE) until < 0 in gameplay; see
// patches::kCursorControllerRef).
//
// Those loops are do-while loops (0x14026A309 / 0x14026A338: call, test, jump back), so the game makes one call every
// frame even when the count is already on the right side: the real Windows display count went down by one per frame in
// gameplay and up by one per frame in menus (-11000 after a few minutes of play, +1400 after 20 s in the pause menu).
// The game's own loops cross back over zero on a change, but anything that shows the cursor with a single
// ShowCursor(TRUE) could not (the background fix below gave up after 64 shows: the cursor stayed hidden over the game
// while another window was active). The ShowCursor hook keeps the count in [-1, 0] (Bounded).

namespace cursorlogic {

// The game's ShowCursor(FALSE) while another window is active: skipped, the cursor kept visible instead. The game hid
// the cursor over its (borderless, full monitor) window only because the focus-loss suspend no longer pauses it: before,
// the suspend raised the pause count and a paused game shows the cursor. Returns true when the call is to be replaced.
inline bool KeepVisible(bool show, bool gameActive) { return !show && !gameActive; }

// What the game's `while (ShowCursor(FALSE) >= 0)` loop gets back when its hide is skipped: below 0, so it stops.
constexpr int kSkippedHideResult = -1;

// The display count the hook keeps: -1 hidden, 0 shown.
constexpr int kHiddenCount = -1, kShownCount = 0;
// Most extra calls one hooked call makes to bring the count back (later calls go on from there).
constexpr int kMaxCorrections = 4096;

// The game's ShowCursor(show) with the count kept in [-1, 0]: `real(show)` once, then the other way until the count
// is back at -1 (a hide that went below it) or 0 (a show that went above it). The result is what Windows returned
// last, what the game's loop tests. `corrections` gets the number of extra calls.
template <class Real>
int Bounded(bool show, Real&& real, int& corrections) {
    corrections = 0;
    int c = real(show);
    if (show)
        while (c > kShownCount && corrections < kMaxCorrections) c = real(false), ++corrections;
    else
        while (c < kHiddenCount && corrections < kMaxCorrections) c = real(true), ++corrections;
    return c;
}

// The game's hide skipped while another window is active: the count brought to 0 (shown) from either side.
template <class Real>
int Shown(Real&& real, int& corrections) {
    corrections = 0;
    int c = real(true);
    while (c < kShownCount && corrections < kMaxCorrections) c = real(true), ++corrections;
    while (c > kShownCount && corrections < kMaxCorrections) c = real(false), ++corrections;
    return c;
}

// The probe's bound on the count (the hook keeps [-1, 0]; one off either way is still a single call from right).
constexpr int kProbeMin = -2, kProbeMax = 1;
inline bool CountInBounds(int lo, int hi) { return lo >= kProbeMin && hi <= kProbeMax; }

struct Sample {
    bool gameActive = false;  // a window of the game is the foreground window
    bool f2Open = false;      // the DS2Fix (ImGui) menu draws its own cursor: the Windows cursor is hidden on purpose
    bool menuNeeds = false;   // a game menu is up (pause menu, character / inventory / map screens, radial menu)
    bool showing = false;     // GetCursorInfo: CURSOR_SHOWING
    bool shapeSet = false;    // GetCursorInfo: a cursor shape (hCursor != NULL)
};

inline bool Visible(const Sample& s) { return s.showing && s.shapeSet; }

// Why the cursor is wrong for this sample, or nullptr if it is right (or the sample can't tell: another window is
// active, so GetCursorInfo describes that window's cursor).
inline const char* Problem(const Sample& s) {
    if (!s.gameActive) return nullptr;
    if (s.f2Open) return Visible(s) ? "the Windows cursor shows next to the DS2Fix menu's own cursor" : nullptr;
    if (!s.menuNeeds) return nullptr;  // gameplay: the game hides it
    if (!s.showing) return "hidden in a menu (ShowCursor count below 0)";
    if (!s.shapeSet) return "no cursor shape in a menu (SetCursor(NULL) left behind)";
    return nullptr;
}

}  // namespace cursorlogic
