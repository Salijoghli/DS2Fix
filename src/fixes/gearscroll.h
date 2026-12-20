#pragma once

namespace fixes::gearscroll {
void Install();
void Reload();  // re-read settings (menu)
// The keyboard / mouse gear-use filters; after keybinds::Install (keycombos' filters run first).
void InstallInputFilters();
// Gear wheel with one focus target (always on): during focus (lock-on) a wheel notch that switched no target (only one
// in reach) switches gear.
// Middle-click split stops first (always on; dev sw=splitstill for comparisons): the keyboard move stick reads zero for a few
// frames before DS2Fix's middle click uses Soul Splitter; off = it is used at once.
bool SplitStill();
// No active gear under a selected Soul Splitter (on by default; dev sw=nounder).
void SetClearUnder(bool on);
void SetSplitStill(bool on);
// The controller buttons DS2Fix's gear stepping takes in gameplay ([Gear] ControllerNext / ControllerPrev, XInput
// button bits; 0 = none). Any thread.
unsigned short PadStepButtons();
// [Gear] ControllerHold in use: the Wrath button held + a potion button steps gear (gearcombologic.h); never while
// PadStepButtons names a button. Any thread.
bool PadHold();
unsigned short PadNextButton();  // the next-gear one of them
unsigned short PadPrevButton();  // the previous-gear one
// Controller gear button with Soul Splitter selected: the pad's gear button (the one Use gear is on, fixes::padbinds:
// RT unless the controller bindings moved it) splits / rejoins as middle click does (hidden from the game then).
// Gear inputs follow Key Bindings: every keyboard key / mouse button bound to the game's "use gear" command (gameplay
// context) splits / rejoins a selected Soul Splitter as middle click did, and the middle click only when it is that
// input; DS2Fix's wheel gear stepping only while the wheel carries no game command but the lock-on target switch.
// Probe: the gear-use inputs as read from the input map (VK codes, one per byte; 0 = none read).
unsigned GearInputsPacked();
// The mouse wheel is bound to a game command other than the lock-on target switch (e.g. the game's own gear scroll):
// DS2Fix's wheel gear stepping leaves it to the game.
bool WheelLeftToGame();
// Probe: controller gear button presses that used Soul Splitter so far.
unsigned PadSplitterUses();

// For the horse test probe.
bool Riding();           // the gear owner rides Despair (as last seen in gameplay)
bool InstantSelected();
// The gear icon shows Soul Splitter, or did less than 0.6 s ago (HUD: Redemption's ammo pips stay hidden). Game thread.
bool InstantInIcon();
// Carried objects win over Soul Splitter (F2 Dev > Testing, on by default): while Death carries something (the game's
// isCarrying) the middle click / gear key go to the game (throw) instead of Soul Splitter.
bool CarryWins();
void SetCarryWins(bool on);
// Deathgrip enemy targets win (always on; off only for comparisons, dev sw=enemywins=0): with Deathgrip the gear under Soul Splitter and a
// creature in its target record, the middle click / gear key go to the game (Deathgrip) instead of Soul Splitter.
// Split: the press rejoins unless the record's target is something other than the soul not in control (Death's stone
// body, a creature): then Deathgrip, as the Deathgrip mark on screen promises (F2 Dev > Testing "Split: Deathgrip
// target wins", dev sw=splitgrip; splitterclicklogic.h EnemyTarget).
bool EnemyWins();
void SetEnemyWins(bool on);
bool SplitGrip();
void SetSplitGrip(bool on);
// Probe: Death carries something (as of the last frame with Soul Splitter selected), and who gets the middle click
// (splitterclick::Pass).
bool Carrying();
int ClickPass();
// Probe: Death is split by Soul Splitter (the player data's split flag, as of the last frame with Soul Splitter selected).
bool SplitNow();
// Probe: middle clicks that used Soul Splitter so far; the gear owner's current move state and its desc.
unsigned SplitterClicks();
bool MoveState(void** state, void** desc);  // DS2Fix has instant gear (Soul Splitter) selected for middle click
void* Owner();  // the gear owner (the player) from the game's getActiveGear calls; null while it is gone or taken apart
// Game thread: radial slot of the active gear (0 Redemption, 1 Deathgrip, 2 Interdiction / Soul Splitter,
// 3 Voidwalker), -1 none or other gear, -2 no live gear owner.
int ActiveRadialSlot();
// Photo mode probe, game thread: selects the owned gear of a radial slot (as above) with the game's own
// setter, as a gear key would. False: no live gear owner, not owned, or the game refuses a gear change now.
bool TestSelectGear(int slot);
// Deathgrip probe, game thread: the gear owner's Deathgrip gear (the lookup the game's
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
