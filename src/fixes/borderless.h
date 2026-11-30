#pragma once
struct HWND__;

namespace fixes::borderless {
// Must run before the game creates its window or its DXGI factory, i.e. from DllMain.
void Install();
// [Borderless] Enabled (the hooks are in place).
bool Enabled();
// The game's main window if borderless is on and the window was created (else null). For the graphics self-test.
HWND__* Window();
// The client size the game sees (its back buffer size; the real client size when they are the same). False if
// borderless is off or the window doesn't exist yet. For probes that map Scaleform's stage to the game's pixels.
bool GameClientSize(int& w, int& h);

// For the resolution probe (restest).
struct Status {
    HWND__* window = nullptr;
    bool framed = false;                         // framed window (the game's Fullscreen option off), else full-screen
    int askW = 0, askH = 0;                      // client size the game asked for (its resolution option)
    int winX = 0, winY = 0, winW = 0, winH = 0;  // window rectangle (screen)
    int clientW = 0, clientH = 0;                // real client size
    int bbW = 0, bbH = 0;                        // back buffer
    bool scaled = false;                         // back buffer != client
    bool fitted = false;                         // Present gets a destination rectangle (aspect kept)
    int fitX = 0, fitY = 0, fitW = 0, fitH = 0;  // back buffer rectangle in client pixels
    bool presentDest = false;                    // the last Present used it
    int swapEffect = 0, bufferCount = 0;         // as set at the last CreateDevice / Reset
};
Status GetStatus();
// The cursor as the game reads it (its GetCursorPos import: client origin + back buffer pixels), and setting it the
// way the game does (its SetCursorPos import).
bool GameGetCursorPos(long& x, long& y);
bool GameSetCursorPos(int x, int y);
}  // namespace fixes::borderless
