#pragma once
#include <climits>
#include <cstdint>
#include <string>

namespace fixes::cursor {
// Keeps the ShowCursor display count in [-1, 0] (the game's do-while loops drifted it by one a frame) and the Windows
// cursor visible over the game's window while another window is active (always on; an import hook of ShowCursor), and logs a "Cursor:" state line when the menu window in front or the focus changes. Run on the hook
// thread, after gamestate and background.
void Install();

struct State {
    bool infoOk = false;       // GetCursorInfo worked
    bool showing = false;      // CURSOR_SHOWING
    void* shape = nullptr;     // hCursor
    unsigned flags = 0;        // CURSORINFO flags
    int count = INT_MIN;       // the game thread's ShowCursor count after its last call, INT_MIN = no call seen yet
    int gameWants = -1;        // the game's own decision (input controller +0x48): 1 show, 0 hide, -1 unknown
    bool gameActive = false;   // a window of the game is the foreground window
    uint32_t hidesSkipped = 0; // the game's ShowCursor(FALSE) calls skipped while another window was active
    int countMin = INT_MAX;    // lowest / highest count after a hooked call since startup (INT_MAX / INT_MIN = none)
    int countMax = INT_MIN;
    uint32_t corrections = 0;  // extra ShowCursor calls made to keep the count in [-1, 0]
};
// Any thread.
State Read();
// "shown (flags 0x1, shape arrow), ShowCursor count 0 (range -1..0, 3 corrections), game wants it shown 1, ..." for logs.
std::string Describe(const State& s);
}  // namespace fixes::cursor
