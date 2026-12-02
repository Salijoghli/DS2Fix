#pragma once

namespace fixes::gamestate {
// Is the player really in gameplay (in control of Death), or is a menu, NPC dialogue, cutscene or loading screen up?
// Features that act on gameplay input (gear switching) ask InGameplay(); menu features (menu scrolling) ask InMenu().
// Both are worked out once per frame on the game thread, from the game's own state; any thread may read them.
void Install();  // before the features that ask (it registers its frame listener first)

// From itemhelp's WindowManager hooks (game thread): the WindowManager, and the name a window object was looked up by.
void NoteWindowManager(void* wm);
void NoteWindowName(void* window, const char* name);

bool InGameplay();
// Paused (pause menu, character / inventory / options screens, radial menu), loading, out of the world (no HUD), or a
// menu window in front (merchant, Vulgrim, trainer, tome, chronicle, ...). Not cutscenes / NPC dialogue.
bool InMenu();
// Game thread: why it's not gameplay ("paused", "menu window ui_vulgrim_menu/vendermenu", ...), "" in gameplay.
const char* Reason();
// Game thread: name of the menu window in front ("ui_inventory/CharacterMenu_Character", ...), "" if none or unknown.
const char* ActiveWindowName();
// Live reads of the WindowManager (game thread; nullptr before it was found / when none): the active window and the
// overlay window right now (not as of the frame start), and the name a window object was looked up by (nullptr if
// unknown). For features that must see a window open or close within the frame (shop popups).
void* WindowManager();
void* ActiveWindowNow();
void* OverlayWindowNow();
const char* WindowName(void* window);
// Window names ui_hud/hud* are the gameplay HUD.
bool IsHudWindow(const char* name);
// Game thread, live: a menu window (active or overlay, not the HUD) is up now; its name ("(unnamed)" if unknown) in
// *name. For fixes that must not act while a popup or menu shows.
bool MenuWindowUpNow(const char** name = nullptr);
// Game thread, live: the window popWindow would go back to (the top of the WindowManager's stack under the active
// window: +0x38 array, +0x40 count), nullptr if the stack is empty or unreadable.
void* WindowUnderActiveNow();
}  // namespace fixes::gamestate
