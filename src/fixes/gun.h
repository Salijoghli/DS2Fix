#pragma once
// Pickup guns ([Gun] in DS2Fix.ini; "Controls > Guns"): no recoil kick and steady aim (always on), aim circle
// size (every aimed gear: Redemption, Deathgrip, Voidwalker, the pickup guns), hold to drop, no aim while Soul
// Splitter is selected.
// See gun.cpp.

namespace fixes::gun {
void Install();
void Reload();  // re-read settings (menu)
// The pickup gun in Death's hands (the game's input context is the gun one), nullptr if none. Game thread.
void* HeldGun();
// The aim camera ran its reticle step in the last 0.25 s (Death is aiming something). Any thread.
bool AimingNow();
// Soul Splitter and aim (F2 Dev > Testing "Splitter: aim can always be left", on by default): with Soul Splitter
// selected the aim key, gear key and middle click only keep aim mode from starting; while the aim camera is up they
// reach the game, so the aim can be toggled off / fired (splitteraimlogic.h). Off = always held back (could stick).
bool AimLeave();
// Hold to drop for every pickup gun (F2 Dev > Testing, on by default; gunpresslogic.h): a keyboard / mouse interact
// press with a gun in hand is held back from its start; the context manager acts on it (chest, item, lever, NPC);
// held for the hold time it reaches the game, which drops the gun. Off = only through the game's interact handler
// (works for Salvation, not for the DLC demon gun, which drops on the raw press).
bool HoldAllGuns();
void SetHoldAllGuns(bool on);
// Gun on a split body (F2 Dev > Testing, on by default): the game's input context is 6 (gun keys) also when the gun
// is held by the Soul Splitter body you control; off = the game's answer (0 there: on-foot keys).
bool SplitBodyGun();
void SetSplitBodyGun(bool on);
// Aim target name at lock-on size (F2 Dev > Testing, on by default): while aiming, the lock-on reticle over the aimed
// target (name, level, health) gets the fixed {1, 1} scale it has when locked on, not the aim camera's UI scale pair.
bool AimTargetScaleFix();
void SetAimTargetScaleFix(bool on);
void SetAimLeave(bool on);

// Earth gun probe only (earthguntest.cpp). Game thread for everything that touches the game.
namespace test {
// On: act like the game (recoil kick, movement spread, drop on a tap) whatever the ini says; off: the ini again.
void ForceGame(bool on);
struct Stats {
    void* weapon = nullptr;    // the last pickup gun (UseAmmo set) whose update ran, null = none seen yet
    void* desc = nullptr;      // its RangedWeaponDesc
    unsigned updates = 0;      // weapon updates of pickup guns seen
    unsigned recoilStarts = 0;   // recoil kicks the game started (animation event)
    unsigned recoilSkipped = 0;  // ... of those, skipped (no recoil)
    double lastRecoilT = -1;     // timing::Seconds of the last kick start (kept or skipped)
    float lastRecoilUp = 0;      // the last kick's target height (weapon +0x568), 0 when skipped
    unsigned scatterSkips = 0;   // weapon updates whose movement spread step was skipped (steady aim)
    unsigned shotSpreadSkips = 0;  // shots in a row whose spread growth was skipped (steady aim)
    unsigned presses = 0;        // interact key presses seen while holding a gun (input context 6)
    int pressContext = -1;       // the player's active context type at the last such press (0 = none: drops)
    bool pressGated = false;     // ... the game's drop was cancelled for it (short press)
    bool pressUsed = false;      // ... the context manager used it instead (chest, item, lever, ...)
    unsigned pressesUsed = 0;    // presses with a gun whose drop was cancelled and the context manager used
    unsigned tapsHeld = 0;       // presses whose drop was cancelled and that ended before the hold time
    unsigned holdsPassed = 0;    // presses held to the hold time (the drop then goes through)
    unsigned jumpPresses = 0;    // jump key presses seen while holding a gun
    double lastJumpPress = -1;   // timing::Seconds of the last one
    bool hooked[3] = {};         // recoil, movement spread, command query hooks in place
};
Stats Get();
// The aim camera's last reticle step (game thread; Deathgrip probe).
struct AimInfo {
    void* item = nullptr;  // the aimed item (TargetCameraState +0x130)
    int state = -1;        // the reticle state of that step (Reticle_Init's first argument when it changes)
    int lastState = -1;    // the state stored by the step before
    float scale = 0;       // the reticle scale the game computed (before the aim circle size)
    unsigned steps = 0;    // reticle steps seen
};
AimInfo Aim();
// Aim key presses with Soul Splitter selected (splitaimtest probe; game thread).
struct SplitAimStats {
    unsigned aimKeyBlocked = 0;  // held back (no aim up: it would start aim on the gear under Soul Splitter)
    unsigned aimKeyPassed = 0;   // passed because aim was up (to leave it)
    double lastPassT = -1;       // timing::Seconds of the last passed press
};
SplitAimStats SplitAim();
// The player's active context type (PlayerContextMan +0xD0: 0 none, 7 pickup item, 12 NPC, 15 pick up the gun, ...),
// -1 if there is no player.
int ContextType();
// What the interact key does in gameplay: the player's context manager acts on its current target (talk to the NPC,
// open the chest, ...). True if it did something. Game thread (shoptest opens Vulgrim's conversation with it).
bool Interact();
// Jump with a gun (candidate, test only): on, a jump key press with a gun held calls the player's forceJump (the
// script native's character vtable slot 0x610). Returns how many calls were made.
void TryForceJump(bool on);
unsigned ForceJumps();
// The game's input context now (6 = a pickup gun in hand), -1 if unknown.
int InputContextNow();
// The hold to drop in ms as it applies now (0 while ForceGame is on).
int HoldMs();
// The player character (the game's getPlayer), 0 if none.
void* Player();
}  // namespace test
}  // namespace fixes::gun
