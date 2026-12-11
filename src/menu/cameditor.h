#pragma once
// Live camera editor: tune the camera while looking at the game. Opened from the "Camera editor" row (Controls >
// Camera, in the Mod Settings page and the F2 menu; it has no key of its own). It closes the menus (their own Back,
// the pause menu not drawn on the way; see cameditor.cpp), then shows a small panel over the game with FOV, distance,
// height, side offset, aim camera strength and shake. The values apply live (camera::SetLive / fov::SetScaleLive) and
// DS2Fix.ini is written only by Save; Cancel puts back the values the editor opened with. See cameditor.cpp.

namespace menu::cameditor {
void InstallEarly();  // key filter (Esc / Enter releases after closing); with menu::InstallEarly
// The rows' action: open the editor at the next frame (any thread). Ignored unless Available().
void Open();
// A game is loaded and its gameplay camera is the rendered one (not the title menu, a cutscene, a loading screen).
// The rows are greyed out otherwise. Any thread.
bool Available();
// The panel is up (input to the game blocked). Busy(): opening, open, or holding input until Esc / Enter are up.
bool Active();
bool Busy();

// Direct closing (camedopenlogic.h): F2 Dev > Testing switch "Camera editor: no pause menu on the way" (on by
// default, not saved); off = Esc presses as before. Any thread.
bool DirectClose();
void SetDirectClose(bool on);
// For the menu hooks on the game thread (menu/modpage.cpp, menu/native.cpp) while the editor closes the menus
// directly: Hide = the pause list is not drawn; HideAndBack = also the page / pause list get their own Back now.
enum class MenuClose { None, Hide, HideAndBack };
MenuClose MenuCloseNow();
// The hook saw its menu while closing (kind 0 the Mod Settings page, 1 a pause list), and whether it sent its Back.
void NoteMenu(int kind, bool backSent);

// For menu.cpp, on the Present thread: Update runs the editor every frame and returns true when the panel is to be
// drawn this frame; Draw draws it inside the overlay's ImGui frame.
bool Update();
void Draw();

// ---- In-game check (camedtest.cpp). Rows: 0 FOV, 1 distance, 2 height, 3 side offset, 4 shake.
constexpr int kRows = 5;
struct Status {
    bool active = false;
    float values[kRows] = {};  // what the editor applies now (ini units: FOV scale, distance factor, ..., percent)
    float opened[kRows] = {};  // the values it opened with (Cancel puts these back)
    bool hudHidden = false;    // the editor hides the HUD (H shows it)
    bool frozen = false;       // the editor holds the world frozen (F)
    unsigned drawn = 0;        // frames the panel was drawn since it opened
    float orbitYaw = 0, orbitPitch = 0;
    int escTaps = 0, pageBacks = 0, listBacks = 0;  // how the last opening closed the menus
};
Status GetStatus();
const char* RowName(int row);
float RowMin(int row);
float RowMax(int row);
float RowDefault(int row);
// The same steps as the keys (dir -1 / +1, coarse = Shift), and a direct value; Close is Enter (save) / Esc (cancel).
void TestAdjust(int row, int dir, bool coarse);
void TestSet(int row, float value);
void TestOrbit(float yawDeg, float pitchDeg);
void TestFreeze(bool on);
void TestClose(bool save);
}  // namespace menu::cameditor
