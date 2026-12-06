#pragma once
// Photo mode: the "Photo mode" row of the pause menu (menu/native.cpp; no gameplay key). The game resumes, DS2Fix
// freezes the world at once (framelimiter::SetFreeze, as the camera editor's F), hides the HUD and replaces the
// rendered view with a free camera (camera::SetFreeCam); characters stay unfaded and the near plane comes closer for
// close-ups. Button prompts for the device in use show over the game; filters, grain and the brightness / contrast /
// saturation adjustments come from postfx::SetPhoto, hiding Death (all his bodies while split by Soul Splitter,
// with everything he carries and a pickup gun in his hands) from appearance::SetDeathHidden. Screenshots are PNG
// files in Pictures\DS2Fix photos (also added to the Steam screenshot library), taken from the back buffer before the
// prompts are drawn. Esc (pad B)
// puts everything back and opens the pause menu again; a loading screen or a cutscene / dialogue camera also ends it.
// The window losing focus (alt-tab, the Windows key) does not: photo mode stays as it is and only stops reading input
// until the window is back. See photomode.cpp.

#include <cstdint>

struct IDirect3DDevice9;

namespace menu::photomode {
void InstallEarly();  // key filter and game-thread tick; with menu::InstallEarly
// The row's action (any thread; the row hands the game its Resume choice): enter once the game is back in gameplay.
void Open();
// A game is loaded, its gameplay camera is the rendered one, no loading screen and nothing else holds the overlay;
// photo mode is idle or opening the pause menu again after leaving (that menu offers the row too).
bool Available();
bool Active();  // photo mode is up (input to the game blocked)
bool Busy();    // entering, up, or leaving (until the pause menu is back)

// For menu.cpp, on the Present thread: Update runs photo mode every frame (and takes a requested screenshot before
// anything of the overlay is drawn); true when the prompts are to be drawn this frame. Draw draws it.
bool Update(IDirect3DDevice9* device);
void Draw();

// Photo mode probe switches (not saved; on by default), applied from the next frame on: characters keep from fading
// out near the camera, the near plane is lowered for close-ups, and G also hides the effects on Death.
void SetKeepUnfaded(bool on);
void SetCloseNear(bool on);
bool CloseNear();
// G (hide Death) also keeps the effects on him from being drawn (Deathgrip / Voidwalker hand effects, weapon trails and
// glows); off: only his mesh parts, as before. Switching it while he is hidden applies at once.
void SetHideEffects(bool on);
bool HideEffects();

// ---- In-game check (phototest.cpp)
struct Status {
    bool active = false, busy = false;
    float pos[3] = {};
    float yaw = 0, pitch = 0, roll = 0, fovScale = 1;
    int filter = 0;
    float vignette = 0;
    float grain = -1;  // photo grain (-1: [PostFX] FilmGrain as set)
    float brightness = 1, contrast = 1, saturation = 1;
    bool unfocused = false;    // the window isn't active (input not read)
    unsigned inputFrames = 0;  // frames whose input was read
    unsigned grabs = 0;        // frames read by TestGrab
    bool deathHidden = false;
    bool deathVisualFound = false;
    unsigned shots = 0;       // screenshots saved since startup
    unsigned shotErrors = 0;  // screenshots that failed
    char lastShot[520] = {};  // UTF-8 path of the last saved one
    char lastSteam[96] = {};  // its Steam screenshot library result ("added to Steam screenshots" or why not)
    bool controlsShown = true;   // the button prompts (H / Back)
    int device = 0;              // prompts for: 0 keyboard / mouse, 1 Xbox pad, 2 PlayStation pad
    unsigned nearFadeSkips = 0;  // character draws whose near fade was kept off (counts up since startup)
    float nearFadeMaxStart = 0;  // the largest NearFadeStartDistance kept off since photo mode opened
    float nearPlane = 0;         // the near plane the game got last
};
Status GetStatus();
// Moves the camera along its own forward / right / world up axes (game units) and turns it (degrees); sets the FOV
// scale; picks a filter / vignette; hides Death. TestSetAdjust: brightness / contrast / saturation and the grain
// choice (0 as set, 1 off, 2..4 light..strong).
void TestMove(float forward, float right, float up, float yaw, float pitch, float roll);
void TestSetLook(float fovScale, int filter, float vignette, bool hideDeath);
void TestSetAdjust(float brightness, float contrast, float saturation, int grain);
void TestShot();
// Puts the camera distance units in front of Death's focus point, level, looking at him (and Death shown).
void TestCloseUp(float distance);
void TestShowControls(bool shown);  // as H: the button prompts shown / hidden (the check's screenshots)
void TestExit();                // as Esc
void TestFocusLoss(bool lost);  // as the window losing focus (true) / getting it back (false)
// Frame reads: TestGrab reads the back buffer at the next frame (as a screenshot would, before the prompts);
// TestFrameDiff compares the last two reads (false: fewer than two, or of different sizes).
void TestGrab();
struct FrameDiff {
    int w = 0, h = 0;
    uint64_t pixels = 0, changed = 0, over8 = 0;  // pixels; any channel differs; by more than 8 of 255
    int maxDiff = 0;
    double meanAbs = 0;  // mean absolute difference per channel (0..255)
};
bool TestFrameDiff(FrameDiff& out);
}  // namespace menu::photomode
