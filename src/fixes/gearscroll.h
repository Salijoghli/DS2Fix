#pragma once

namespace fixes::gearscroll {
void Install();
void Reload();  // re-read settings (menu)
// The keyboard / mouse gear-use filters; after keybinds::Install (keycombos' filters run first).
void InstallInputFilters();
// Gear wheel with one focus target (F2 Dev > Testing, on by default): during focus (lock-on) a wheel notch that
// switched no target (only one in reach) switches gear; off = the wheel is the game's during focus.
// Middle-click split: stop first (F2 Dev > Testing, on by default): the keyboard move stick reads zero for a few
// frames before DS2Fix's middle click uses Soul Splitter; off = it is used at once.
bool SplitStill();
void SetSplitStill(bool on);
// Controller gear button with Soul Splitter selected (F2 Dev > Testing, on by default): the pad's gear button (RT)
// splits / rejoins as middle click does (hidden from the game then); off = it goes to the game, which can't use Soul
// Splitter (as before). The gear button is the one Use gear is on (fixes::padbinds: RT unless the controller
// bindings moved it).
bool PadSplitter();
// The controller buttons DS2Fix's gear stepping takes in gameplay ([Gear] ControllerNext / ControllerPrev, XInput
// button bits; 0 = none). Any thread.
unsigned short PadStepButtons();
unsigned short PadNextButton();  // the next-gear one of them
unsigned short PadPrevButton();  // the previous-gear one
void SetPadSplitter(bool on);
// Gear inputs follow Key Bindings (F2 Dev > Testing, on by default): every keyboard key / mouse button bound to the
// game's "use gear" command (gameplay context) splits / rejoins a selected Soul Splitter as middle click did, and the
// middle click only when it is that input; DS2Fix's wheel gear stepping only while the wheel carries no game command
// but the lock-on target switch. Off = the middle click and the wheel always (0.7).
bool AnyGearKey();
void SetAnyGearKey(bool on);
// Probe: the gear-use inputs as read from the input map (VK codes, one per byte; 0 = none read).
unsigned GearInputsPacked();
// The mouse wheel is bound to a game command other than the lock-on target switch (e.g. the game's own gear scroll):
// DS2Fix's wheel gear stepping leaves it to the game (with the switch above on).
bool WheelLeftToGame();
// Probe: controller gear button presses that used Soul Splitter so far.
unsigned PadSplitterUses();
bool FocusWheelGear();
void SetFocusWheelGear(bool on);

// For the horse test probe (horsetest.cpp).
bool Riding();           // the gear owner rides Despair (as last seen in gameplay)
bool InstantSelected();
// Carried objects win over Soul Splitter (F2 Dev > Testing, on by default): while Death carries something (the game's
// isCarrying) the middle click / gear key go to the game (throw) instead of Soul Splitter.
bool CarryWins();
void SetCarryWins(bool on);
// Deathgrip enemy targets win (F2 Dev > Testing, on by default): with Deathgrip the gear under Soul Splitter and a
// creature in its target record, the middle click / gear key go to the game (Deathgrip) instead of Soul Splitter.
// Not while split: then the press rejoins (splitterclicklogic.h EnemyTarget).
bool EnemyWins();
void SetEnemyWins(bool on);
// Probe: Death carries something (as of the last frame with Soul Splitter selected), and who gets the middle click
// (splitterclick::Pass).
bool Carrying();
int ClickPass();
// Probe: Death is split by Soul Splitter (the player data's split flag, as of the last frame with Soul Splitter selected).
bool SplitNow();
// Probe: middle clicks that used Soul Splitter so far; the gear owner's current move state and its desc.
unsigned SplitterClicks();
bool MoveState(void** state, void** desc);  // DS2Fix has instant gear (Soul Splitter) selected for middle click
void* Owner();           // the gear owner (the player), as captured from the game's getActiveGear calls
// Game thread: radial slot of the active gear (0 Redemption, 1 Deathgrip, 2 Interdiction / Soul Splitter,
// 3 Voidwalker), -1 none or other gear, -2 no live gear owner.
int ActiveRadialSlot();
// Photo mode probe (phototest.cpp), game thread: selects the owned gear of a radial slot (as above) with the game's own
// setter, as a gear key would. False: no live gear owner, not owned, or the game refuses a gear change now.
bool TestSelectGear(int slot);
// Deathgrip probe (griptest.cpp), game thread: the gear owner's Deathgrip gear (the lookup the game's
// GhostHookConditional calls) and its target record fields (type, target-valid flag). False if not found.
bool DeathgripTarget(void** gear, int* type, bool* valid);

// Gear refresh after a story swap (#48, Lilith's Voidwalker -> Phasewalker): on by default; F2 Dev > Testing switches
// it until confirmed in game. Any thread.
bool GearRefresh();
void SetGearRefresh(bool on);
struct GearSwapInfo {
    unsigned swaps = 0, refreshes = 0;  // swaps seen / refreshes run so far
    int slot = -1;                      // radial slot of the last swap
    int equipped = -1, active = -1;     // after the last refresh: the new item equipped / the active gear (-1 unknown)
    bool pending = false;               // a refresh waits for gameplay
};
GearSwapInfo GearSwapNow();  // game thread
// Game thread: the gear as of the last look ("Redemption (equipped) [active], ..."), the item count (-1 = not read).
int GearSummary(char* out, size_t cap);
}
