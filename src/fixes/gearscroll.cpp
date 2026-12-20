// Switch the active gear with the mouse wheel or controller buttons during gameplay.
//
// The active gear is the item middle click uses (Redemption, Deathgrip, Voidwalker, ...; shown top right on the
// HUD). Scrolling (or the configured controller buttons) steps through the gear the Tab radial menu shows, in the
// radial's order, in a loop. Holdable gear is made active through the game's own setter, so the HUD icon follows.
//
// The list is the radial's own (gearlist.h): its fixed class names per gear slot, matched with the game's class isA
// by name. Gear the radial doesn't show is skipped, such as the story's stand-in Interdiction stone
// (items/item_interdictorstone, given before the real gear_deadlords/gear_deadlords: it has Interdiction's name and
// icon but does nothing when used). If such an item is active (selected by an older DS2Fix), the next step goes to
// the first (or last) radial gear.
//
// Instant-use gear (Soul Splitter) can't be held: the game's setter uses it on the spot. When the loop reaches it,
// DS2Fix selects it itself: the real active gear stays as it was, the top-right icon shows the instant item
// (HudActiveGear's setGearIcon), and middle click triggers it through the setter instead of using the real gear.
// Moving on restores the real gear (re-activated so the HUD redraws its icon). While split, the game controls a
// different gear owner (each split body has its own copy of the gear); the selection follows the body you control.
// The game's own gear selection (the Tab radial, a gear hotkey) ends DS2Fix's Soul Splitter selection: DS2Fix hooks
// the setter (patches::kSetActiveGear) and a call it didn't make, for a holdable gear of the body Soul Splitter is
// selected on, drops the selection (0.15 s later: a call right before mounting Despair is the horse script setting
// Redemption, and the selection is put aside for the ride instead) and redraws that gear's icon. Picking the gear
// that was under Soul Splitter (the
// usual case: Redemption) left the active gear unchanged, so the selection stayed: the aim key was ignored ("Soul
// Splitter is selected") and middle click split, while the player had picked Redemption (v0.6.0-90 report, "aim
// doesn't work at all"). For 2 s after DS2Fix used Soul Splitter (split / rejoin) such calls are only logged, in case
// the game sets the bodies' gear itself then.
//
// The owned gear is read from the inventory the same way the game's getGearByHotKey does (gear class, available),
// then picked like the radial does. The gear owner (`this`) is captured from the game's own getActiveGear calls.
//
// Not while riding Despair. Mounting, the horse's script makes Redemption the active gear (despair/despair: the
// prior gear type is kept and set again on dismount), and the game's setActiveGear refuses every gear without
// MountEquippable while the gear owner's "mounted" flag is set (owner +0x9F0 bit 5, read from the setter's own check):
// only Redemption has it. So on the horse the wheel can't change anything, except that the loop would reach Soul
// Splitter, which DS2Fix selects itself: the middle click then went to the setter (refused) instead of firing
// Redemption, and the shot was lost. A wheel notch is easy to roll by accident when clicking the wheel to fire. While
// mounted the wheel and the controller buttons are left alone (the game's own D-pad use passes), an instant-gear
// selection is dropped and middle click goes to the game. It comes back 1 s after getting off the horse (on the body
// you then control, if it has Soul Splitter): riding dropped it for good, which read as Soul Splitter getting lost
// (live_1205 report: split, then Despair, 12:28:13).
//
// The controller: RT (the game's gear button on the pad) with Soul Splitter selected went to the game, which can't use
// it (it isn't the active gear; the gear button is held back, see GearButtonDetour), so a controller player who stepped
// to Soul Splitter with the D-pad never split (0.7 report "Soul Splitter: nothing works"). A pad state filter now
// takes an RT press as a middle click is taken: the same conditions (carried objects, Deathgrip targets, the move
// state, aim, riding, menus: the game's), the same use (g_useQueued: split, or rejoin when split), and RT reads 0 to
// the game until it is let go (splitterclicklogic.h PadStep). With another gear selected RT is untouched.
//
// Key Bindings. "Middle click" above and below means the input bound to the game's Use Gear command
// (GAMEPLAY_POWERATTACK, gameplay context), read from the live input map twice a second: the mouse button or key the
// player bound (0.7 keyboard report: with Use Gear moved to a key, that key did nothing with Soul Splitter selected
// while middle click split anyway, "it ignores the bindings"). The raw key filter takes a bound key as the mouse filter
// takes a bound button; nothing readable: the middle click. The wheel's gear stepping is DS2Fix's own: it stands back
// when the player bound a game command other than the lock-on target switch to the wheel (splitterclick::WheelFree).
//
// Split from standing. The game's gear button doesn't use gear directly: its handler (PlayerState, 0x1406185BC) asks
// the active gear (vtable +0x590) and answers a move-state transition from the gear's desc (+0x3EC..+0x3F8), so the
// use runs from that state. That needs the gear to be the active one, which Soul Splitter never is, so DS2Fix's
// middle click calls the setter, which uses instant gear on the spot (0x140672C14), even while Death is walking.
// Suspected: the body you stop controlling keeps the last walking input and walks on off screen (steady footsteps
// while Death stands). So the keyboard move stick of the next kStillReads player reads is answered with 0, 0
// (keymove::HoldStill) and the split runs after that (at most 0.25 s later). Keyboard only (the pad stick isn't
// touched). Always on (confirmed in play 2026-12-20: the footsteps no longer loop); dev `sw=splitstill=0` splits at once
// for comparisons.
//
// Deathgrip targets win over Soul Splitter. In the game the gear button's contextual action has priority: with a
// Deathgrip target in reach (the target icon is shown: grab, pull and swing points, on the ground or in the air) it
// Deathgrips whatever gear is active. DS2Fix's own Soul Splitter selection took the middle click away from the game
// and used Soul Splitter instead, so the player split (or rejoined) instead of grabbing the point. The game's
// GhostHookConditional (0x1403621EC) answers "target available" from the Deathgrip gear: its target record
// (+0x4A0, type, 0 = none) and target-valid flag (+0x520), both written by the targeting pass it runs. DS2Fix reads
// the same two fields at the start of each frame (the Deathgrip gear found with the same lookup the conditional
// calls) and while one is set a middle click is left to the game unchanged (press and its release). Interdiction is
// holdable gear (real active gear), so its targets never went through this path.
// Enemies too, when the gear under Soul Splitter is Deathgrip. A creature in reach fills the record's type but not the
// valid flag (the conditional's contextual pull ignores it), while the active gear's own Deathgrip (its state's enter
// runs the same targeting pass) pulls to it: next to a large enemy (Samael's arena, 2026-12-09 report) the click
// split instead (splitterclicklogic.h EnemyTarget). Always on (dev sw=enemywins=0 for comparisons).
// Not while split: the record then holds type 3 / valid 0 (a moment after every split, cleared at the rejoin), and the
// rejoin press went to Deathgrip whenever the other body was in view (regression launches 2026-12-11).
//
// Carried objects win too. Carrying a big object (the bomb balls in the DLC caves, Karn's stones, lanterns, a held
// bomb, a pickup gun) the game throws / uses it with the gear button, and some of those carry states allow gear, so the
// state check below let Soul Splitter take the click (v0.6.0 report: the split instead of the throw). DS2Fix asks the
// game's isCarrying (patches::kIsCarrying: anything on the character's attach points) each frame, and the push balls
// (rolleyball.cpp: the DLC caves' balls are held through the physics drag, not an attach point, so isCarrying stayed
// false and the split still came, v0.6.0-80 report); while either is true the
// middle click and the gear key go to the game (splitterclicklogic.h). F2 Dev > Testing "Splitter: carried objects
// win".
//
// More generally DS2Fix takes the middle click for Soul Splitter only when the game's own gear button would use the
// gear. The game's gear-button handler (0x1406185BC) uses the active gear only if the player's current move state
// allows it (state desc AllowGear, flags +0x144 bit 13); holding a corruption bomb or another throwable, carrying an
// object (Karn's stones, lanterns, soul orbs), dragging, grabbing, knockdowns etc. all clear it and handle the button
// in their own transitions (throw, drop, ...). DS2Fix reads the same flag from the same state each frame; while it is
// clear (or a Deathgrip target is in reach) the click goes to the game.
//
// Not in focus (lock-on: Focus held or Focus Toggle). There the game uses the wheel itself to switch the focused
// target; DS2Fix never removes the wheel from the game's input, so it only has to leave the notches alone. Focus is
// the game's own camera state: the gameplay camera runs FocusCameraState (or ForcedFocusCameraState) while focused
// (camera.cpp classifies the state every frame). Notches during focus are dropped for gear switching, which resumes
// with the next notch after focus ends.
// Single target: with only one target in reach the game's target switch has nothing to switch to and the notch did
// nothing at all. When the focus camera switches target it posts its change-target sound (FocusCameraStateDesc
// default "Focus_Camera_OnChangeTarget"; UI_HUD_Reticle_Acquire_Target is the HUD's acquire sound, counted too). A
// notch during focus is kept for kFocusWaitS; if the lock-on target (the focus reticle's +0x1C8, enemyinfo) is the same
// after it (or, with the target unknown, neither sound was posted: the audio module's event post hook) the target
// didn't change, so the notch switches gear instead. With 2+ targets the game
// switches the target as before. Always on. The controller's gear buttons
// (none by default) are DS2Fix's own and hidden from the game, so they switch gear in focus anyway (the game's
// target switch on the pad is the right stick).
//
// Gear refresh after a story swap (vanilla #48, "Phasewalker unusable at the first portal after Lilith"; quit and
// continue fixes it). Lilith's onLilithAddPhasewalker (lilith/lilith_quest, in her scene) does
// getInventory().removeItem(items/death_voidwalker) and then addItem(items/gear_phasewalker). The removal detaches the
// Voidwalker (item vfunc 0x458: an equipped item is unequipped, 0x550, which raises onUnequip -> removeProxy); the add
// attaches the Phasewalker (vfunc 0x450), which equips it (vfunc 0x540: equipped flag +0x330, hotkey from AutoHotkey,
// onEquip -> onEquipDelay -> its portal Proxy) right away or later. Something of that is left stale until a load: the
// active gear can still be the removed Voidwalker, and the Voidwalker's late onUnload (removeProxy) can take the
// portal proxy away after the Phasewalker made it. A load attaches every saved item afresh, and an item saved as
// equipped is equipped again through 0x540 (0x14066E9E4), with the active gear restored from the save.
// DS2Fix does the same for the swapped item: four times a second it reads the gear owner's Gear container (gear-class
// items, their radial slot and equipped flag) and the active gear; when one item of a radial slot left and exactly one
// new item of that slot came (scriptfixlogic.h gearswap::Detect: same owner), it waits for 1 s of gameplay in a row
// (the swap happens inside her scene), then: unequip (if flagged equipped) and equip through the item's own vfuncs,
// as a load would, and make it the active gear with the game's setter when the removed item was the active one or the
// active gear is no longer owned. Separately, an active gear that is not owned any more for 1 s of gameplay, with an
// owned item in the radial slot it had, is replaced by that item. Logged "GearScroll: gear swap ..." / "GearScroll:
// gear refresh ..."; F2 Dev > Testing "Gear refresh after a story swap" (on by default).
//
// Only in real gameplay (gamestate::InGameplay: not paused or loading, the gameplay HUD up, no menu window such as
// the merchant / Vulgrim / trainer / tome / chronicle in front, no cutscene or NPC dialogue camera), and not while
// the radial menu, the world map or the DS2Fix menu is open. Elsewhere the wheel and the controller buttons are left
// to the game and the menus. (The merchant doesn't pause the game: switching gear there crashed, see hud.cpp.)
// Every call into the game is guarded: the owner and the HUD movie are checked first and the calls run under SEH.

#include "fixes/gearscroll.h"
#include "buildcheck.h"
#include "fixes/padbinds.h"
#include "padbindslogic.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <xinput.h>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "diag/perf.h"
#include "gearlist.h"
#include "gearownerlogic.h"
#include "gearcombologic.h"
#include "keycombologic.h"
#include "splitteraimlogic.h"
#include "splitterclicklogic.h"
#include "fixes/audio.h"
#include "fixes/camera.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/keymove.h"
#include "fixes/hud.h"
#include "fixes/keybinds.h"
#include "fixes/radialmenu.h"
#include "fixes/rolleyball.h"
#include "fixes/worldmap.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "scriptfixlogic.h"
#include "scriptvm.h"
#include "timing.h"

namespace fixes::gearscroll {
namespace {
void GearRefreshTick();  // gear refresh after a story swap (#48), defined below
std::atomic<bool> g_refreshOn{true};  // F2 Dev > Testing "Gear refresh after a story swap"
constexpr const wchar_t* kSection = L"Gear";
constexpr int kMaxGear = 16;
constexpr const char* kInstantIcon = "ui_icons_small/ui_hudicon_splitter";  // the only instant-use gear

struct Handle {  // the game's intrusive ref-counted pointer (refcount at +8)
    void* p = nullptr;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { Release(); }
    void Release() {
        if (!p) return;
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
        p = nullptr;
    }
};
void AddRef(void* p) { _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8)); }

using GetGearByHotKey_t = Handle*(__fastcall*)(void*, Handle*, int);
using SetActiveGear_t = bool(__fastcall*)(void*, Handle*, int);
using CanSetActiveGear_t = bool(__fastcall*)(void*);
using InventoryGet_t = Handle*(__fastcall*)(void*, Handle*);
using ContainerGet_t = Handle*(__fastcall*)(void*, Handle*, void*);
using ClassIsAName_t = bool(__fastcall*)(void* cls, const uint64_t* nameHash);

SafetyHookInline g_getActiveHook, g_gearButtonHook, g_setActiveHook;
int g_gearDefaultOff = 0;  // the state desc's own gear-button transition (the handler's "no gear" answer)
GetGearByHotKey_t g_getByHotKey = nullptr;
SetActiveGear_t g_setActive = nullptr;
CanSetActiveGear_t g_canSet = nullptr;
InventoryGet_t g_invGet = nullptr;
ContainerGet_t g_containerGet = nullptr;
ClassIsAName_t g_isAName = nullptr;
void** g_gearClass = nullptr;  // global holding the gear item class
void* g_gearName = nullptr;    // cached Name("Gear") used by getGearByHotKey
bool g_nameReady = false;
int g_mountedOff = 0;          // gear owner field with the "mounted on Despair" flag (0 = unknown)
uint32_t g_mountedMask = 0;

std::atomic<void*> g_owner{nullptr};
using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;  // the world's player: the owner's lifetime (gearownerlogic.h)
gearowner::Watch g_ownerWatch;      // game thread
std::atomic<WORD> g_padNext{0}, g_padPrev{0};  // 0 = none (the default: the D-pad is the potions')
std::atomic<bool> g_padHold{true};  // [Gear] ControllerHold (on by default): Wrath (LB) held + a potion button steps gear
gearcombo::State g_padCombo;         // XInput thread
std::atomic<int> g_padSteps{0};  // pending controller steps (+ = next)
WORD g_padLast = 0;              // XInput thread
long g_lastWheel = 0;            // game thread
bool g_focus = false, g_focusLogged = false;  // game thread: focus camera active, logged for this focus session
// Split from standing (always on).
constexpr int kStillReads = 3;
std::atomic<bool> g_splitStill{true};
bool g_splitPending = false;  // game thread: a split waits for the zero move stick reads
double g_splitT = 0;
// Gear wheel with a single focus target (F2 Dev > Testing).
constexpr double kFocusWaitS = 0.3;  // a focus notch waits this long for the target-change sound
std::atomic<unsigned> g_targetSounds{0};  // target-change sounds posted (any thread)
long g_focusDw = 0;                       // game thread: notches waiting for the target-change check
double g_focusT = 0;
unsigned g_focusSounds = 0;
void* g_focusTarget = nullptr;            // game thread: the lock-on target when the waiting notches started

// Audio thread(s): the focus camera's target-change sound.
void OnSoundPosted(const char* name, uint32_t) {
    if (std::strcmp(name, "Focus_Camera_OnChangeTarget") == 0 || std::strcmp(name, "UI_HUD_Reticle_Acquire_Target") == 0)
        g_targetSounds.fetch_add(1, std::memory_order_relaxed);
}
int g_logged = 0;

// DS2Fix-selected instant gear (Soul Splitter): the item, and the real active gear underneath it.
std::atomic<void*> g_virtual{nullptr};
void* g_virtualOver = nullptr;    // game thread
// Nothing under Soul Splitter (2026-12-20): while Soul Splitter is selected Redemption is the game's
// active gear under it (no gear at all is refused), so nothing of the gear that was active shows or acts: no Deathgrip on Death's arm, no Deathgrip targets
// and their button mark (Death's stone body after a split, enemies), as with the pistol selected. g_virtualOver keeps
// the gear to put back when another gear is picked. Dev sw=nounder=0 keeps the old way (the gear stays active under it).
bool g_underCleared = false;      // game thread: the active gear is none because of the selection
std::atomic<bool> g_clearUnder{true};
std::atomic<double> g_instantLeftT{-1e9};  // when the Soul Splitter selection last ended (InstantInIcon)
std::atomic<void*> g_virtualOwner{nullptr};  // the gear owner it belongs to (Soul Splitter's split bodies are others)
void* g_lastOwner = nullptr;      // game thread: owner seen last tick
uint64_t g_iconUntil = 0;         // game thread: keep re-applying the icon until then (the HUD redraws late)
std::atomic<int> g_useQueued{0};  // middle clicks to turn into "use the instant gear"
std::atomic<bool> g_mounted{false};  // the gear owner rides Despair (game thread -> window / XInput threads)
bool g_selectAfterRide = false;      // game thread: Soul Splitter was selected when Despair was mounted
double g_selectAfterRideT = 1e300;   // game thread: when to select it again (1 s after getting off)
thread_local int t_ownSetter = 0;  // DS2Fix's own setActiveGear calls in progress on this thread
std::atomic<double> g_ownUseT{-10};  // timing::Seconds when DS2Fix last used Soul Splitter (split / rejoin)
// The HUD icon of the real active gear must be drawn again (the Soul Splitter selection ended): set it again through
// the setter, as the wheel does when it comes back to the same gear. Any thread; done on the game thread as soon as
// the game lets the gear be set (canSetActiveGear), for up to kRedrawS.
constexpr double kRedrawS = 3.0;
std::atomic<bool> g_redrawReq{false};
void* g_backTo = nullptr;     // game thread: the real gear to set again (a reference held), 2 frames after the detour
void* g_backOwner = nullptr;  // game thread
int g_backFrames = 0;
double g_redrawUntil = 0;  // game thread: 0 = the request wasn't seen yet
void RequestRedraw() { g_redrawReq.store(true, std::memory_order_relaxed); }
// The game picked a gear over Soul Splitter (setActiveGear hook): the selection ends at the next tick after
// kPickWaitS, unless Despair was mounted meanwhile (then it is put aside for the ride).
constexpr double kPickWaitS = 0.15;
std::atomic<double> g_pickT{0};  // timing::Seconds of the pick, 0 = none pending
// Deathgrip target in reach, from the game's GhostHookConditional fields.
using GetHookGear_t = void*(__fastcall*)(void* player, bool active);
GetHookGear_t g_hookGear = nullptr;
int g_hookTargetOff = 0, g_hookValidOff = 0;
// The player's move state allows gear (the check of the game's gear-button handler): player +state -> state,
// state +desc -> desc, desc +flags & mask.
int g_stateOff = 0, g_descOff = 0, g_flagsOff = 0;
uint32_t g_allowGearMask = 0;
// Why a middle click goes to the game instead of Soul Splitter (game thread -> window thread).
using splitterclick::kTake, splitterclick::kHookTarget, splitterclick::kNoGearState, splitterclick::kCarrying,
    splitterclick::kEnemyTarget;
std::atomic<int> g_pass{kTake};
std::atomic<int> g_clicksToGame[splitterclick::kCount] = {}, g_clicksToSplitter{0};  // window -> game thread (log)
// Carried objects win over Soul Splitter (F2 Dev > Testing "Splitter: carried objects win").
using IsCarrying_t = bool(__fastcall*)(void* character);
IsCarrying_t g_isCarrying = nullptr;
std::atomic<bool> g_carryWins{true};
std::atomic<bool> g_carrying{false};  // game thread -> probe
// Deathgrip enemy targets win over Soul Splitter when Deathgrip is the gear under it (always on; dev sw=enemywins=0).
std::atomic<bool> g_enemyWins{true};
// Split: a Deathgrip target other than the other soul wins over the rejoin (off since 2026-12-20: the statue rule below
// replaced it; dev sw=splitgrip=1 for the old behaviour).
std::atomic<bool> g_splitGrip{false};
std::atomic<unsigned> g_splitterClicksTotal{0};  // middle clicks that used Soul Splitter (probe)
// The controller's gear button uses Soul Splitter.
splitterclick::PadGear g_padGear;            // game thread (the controller state build)
std::atomic<unsigned> g_padUsesTotal{0};     // pad gear presses that used Soul Splitter (probe)
std::atomic<int> g_padToSplitter{0}, g_padToGame[splitterclick::kCount] = {};  // for the log (game thread; per reason)

// Gear inputs follow Key Bindings: the inputs bound to "use gear"
// use a selected Soul Splitter, and the wheel steps gear only while no game command but the lock-on switch is on it.
using splitterclick::IsGearInput, splitterclick::IsGearKey;
constexpr int kCmdGearUse = 0x1B;  // GameplayCommandId GAMEPLAY_POWERATTACK: the gear button
std::atomic<uint32_t> g_gearInputs{0};  // splitterclick::PackInputs of the gameplay context's gear-use inputs
std::atomic<bool> g_wheelBound{false};  // the wheel is bound to a gameplay command of the game's own (WheelFree)
double g_gearInputsT = -10;             // game thread: last read
bool g_installed = false;

// Game thread, twice a second (a remap in Key Bindings shows up at once enough): the gear-use inputs from the live map.
void ReadGearInputs() {
    double now = timing::Seconds();
    if (now - g_gearInputsT < 0.5) return;
    g_gearInputsT = now;
    int vk[8] = {};
    int n = keybinds::ContextInputs(kCmdGearUse, 0, vk, 8);
    uint32_t p = splitterclick::PackInputs(vk, n);
    int cmds[8] = {}, nc = 0, k = 0;
    for (int code : {0x19, 0x1A}) {  // the wheel's two directions (mouse codes)
        k = keybinds::CommandsOn(2, code, 0, cmds + nc, 4);
        if (k < 0) break;
        nc += k;
    }
    bool bound = k >= 0 && !splitterclick::WheelFree(cmds, nc);
    if (g_wheelBound.exchange(bound, std::memory_order_relaxed) != bound) {
        static int logs = 0;
        if (logs++ < 20)
            logger::Info("GearScroll: the mouse wheel {} (gameplay commands on it: {}, first {:#x} {:#x})",
                         bound ? "is bound to a game command: gear switching by wheel is left to the game"
                               : "switches gear (only the lock-on target switch is on it)",
                         nc, nc > 0 ? cmds[0] : 0, nc > 1 ? cmds[1] : 0);
    }
    if (g_gearInputs.exchange(p, std::memory_order_relaxed) == p) return;
    static int logs = 0;
    if (logs++ < 20)
        logger::Info("GearScroll: gear-use input(s) in gameplay: {:#x} (VK codes, one per byte; 0 = none read, middle "
                     "click)", p);
}

struct PadButton {
    const wchar_t* name;
    WORD bit;
};
constexpr PadButton kPadButtons[] = {
    {L"None", 0},
    {L"DPadUp", XINPUT_GAMEPAD_DPAD_UP},
    {L"DPadDown", XINPUT_GAMEPAD_DPAD_DOWN},
    {L"DPadLeft", XINPUT_GAMEPAD_DPAD_LEFT},
    {L"DPadRight", XINPUT_GAMEPAD_DPAD_RIGHT},
    {L"LB", XINPUT_GAMEPAD_LEFT_SHOULDER},
    {L"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER},
    {L"LeftStick", XINPUT_GAMEPAD_LEFT_THUMB},
    {L"RightStick", XINPUT_GAMEPAD_RIGHT_THUMB},
    {L"Back", XINPUT_GAMEPAD_BACK},
    {L"A", XINPUT_GAMEPAD_A},
    {L"B", XINPUT_GAMEPAD_B},
    {L"X", XINPUT_GAMEPAD_X},
    {L"Y", XINPUT_GAMEPAD_Y},
};

WORD ReadPadButton(const wchar_t* key, const wchar_t* def) {
    std::wstring v = config::GetString(kSection, key);
    if (v.empty()) v = def;
    for (auto& b : kPadButtons)
        if (_wcsicmp(v.c_str(), b.name) == 0) return b.bit;
    logger::Write("Config: [Gear] controller button name not valid, using the default");
    for (auto& b : kPadButtons)
        if (_wcsicmp(def, b.name) == 0) return b.bit;
    return 0;
}

Handle* __fastcall GetActiveGearDetour(void* self, Handle* out) {
    g_owner = self;
    return g_getActiveHook.call<Handle*>(self, out);
}

// Any thread (gamestate is worked out at the start of each frame).
bool InGameplay() { return gamestate::InGameplay() && !radialmenu::Open() && !worldmap::IsOpen() && !input::Blocked(); }

// Game thread: what's in the way, for the "ignored" log line.
const char* BlockedBy() {
    if (input::Blocked()) return "DS2Fix menu";
    if (radialmenu::Open()) return "radial menu";
    if (worldmap::IsOpen()) return "world map";
    const char* r = gamestate::Reason();
    return r && r[0] ? r : "not in gameplay";
}

// One log line per menu / state the input was ignored in (game thread).
char g_ignoredIn[128] = "";
std::atomic<bool> g_padIgnored{false};  // a gear button was pressed outside gameplay (XInput thread -> game thread)
int g_ignoredLogs = 0;

void NoteIgnored() {
    const char* why = BlockedBy();
    if (std::strcmp(why, g_ignoredIn) == 0) return;
    strncpy_s(g_ignoredIn, why, _TRUNCATE);
    if (g_ignoredLogs++ < 30) logger::Info("GearScroll: ignored, menu open ({})", why);
}

bool InImage(const void* p) {
    static uintptr_t lo = 0, hi = 0;
    if (!lo) {
        lo = memory::ModuleBase();
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(lo + reinterpret_cast<IMAGE_DOS_HEADER*>(lo)->e_lfanew);
        hi = lo + nt->OptionalHeader.SizeOfImage;
    }
    auto v = reinterpret_cast<uintptr_t>(p);
    return v >= lo && v < hi;
}

// The gear owner still looks like a live game object: a ref-counted script object, vtable in the exe and the
// refcount not the 0xdeaddead the game writes when it frees one. It is captured from the game's calls; DropGoneOwner
// drops it when its world goes, this is the check for what is left (its memory is looked up before it is read: a
// freed world's pages faulted here, logged as first-chance exceptions after the end credits; the guard stays for a
// page that goes between the look-up and the read).
// The look-ups go through a per-thread cache (gearowner::LookupCache): a VirtualQuery on the player's heap region
// costs 0.1-0.5 ms and these checks run many times a frame.
bool OwnerReadable(const void* p, size_t n) {
    thread_local gearowner::LookupCache cache;
    auto v = reinterpret_cast<uintptr_t>(p);
    double now = timing::Seconds();
    if (cache.Hit(v, n, now)) return true;
    if (!memory::Readable(p, n)) return false;
    cache.Store(v, n, now);
    return true;
}
bool OwnerAlive(void* owner) {
    if (!owner || !OwnerReadable(owner, 12)) return false;
    __try {
        auto* p = static_cast<char*>(owner);
        return InImage(*reinterpret_cast<void**>(p)) && *reinterpret_cast<uint32_t*>(p + 8) != 0xdeaddeadu;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The owner's component list is intact: an entity being taken apart (its world unloading) keeps a component count
// (+0x48) with the list (+0x40) already gone, and the game's getComponent (0x14095FB78, under getActiveGear and the
// inventory reads) then reads address 0 (a first-chance exception and a crash dump each time, 2026-12-09 session).
bool OwnerComponentsOk(void* owner) {
    if (!OwnerReadable(static_cast<char*>(owner) + 0x40, 12)) return false;
    __try {
        auto* p = static_cast<char*>(owner);
        int count = *reinterpret_cast<int*>(p + 0x48);
        auto* list = *reinterpret_cast<void**>(p + 0x40);
        return gearowner::ComponentsIntact(count, count > 0 && gearowner::CountPlausible(count) && list &&
                                                      OwnerReadable(list, static_cast<size_t>(count) * 8));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void NoteBrokenOwner(void* owner) {
    static void* logged = nullptr;
    if (logged == owner) return;
    logged = owner;
    int count = -1, refs = -1;
    void* list = nullptr;
    uintptr_t vt = 0;
    __try {
        auto* p = static_cast<char*>(owner);
        vt = *reinterpret_cast<uintptr_t*>(p);
        refs = *reinterpret_cast<int*>(p + 8);
        list = *reinterpret_cast<void**>(p + 0x40);
        count = *reinterpret_cast<int*>(p + 0x48);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    logger::Info("GearScroll: the gear owner {} is being taken apart (component list {}, count {}, references {}, class "
                 "+{:#x}): not read until the game hands over a live one",
                 owner, list, count, refs, vt ? vt - memory::ModuleBase() : 0);
}

// The gear owner rides Despair (the flag the game's setActiveGear checks).
bool Mounted(void* owner) {
    if (!g_mountedOff) return false;
    __try {
        return (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(owner) + g_mountedOff) & g_mountedMask) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Game thread: the mounted state of the owner changed or was seen for the first time.
void NoteMounted(bool mounted) {
    if (g_mounted.exchange(mounted) == mounted) return;
    if (mounted && g_virtual) {
        g_pickT = 0;          // the horse script's Redemption, not a pick
        g_virtual = nullptr;  // middle click must reach the game (Redemption)
        g_underCleared = false;  // the horse script sets its own gear
        g_selectAfterRide = true;
        g_splitPending = false;
        logger::Write("GearScroll: Soul Splitter selection put aside while riding Despair (back after getting off)");
    }
    if (!mounted && g_selectAfterRide) g_selectAfterRideT = timing::Seconds() + 1.0;
    static int logs = 0;
    if (logs++ < 20)
        logger::Write(mounted ? "GearScroll: riding Despair, wheel and controller gear switching paused (only Redemption "
                                "works on the horse)"
                              : "GearScroll: off the horse, gear switching back on");
}

// The Deathgrip gear's target record: type (0 = none) and target-valid flag; false if there is no Deathgrip gear.
// Game thread: Death is split by Soul Splitter (the player data every body shares, +0xE18, has +0x11 set from
// splitApart 0x1404EFA08 to the rejoin 0x1406DD0AE; effecthidelogic.h deathbodies). False when unreadable.
constexpr int kPlayerShared = 0xE18, kSharedSplit = 0x11;
bool SplitOf(void* owner) {
    if (!owner) return false;
    __try {
        auto* shared = *reinterpret_cast<const char* const*>(static_cast<const char*>(owner) + kPlayerShared);
        return shared && *reinterpret_cast<const uint8_t*>(shared + kSharedSplit) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
std::atomic<bool> g_splitNow{false};  // game thread -> probe

bool HookRecord(void* owner, int* type, bool* valid) {
    if (!g_hookGear) return false;
    __try {
        auto* gear = static_cast<const char*>(g_hookGear(owner, false));
        if (!gear) return false;
        *type = *reinterpret_cast<const int32_t*>(gear + g_hookTargetOff);
        *valid = *reinterpret_cast<const uint8_t*>(gear + g_hookValidOff) != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The record's target object (types 3, 4 and 13 keep it at record +0x10: the target position getter 0x140446DA8 asks
// it for its position) and what it is while split: the soul not in control (the DeathSplitter, player data +0x18, holds
// the souls at +0x20 / +0x28) or anything else. SEH.
constexpr int kSharedSplitter = 0x18, kRecordObject = 0x10;
int SplitTargetOf(void* owner, int type, void** objOut) {
    *objOut = nullptr;
    if (!g_hookGear || (type != 3 && type != 4 && type != 13)) return splitterclick::kTargetUnknown;
    __try {
        auto* gear = static_cast<const char*>(g_hookGear(owner, false));
        if (!gear) return splitterclick::kTargetUnknown;
        void* obj = *reinterpret_cast<void* const*>(gear + g_hookTargetOff + kRecordObject);
        if (!obj || !memory::LooksLikeObject(obj)) return splitterclick::kTargetUnknown;
        *objOut = obj;
        auto* shared = *reinterpret_cast<const char* const*>(static_cast<const char*>(owner) + kPlayerShared);
        auto* splitter = shared ? *reinterpret_cast<const char* const*>(shared + kSharedSplitter) : nullptr;
        if (splitter && memory::LooksLikeObject(splitter))
            for (int off : {0x20, 0x28})
                if (obj != owner && *reinterpret_cast<void* const*>(splitter + off) == obj)
                    return splitterclick::kTargetOtherSoul;
        return splitterclick::kTargetOther;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return splitterclick::kTargetUnknown;
    }
}

int SlotOfItemGuarded(void* item);

// Death's stone body (the statue a split leaves) is no Deathgrip target while Soul Splitter is selected, as with every
// gear but Deathgrip (2026-12-20). The game marks it because Deathgrip is the real active gear under
// Soul Splitter: Deathgrip's targeting found it (record type 3, the statue at record +0x10) and showed its button mark on
// it, and the gear button pulled Death to it instead of the rejoin. Its Character.GhostHookGrabEnable is cleared while
// Soul Splitter is selected (seen in game: the mark goes, the record clears, the button rejoins) and set back when
// another gear is selected while still split, so Deathgrip itself still pulls to it. Forgotten at the rejoin (the statue
// is destroyed). The values come from the statue's own bool members (script values can't be built here). Game thread.
void* g_statue = nullptr;
bool g_statueOff = false;
void StatueGrab(bool split, void* target, bool splitterSelected) {
    if (!split) {
        g_statue = nullptr;
        g_statueOff = false;
        return;
    }
    if (!scriptvm::Ready()) return;
    if (target && target != g_statue && scriptvm::ClassName(target) == "gear_splitter/splitterstatue") {
        g_statue = target;
        g_statueOff = false;
    }
    if (!g_statue || splitterSelected == g_statueOff) return;
    // A false and a true bool of the statue itself: IsMainPlayer (false for the statue), CanAttackPlayer (true for it).
    const char* from = splitterSelected ? "IsMainPlayer" : "CanAttackPlayer";
    const std::string want = splitterSelected ? "false" : "true";
    if (scriptvm::MemberText(g_statue, from) != want) {
        static int logs = 0;
        if (logs++ < 3) logger::Info("GearScroll: Death's stone body: {} isn't {}, its Deathgrip mark left as it is", from, want);
        g_statue = nullptr;
        return;
    }
    bool ok = scriptvm::SetMemberValue(g_statue, "GhostHookGrabEnable", scriptvm::MemberValue(g_statue, from));
    if (ok) g_statueOff = splitterSelected;
    static int logs = 0;
    if (logs++ < 20)
        logger::Info("GearScroll: Death's stone body {} a Deathgrip target ({}){}", splitterSelected ? "is no" : "is again",
                     splitterSelected ? "Soul Splitter selected" : "another gear selected", ok ? "" : ": set FAILED");
    if (!ok) g_statue = nullptr;
}

// Game thread: the gear under Soul Splitter (the real active gear) is Deathgrip. Cached per item.
bool DeathgripUnder() {
    static void* item = nullptr;
    static bool is = false;
    if (g_virtualOver != item) {
        item = g_virtualOver;
        is = item && g_isAName && SlotOfItemGuarded(item) == 1;
    }
    return is;
}

// 1 = the player's current move state lets the gear button use the active gear, 0 = it doesn't (holding or carrying
// something, dragging, grabbing, a knockdown, ...: the state's own transitions handle the button), -1 = unknown.
int StateAllowsGear(void* owner) {
    if (!g_stateOff) return -1;
    __try {
        auto* state = *reinterpret_cast<const char* const*>(static_cast<const char*>(owner) + g_stateOff);
        if (!state) return -1;
        auto* desc = *reinterpret_cast<const char* const*>(state + g_descOff);
        if (!desc) return -1;
        return (*reinterpret_cast<const uint32_t*>(desc + g_flagsOff) & g_allowGearMask) != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

const char* PassReason(int pass) {
    if (pass == kHookTarget) return "Deathgrip target in reach";
    if (pass == kEnemyTarget) return "an enemy in Deathgrip's reach, Deathgrip under Soul Splitter";
    if (pass == kCarrying) return "Death carries something: the gear button throws / uses it";
    if (pass == splitterclick::kDrop) return "the move state doesn't allow gear: the press is dropped (Redemption is only under Soul Splitter)";
    return "the move state uses the button itself: holding, carrying, grabbing, ...";
}

// The game's isCarrying for the gear owner (anything on its attach points); false if unknown.
bool CarryingNow(void* owner) {
    if (!g_isCarrying || !owner) return false;
    __try {
        return g_isCarrying(owner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Game thread: log what the middle clicks did while Soul Splitter was selected.
void LogClicks() {
    static int logs = 0;
    for (int r = kHookTarget; r < splitterclick::kCount; ++r)
        if (int n = g_clicksToGame[r].exchange(0); n && logs < 40) {
            ++logs;
            logger::Info("GearScroll: middle click left to the game ({}), {}x", PassReason(r), n);
        }
    if (int n = g_clicksToSplitter.exchange(0); n && logs < 40) {
        ++logs;
        logger::Info("GearScroll: middle click used Soul Splitter (free state, no contextual action), {}x", n);
    }
    if (int n = g_padToSplitter.exchange(0); n && logs < 40) {
        ++logs;
        logger::Info("GearScroll: controller gear button used Soul Splitter (free state, no contextual action), {}x", n);
    }
    for (int r = kHookTarget; r < splitterclick::kCount; ++r)
        if (int n = g_padToGame[r].exchange(0); n && logs < 40) {
            ++logs;
            logger::Info("GearScroll: controller gear button left to the game ({}), {}x", PassReason(r), n);
        }
}

void* CanActivateFn(void* item) { return (*reinterpret_cast<void***>(item))[0x5A8 / 8]; }

void* ClassOf(void* item) { return reinterpret_cast<void*(__fastcall*)(void*)>((*reinterpret_cast<void***>(item))[1])(item); }

// Game thread: log the wheel's list once whenever it changes (radial class names, plus how much gear was left out).
void LogList(const std::string_view* names, int n, int skipped) {
    static std::string last;
    std::string line;
    for (int i = 0; i < n; ++i) {
        if (i) line += ", ";
        line += names[i];
    }
    if (line.empty()) line = "none";
    if (skipped) line += " (" + std::to_string(skipped) + " other gear item(s) not in the radial, left out)";
    if (line == last) return;
    last = line;
    static int logs = 0;
    if (logs++ < 20) logger::Info("GearScroll: wheel gear (as in the radial): {}", line);
}

// Owned gear the radial shows, in radial order: the player's "Gear" container filtered like the game's own
// getGearByHotKey (gear class, and available, without the hotkey check), then picked per radial slot like the
// radial's gear lookup (gearlist.h).
int OwnedGear(void* owner, Handle (&out)[kMaxGear]) {
    if (!g_nameReady) {  // getGearByHotKey initializes the cached "Gear" name on its first call
        Handle unused;
        g_getByHotKey(owner, &unused, 0);
        g_nameReady = true;
    }
    Handle inv, gear;
    g_invGet(owner, &inv);
    if (!inv.p) return 0;
    g_containerGet(inv.p, &gear, g_gearName);
    if (!gear.p) return 0;
    auto* base = static_cast<char*>(gear.p);
    int count = *reinterpret_cast<int32_t*>(base + 0x38);
    void** items = count > 0 ? *reinterpret_cast<void***>(base + 0x30) : nullptr;
    void* cand[kMaxGear];
    int nc = 0;
    for (int i = 0; i < count && nc < kMaxGear; ++i) {
        void* item = items[i];
        if (!item) continue;
        auto vt = *reinterpret_cast<void***>(item);
        void* cls = ClassOf(item);
        auto isA = reinterpret_cast<bool(__fastcall*)(void*, void*)>((*reinterpret_cast<void***>(cls))[4]);
        if (!isA(cls, *g_gearClass)) continue;
        if (!reinterpret_cast<bool(__fastcall*)(void*)>(vt[0x5B0 / 8])(item)) continue;
        cand[nc++] = item;
    }
    int pick[gearlist::kSlots];
    std::string_view names[gearlist::kSlots];
    int n = gearlist::RadialPick(
        nc, [&](int i, uint64_t h) { return g_isAName(ClassOf(cand[i]), &h); }, pick, names);
    for (int i = 0; i < n; ++i) {
        out[i].p = cand[pick[i]];
        AddRef(out[i].p);
    }
    LogList(names, n, nc - n);
    return n;
}

int SlotOfItemGuarded(void* item);
bool CallSetter(void* owner, void* item);
// Redemption (radial slot 0) put under Soul Splitter (see g_underCleared): the game refuses no gear at all (2026-12-20,
// the setter answered no), and the pistol is the one gear that shows nothing on Death's arm and has no Deathgrip
// targets; its ammo pips are hidden while the gear icon shows Soul Splitter. False without Redemption (the gear under
// stays as it was). Sets g_virtualOver to it.
bool ClearActive(void* owner) {
    if (!g_clearUnder.load(std::memory_order_relaxed)) return false;
    Handle gear[kMaxGear];
    int n = OwnedGear(owner, gear);
    void* gun = nullptr;
    for (int i = 0; i < n && !gun; ++i)
        if (SlotOfItemGuarded(gear[i].p) == 0) gun = gear[i].p;
    if (!gun) return false;
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    bool ok = active.p == gun || CallSetter(owner, gun);
    if (ok) g_virtualOver = gun;
    static int logs = 0;
    if (logs++ < 20) logger::Info("GearScroll: Redemption put under Soul Splitter{}", ok ? "" : " (the game refused)");
    return ok;
}

// The setter takes its handle argument by value: it consumes one reference (the game's own callers add one for
// it and never release it).
bool CallSetter(void* owner, void* item) {
    Handle arg;
    arg.p = item;
    AddRef(item);
    ++t_ownSetter;
    bool ok = g_setActive(owner, &arg, 0);
    --t_ownSetter;
    arg.p = nullptr;  // consumed
    return ok;
}

// Soul Splitter used through the setter (split or rejoin). A split is the game creating the second body: 40-60 ms of
// its own work inside the setter (2026-12-08 profile of the game thread: ~90% of the samples in game code under the
// setter, an object-tree walk and its allocator, ~10% heap; DS2Fix's own code under 1%), the same work the game does
// when Soul Splitter is picked in the Tab radial. It is counted as game time, not as this tick listener's (perf.h).
void UseInstant(void* owner, void* item) {
    diag::perf::GameCallScope game("Soul Splitter split / rejoin");
    CallSetter(owner, item);
}

// The item is holdable gear (the real active gear can be it), not instant gear like the selected Soul Splitter.
bool HoldableGuarded(void* item, void* instant) {
    __try {
        return CanActivateFn(item) != CanActivateFn(instant);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's setActiveGear (any caller). A call DS2Fix didn't make, for holdable gear of the body Soul Splitter is
// selected on, is the player picking a gear (Tab radial, gear hotkey): the Soul Splitter selection ends, even when the
// picked gear is the one that was already active under it.
bool __fastcall SetActiveGearDetour(void* owner, Handle* gear, int flag) {
    void* item = gear ? gear->p : nullptr;  // read first: the call consumes the handle
    void* v = g_virtual;
    bool picked = t_ownSetter == 0 && v && item && item != v && owner == g_virtualOwner && HoldableGuarded(item, v);
    auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    bool ok = g_setActiveHook.call<bool>(owner, gear, flag);
    if (!picked) return ok;
    static int logs = 0;
    uintptr_t rva = caller - memory::ModuleBase();
    if (timing::Seconds() - g_ownUseT.load(std::memory_order_relaxed) < 2.0) {
        if (logs++ < 20)
            logger::Info("GearScroll: the game set the active gear right after a split / rejoin (caller +{:#x}): Soul "
                         "Splitter stays selected",
                         rva);
        return ok;
    }
    g_pickT.store(timing::Seconds(), std::memory_order_relaxed);
    if (logs++ < 20)
        logger::Info("GearScroll: the game selected a gear (radial / hotkey, caller +{:#x}{}): Soul Splitter selection "
                     "ends, aim and middle click use that gear",
                     rva, ok ? "" : ", the setter answered no");
    return ok;
}

bool InvokeGuarded(void* root, const gfx::Value* args) {
    __try {
        gfx::Invoke(root, "_root.setGearIcon", args, 3);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// setGearIcon(iconName, rarity, init) on the top-right gear display: rarity undefined keeps the frame, init false
// plays the same flash as a real gear change.
void ShowIcon(const char* icon, bool flash = true) {
    void* root = hud::ActiveGearRoot();  // null unless the HUD is updating and the movie is alive
    if (!root) return;
    gfx::Value args[3] = {gfx::Value::String(icon), gfx::Value(), gfx::Value::Bool(!flash)};
    static bool logged = false;
    if (!InvokeGuarded(root, args) && !logged) {
        logged = true;
        logger::Write("GearScroll: exception while setting the gear icon; skipped");
    }
}

void Step(void* owner, int dir) {
    if (!g_canSet(owner)) return;
    g_selectAfterRide = false;  // the player picks the gear himself now
    Handle gear[kMaxGear];
    int n = OwnedGear(owner, gear);
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    if (n == 0) return;
    void* ref = active.p ? active.p : (g_underCleared ? g_virtualOver : nullptr);  // none under Soul Splitter
    void* holdable = ref ? CanActivateFn(ref) : nullptr;
    bool mine = g_virtual && g_virtualOwner == owner;
    void* selected = mine ? g_virtual.load() : active.p;
    int current = -1;
    for (int i = 0; i < n; ++i)
        if (gear[i].p == selected) current = i;
    int next = current < 0 ? (dir > 0 ? 0 : n - 1) : (current + dir + n) % n;
    if (next == current) return;
    void* item = gear[next].p;
    bool instant = holdable && CanActivateFn(item) != holdable;
    // While aiming, Soul Splitter (no aim) is skipped: selecting it left the aim running on the gear under it.
    if (instant && fixes::gun::AimingNow()) {
        int after = (next + dir + n) % n;
        static int logs = 0;
        if (logs++ < 10) logger::Write("GearScroll: aiming: Soul Splitter skipped (it doesn't aim)");
        if (after == current) return;
        next = after;
        item = gear[next].p;
        instant = holdable && CanActivateFn(item) != holdable;
        if (instant) return;
    }
    if (instant) {
        g_splitPending = false;
        g_redrawReq = false;
        g_pickT = 0;
        if (active.p) g_virtualOver = active.p;
        g_virtualOwner = owner;
        g_virtual = item;
        // Redemption first: its set makes the game draw the pistol icon, which hid the selection (2026-12-20: the
        // player scrolled on past Soul Splitter). The icon is then held on Soul Splitter for 2 s (as after a body change).
        g_underCleared = ClearActive(owner);
        ShowIcon(kInstantIcon);
        if (g_underCleared) g_iconUntil = GetTickCount64() + 2000;
    } else {
        if (mine) g_virtual = nullptr, g_instantLeftT = timing::Seconds();  // before the set: the HUD sees it
        g_underCleared = false;
        bool ok = CallSetter(owner, item);
        // Back from Soul Splitter to the gear that was under it: the set changes nothing the HUD notices, and the
        // icon kept showing Soul Splitter (2026-12-07). The redraw sets it again from the next tick, retried while
        // the game refuses gear changes.
        if (mine && (item == g_virtualOver || !ok)) RequestRedraw();
        static int backLogs = 0;
        if (mine && backLogs++ < 20)
            logger::Info("GearScroll: back from Soul Splitter to gear {} ({}; set {}), icon redraw {}", next + 1,
                         item == g_virtualOver ? "the gear under it" : "another gear", ok ? "ok" : "refused",
                         item == g_virtualOver || !ok ? "requested" : "by the set");
    }
    if (g_logged++ < 40)
        logger::Info("GearScroll: gear {} of {}{}", next + 1, n, instant ? " (instant-use, middle click uses it)" : "");
}

// The controlled body changed (Soul Splitter's split bodies are separate gear owners, each with its own copy of
// the gear): carry the instant-gear selection over, so middle click still uses it (and rejoins the split).
void FollowOwner(void* owner) {
    g_virtual = nullptr;
    Handle gear[kMaxGear];
    int n = OwnedGear(owner, gear);
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    if (!active.p) return;
    void* holdable = CanActivateFn(active.p);
    for (int i = 0; i < n; ++i)
        if (CanActivateFn(gear[i].p) != holdable) {
            g_virtualOver = active.p;
            g_virtualOwner = owner;
            g_virtual = gear[i].p;
            g_underCleared = ClearActive(owner);
            ShowIcon(kInstantIcon);
            g_iconUntil = GetTickCount64() + 2000;
            logger::Write("GearScroll: Soul Splitter stays selected on the body you control");
            return;
        }
    RequestRedraw();  // the icon still shows Soul Splitter from the other body
    static int logs = 0;
    if (logs++ < 20) logger::Write("GearScroll: the body you control has no Soul Splitter: selection ended");
}

// Game thread: the game's gear-button handler (PlayerState, this = the move state; +0x10 its desc, +0x18 the player).
// While DS2Fix has Soul Splitter selected on that player (and the button would use gear: no Deathgrip target in
// reach, a state that allows gear), it answers the state's own "no gear" transition, as the handler does without a
// usable gear, so the real gear underneath is neither used nor aimed (holding the gear key aims Redemption,
// Deathgrip, Voidwalker). With "No aim with Soul Splitter" off, or a Deathgrip target in reach, the game's handler.
// Soul Splitter selected: the gear key / middle click are taken from the game, except while the aim camera is up
// (then they fire / end the aim of the aimed gear; splitteraimlogic.h). Any thread.
bool TakeForSplitter() {
    splitteraim::Input in;
    in.splitterSelected = true;
    in.aiming = fixes::gun::AimingNow();
    if (splitteraim::TakeGearKey(in)) return true;
    static double lastLog = -10;
    double now = timing::Seconds();
    if (now - lastLog > 5) {
        lastLog = now;
        logger::Write("GearScroll: aim is up with Soul Splitter selected: gear key and middle click go to the game");
    }
    return false;
}

// The state's player and its "no gear" transition; false if unreadable.
bool ReadGearState(void* state, void** player, int* none) {
    __try {
        auto* st = static_cast<const char*>(state);
        *player = *reinterpret_cast<void* const*>(st + 0x18);
        *none = *reinterpret_cast<const int*>(*reinterpret_cast<const char* const*>(st + 0x10) + g_gearDefaultOff);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int __fastcall GearButtonDetour(void* state) {
    void* player = nullptr;
    int none = 0;
    if (g_virtual && g_gearDefaultOff && !g_mounted && g_pass == kTake && TakeForSplitter() &&
        ReadGearState(state, &player, &none) && player && player == g_virtualOwner) {
        static void* loggedFor = nullptr;  // once per Soul Splitter selection (the handler runs every frame)
        if (loggedFor != g_virtual.load()) {
            loggedFor = g_virtual.load();
            logger::Write("GearScroll: gear key held back: Soul Splitter is selected (the gear under it would be used "
                          "or aimed)");
        }
        return none;
    }
    return g_gearButtonHook.call<int>(state);
}

// Game thread, start of every frame, in gameplay with a live owner.
void Tick(void* owner, long dw, int pad, int use) {
    if (owner != g_lastOwner) {
        g_lastOwner = owner;
        if (g_virtual && owner != g_virtualOwner) FollowOwner(owner);
    }
    // A gear the game picked over Soul Splitter (radial / hotkey): the selection ends now (see SetActiveGearDetour).
    if (double t = g_pickT.load(std::memory_order_relaxed); t > 0 && timing::Seconds() - t >= kPickWaitS) {
        g_pickT = 0;
        if (g_virtual) {
            g_virtual = nullptr;
            g_instantLeftT = timing::Seconds();
            g_underCleared = false;  // the game set the picked gear
            g_splitPending = false;
            RequestRedraw();
        }
    }
    if (void* v = g_virtual; v && owner == g_virtualOwner) {
        if (g_iconUntil && GetTickCount64() < g_iconUntil) ShowIcon(kInstantIcon, false);
        else g_iconUntil = 0;
        Handle active;
        g_getActiveHook.call<Handle*>(owner, &active);
        void* expected = g_virtualOver;
        if (active.p != expected && timing::Seconds() - g_ownUseT.load(std::memory_order_relaxed) < 2.0) {
            if (active.p) g_virtualOver = active.p;  // the game set the body's gear right after a split / rejoin: keep the selection
            if (active.p && g_underCleared && (g_underCleared = ClearActive(owner))) {
                ShowIcon(kInstantIcon, false);
                g_iconUntil = GetTickCount64() + 2000;
            }
            static int logs = 0;
            if (logs++ < 10)
                logger::Write("GearScroll: active gear changed right after a split / rejoin: Soul Splitter stays selected");
        } else if (active.p != expected) {
            g_virtual = nullptr;  // the gear was changed some other way: drop our selection
            g_underCleared = false;
            g_splitPending = false;
            RequestRedraw();
            static int logs = 0;
            if (logs++ < 20) logger::Write("GearScroll: the active gear changed under Soul Splitter: selection ended");
        } else if (use > 0 && g_splitStill.load(std::memory_order_relaxed) && keymove::Hooked()) {
            // Stop first: a few move stick reads of zero, then the split (see "Split from standing" above).
            keymove::HoldStill(kStillReads);
            g_splitPending = true;
            g_splitT = timing::Seconds();
        } else if (use > 0 && g_canSet(owner)) {
            g_ownUseT = timing::Seconds();
            UseInstant(owner, v);  // instant gear: the setter uses it
        }
        if (g_splitPending && (keymove::StillReadsLeft() == 0 || timing::Seconds() - g_splitT > 0.25)) {
            g_splitPending = false;
            g_ownUseT = timing::Seconds();
            if (g_canSet(owner)) UseInstant(owner, v);
            static int logs = 0;
            if (logs++ < 10) logger::Write("GearScroll: Soul Splitter used after the move stick was held at rest");
        }
    }
    // Soul Splitter selected again after a ride on Despair (see NoteMounted).
    if (g_selectAfterRide && timing::Seconds() >= g_selectAfterRideT) {
        g_selectAfterRide = false;
        g_selectAfterRideT = 1e300;
        if (!g_virtual) {
            FollowOwner(owner);
            if (g_virtual) logger::Write("GearScroll: off Despair: Soul Splitter selected again");
        }
    }
    // The Soul Splitter selection ended: the real active gear set again through the setter (as the wheel does when it
    // comes back to the same gear), which redraws its icon. Picking the gear already under Soul Splitter, or a body
    // switch, changed nothing the HUD would notice. Retried while the game refuses gear changes (canSetActiveGear:
    // mid-attack, ...); it was dropped at the first refusal, and the icon kept showing Soul Splitter (live_1205b report).
    if (g_backTo && ++g_backFrames >= 2) {  // second half of the icon redraw (above)
        Handle back;
        back.p = g_backTo;  // takes over the reference held since the first half
        g_backTo = nullptr;
        bool ok = !g_virtual && owner == g_backOwner && g_canSet(owner) && CallSetter(owner, back.p);
        static int logs = 0;
        if (logs++ < 20) logger::Info("GearScroll: gear icon redraw: back on the real gear {}", ok ? "ok" : "NOT done");
    }
    if (g_redrawReq.load(std::memory_order_relaxed) && !g_virtual) {
        double now = timing::Seconds();
        if (g_redrawUntil == 0) g_redrawUntil = now + kRedrawS;
        Handle active;
        g_getActiveHook.call<Handle*>(owner, &active);
        bool done = active.p && g_canSet(owner);
        if (done && !CallSetter(owner, active.p)) {
            // The game refuses setting the gear that is already active, so nothing redraws (2026-12-07 session: the
            // icon kept showing Soul Splitter). Another holdable gear now, the real one again two frames later
            // (both in one frame redrew nothing either): the HUD redraws for each change and ends on the real gear.
            Handle gear[kMaxGear];
            int n = OwnedGear(owner, gear);
            void* holdable = CanActivateFn(active.p);
            const char* how = "no other gear to go through";
            for (int i = 0; i < n; ++i) {
                if (gear[i].p == active.p || CanActivateFn(gear[i].p) != holdable) continue;
                if (CallSetter(owner, gear[i].p)) {
                    AddRef(active.p);
                    g_backTo = active.p;
                    g_backOwner = owner;
                    g_backFrames = 0;
                    how = "through another gear, back in 2 frames";
                } else {
                    how = "refused";
                }
                break;
            }
            static int logs = 0;
            if (logs++ < 20) logger::Info("GearScroll: gear icon redraw {}", how);
        }
        if (done || now > g_redrawUntil) {
            static int logs = 0;
            if (!done && logs++ < 10)
                logger::Write("GearScroll: gear icon not redrawn (the game refused gear changes for 3 s)");
            g_redrawReq = false;
            g_redrawUntil = 0;
        }
    }
    for (; pad != 0; pad += pad > 0 ? -1 : 1) Step(owner, pad > 0 ? 1 : -1);
    // Scrolling up (away from you) steps forward in the inventory's Gear order (Redemption, Deathgrip, Soul Splitter,
    // Voidwalker), scrolling down steps back (2026-11-30).
    for (long k = dw / 120; k != 0; k += k > 0 ? -1 : 1) Step(owner, k > 0 ? 1 : -1);
}

bool TickGuarded(void* owner, long dw, int pad, int use) {
    __try {
        Tick(owner, dw, pad, use);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* PlayerRaw() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// No player in the game (its world is gone), a load running or done: the captured owner is dropped or put aside
// before anything reads it (gearownerlogic.h). The game's getPlayer is only asked outside loads, with an owner.
void DropGoneOwner() {
    if (!g_getPlayer) return;  // not found: OwnerAlive is the only check, as before
    void* owner = g_owner;
    bool loading = framelimiter::Loading();
    const void* player = g_ownerWatch.NeedsPlayer(owner, loading) ? PlayerRaw() : nullptr;
    const void* kept = owner;
    bool dropped = g_ownerWatch.Frame(kept, loading, player);
    if (kept != owner) g_owner.compare_exchange_strong(owner, const_cast<void*>(kept));  // a newer call wins
    static int logs = 0;
    if (dropped && logs++ < 5)
        logger::Write(player ? "GearScroll: the gear owner didn't survive the load, waiting for the new one"
                             : "GearScroll: no player any more (the world went), gear owner dropped");
}

// Game thread, start of every frame.
void OnTick() {
    ReadGearInputs();
    DropGoneOwner();
    GearRefreshTick();  // also outside gameplay: the swap happens in a scene
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    void* owner = g_owner;
    int pad = g_padSteps.exchange(0);
    int use = g_useQueued.exchange(0);
    bool padIgnored = g_padIgnored.exchange(false);
    if (!InGameplay()) {
        g_lastWheel = wheel;
        if (padIgnored || dw <= -120 || dw >= 120) NoteIgnored();
        return;
    }
    g_ignoredIn[0] = 0;  // back in gameplay: log the next menu again
    if (!owner) {
        g_lastWheel = wheel;
        return;
    }
    if (OwnerAlive(owner) && !OwnerComponentsOk(owner)) {  // being taken apart: wait for the game's next call
        NoteBrokenOwner(owner);
        g_lastWheel = wheel;
        return;
    }
    if (!OwnerAlive(owner)) {
        g_lastWheel = wheel;
        g_owner.compare_exchange_strong(owner, nullptr);  // the game hands us the new one with its next call
        g_virtual = nullptr;
        g_underCleared = false;
        static int logs = 0;
        if (logs++ < 3) logger::Write("GearScroll: the gear owner is gone (level change?), waiting for the new one");
        return;
    }
    bool mounted = Mounted(owner);
    NoteMounted(mounted);
    int pass = kTake;
    if (g_virtual) {
        // On an attach point (bomb, stone, lantern, gun) or a push ball held / dragged (the DLC balls aren't on the
        // attach points: isCarrying says no, v0.6.0-80 report).
        bool carrying = CarryingNow(owner) || rolleyball::PlayerHoldsBall();
        g_carrying.store(carrying, std::memory_order_relaxed);
        int type = 0;
        bool valid = false;
        bool record = HookRecord(owner, &type, &valid);
        bool under = DeathgripUnder();
        bool split = SplitOf(owner);
        g_splitNow.store(split, std::memory_order_relaxed);
        void* targetObj = nullptr;
        int target = record && split ? SplitTargetOf(owner, type, &targetObj) : splitterclick::kTargetUnknown;
        StatueGrab(split, target == splitterclick::kTargetOther ? targetObj : nullptr, true);
        bool enemy = record && g_enemyWins.load(std::memory_order_relaxed) &&
                     splitterclick::EnemyTarget(type, valid, under, split, target,
                                                g_splitGrip.load(std::memory_order_relaxed));
        pass = splitterclick::Decide(StateAllowsGear(owner), carrying, record && type != 0 && valid,
                                     g_carryWins.load(std::memory_order_relaxed), enemy);
        if (pass == kNoGearState && g_underCleared) pass = splitterclick::kDrop;  // not the stand-in pistol
        // What Deathgrip's record holds while Soul Splitter is selected (the large-enemy report, 2026-12-09).
        static int lastType = -1, lastTarget = -1, logs = 0;
        static bool lastValid = false, lastUnder = false, lastSplit = false;
        if ((type != lastType || valid != lastValid || under != lastUnder || split != lastSplit ||
             target != lastTarget) && logs < 80) {
            ++logs;
            static constexpr const char* kTargetNames[] = {", target not read", ", target the other soul", ", target "};
            std::string cls = target == splitterclick::kTargetOther && scriptvm::Ready() ? scriptvm::ClassName(targetObj)
                                                                                         : std::string();
            logger::Info("GearScroll: Soul Splitter selected, Deathgrip target record type {} valid {}, Deathgrip under "
                         "it {}, split {}{}{}{}",
                         type, valid ? 1 : 0, under ? 1 : 0, split ? 1 : 0,
                         split && type != 0 ? kTargetNames[target] : "", cls,
                         enemy && split ? " (the press goes to Deathgrip)" : "");
        }
        lastType = type;
        lastValid = valid;
        lastUnder = under;
        lastSplit = split;
        lastTarget = target;
    }
    if (!g_virtual && g_statue) StatueGrab(SplitOf(owner), nullptr, false);
    {
        // The selection's end (for InstantInIcon), and its icon kept: a save or a HUD rebuild redraws the gear icon from
        // the real active gear (Redemption under Soul Splitter: the pistol showed after a save, 2026-12-20 report).
        static bool wasSelected = false;
        static double lastIcon = 0;
        bool selected = g_virtual != nullptr;
        double now = timing::Seconds();
        if (wasSelected && !selected) g_instantLeftT = now;
        wasSelected = selected;
        if (selected && g_underCleared && now - lastIcon >= 0.5) {
            lastIcon = now;
            ShowIcon(kInstantIcon, false);
        }
    }
    if (pass != g_pass.exchange(pass) && g_virtual) {
        static int logs = 0;
        if (logs++ < 40) {
            if (pass == kTake) logger::Write("GearScroll: free state, middle click uses Soul Splitter");
            else logger::Info("GearScroll: middle click goes to the game ({})", PassReason(pass));
        }
    }
    LogClicks();
    if (g_wheelBound.load(std::memory_order_relaxed)) {
        g_lastWheel = wheel;  // the wheel is the game's (another command is bound to it): no gear steps from it
        dw = 0;
    }
    bool wheelStep = dw <= -120 || dw >= 120;
    if (mounted) {
        g_lastWheel = wheel;
        if (wheelStep || pad || use) {
            static int logs = 0;
            if (logs++ < 10) logger::Write("GearScroll: ignored while riding Despair");
        }
        return;
    }
    bool focus = camera::FocusCameraActive();
    if (focus != g_focus) {
        g_focus = focus;
        g_focusLogged = false;
    }
    long focusDw = 0;  // focus notches that switched no target: they switch gear
    if (focus) {
        g_lastWheel = wheel;
        if (wheelStep) {
            if (!g_focusDw) {
                g_focusT = timing::Seconds();
                g_focusSounds = g_targetSounds.load(std::memory_order_relaxed);
                g_focusTarget = enemyinfo::LockedTarget();
            }
            g_focusDw += dw - dw % 120;
        } else if (wheelStep && !g_focusLogged) {
            g_focusLogged = true;
            static int logs = 0;
            if (logs++ < 20) logger::Write("GearScroll: focus (lock-on) active, the wheel switches the target (game)");
        }
        if (g_focusDw && timing::Seconds() - g_focusT >= kFocusWaitS) {
            unsigned sounds = g_targetSounds.load(std::memory_order_relaxed) - g_focusSounds;
            void* target = enemyinfo::LockedTarget();
            // The lock-on target (the focus reticle's) changed, or (target unknown) the change-target sound played.
            bool switched = g_focusTarget && target ? target != g_focusTarget : sounds != 0;
            static int logs = 0;
            if (switched) {
                if (logs++ < 30)
                    logger::Info("GearScroll: focus, the wheel switched the target (game; target {} -> {}, {} sound(s))",
                                 g_focusTarget, target, sounds);
            } else {
                focusDw = g_focusDw;
                if (logs++ < 30)
                    logger::Info("GearScroll: focus with no other target: the wheel switches gear (target {} kept, {} "
                                 "sound(s))",
                                 target, sounds);
            }
            g_focusDw = 0;
        }
        wheelStep = false;
        dw = 0;
    } else {
        g_focusDw = 0;
    }
    if (focusDw) {
        dw = focusDw;
        wheelStep = true;
    }
    if (wheelStep && !focusDw) g_lastWheel = wheel - dw % 120;
    static bool logged = false;
    if (!TickGuarded(owner, wheelStep ? dw : 0, pad, use) && !logged) {
        logged = true;
        logger::Write("GearScroll: exception while switching gear; skipped");
    }
}

// XInput thread: the configured next/previous buttons during gameplay. They're hidden from the game then.
void OnPad(DWORD user, WORD& buttons) {
    if (user != 0) return;
    WORD next = g_padNext, prev = g_padPrev, mask = next | prev;
    WORD pressed = buttons & ~g_padLast;
    g_padLast = buttons;
    if (!mask || !g_owner || g_mounted) return;  // on the horse the buttons are the game's
    if (!InGameplay()) {  // menus: the buttons are the game's (menu navigation)
        if (pressed & mask) g_padIgnored = true;
        return;
    }
    if (pressed & next) ++g_padSteps;
    if (pressed & prev) --g_padSteps;
    buttons &= static_cast<WORD>(~mask);
}

// Soul Splitter is selected on the body you control and a press of the gear-use input may use it (gameplay, not
// riding, no aim up). Then splitterclick's rules (g_pass: carried objects, Deathgrip targets, the move state) decide.
// Window / XInput threads.
bool SplitterInputTakeable() {
    return g_virtual && g_owner == g_virtualOwner && !g_mounted && InGameplay() && TakeForSplitter();
}

// One press / release event of a keyboard / mouse gear-use input (the middle click's rules): a taken press is queued
// for the game thread (g_useQueued: split, or rejoin when split). True: hide the event from the game.
bool GearInputEvent(splitterclick::PadGear& s, bool press, bool repeats) {
    int pass = g_pass;
    bool take = press && (!repeats || !s.last) && SplitterInputTakeable();
    auto o = splitterclick::EventStep(s, press, repeats, take, pass);
    if (o.use) {
        ++g_useQueued;
        ++g_clicksToSplitter;
        ++g_splitterClicksTotal;
    }
    if (o.passed && pass > 0 && pass < splitterclick::kCount) ++g_clicksToGame[pass];
    return o.hide;
}

// Window thread: while instant gear is selected, the gear-use input (middle click, or the mouse button / key bound to
// the game's gear-use command: GearInputs) uses it instead of the real gear, but only when the game's own gear button
// would use the gear: not while the move state has its own use for the button (holding a bomb, carrying an object,
// ...) and not with a Deathgrip target in reach. A release follows its press: it is hidden only if the press was.
splitterclick::PadGear g_mouseGear[5];  // window thread, per mouse button (keycombologic::kMouseButtons)
void OnMouse(RAWMOUSE& m) {
    USHORT f = m.usButtonFlags;
    uint32_t inputs = g_gearInputs.load(std::memory_order_relaxed);
    for (int i = 0; i < 5; ++i) {
        const auto& b = keycombologic::kMouseButtons[i];
        if (!(f & (b.down | b.up))) continue;
        auto& s = g_mouseGear[i];
        if (!IsGearInput(inputs, b.vk) && !s.hidden) continue;  // a taken press keeps its release
        if ((f & b.down) && GearInputEvent(s, true, false)) f &= static_cast<USHORT>(~b.down);
        if ((f & b.up) && GearInputEvent(s, false, false)) f &= static_cast<USHORT>(~b.up);
    }
    m.usButtonFlags = f;
}

// Window thread: a key bound to the game's gear-use command, as the middle click above (its auto-repeats are part of
// the press; releases also reach this filter while the game is in the background or the DS2Fix menu is open).
splitterclick::PadGear g_keyGear[256];  // window thread, per VK
void OnKey(RAWKEYBOARD& k) {
    int vk = k.VKey;
    if (vk <= 0 || vk >= 0xFF) return;  // hidden by an earlier filter
    auto& s = g_keyGear[vk];
    bool press = !(k.Flags & RI_KEY_BREAK);
    if (!s.hidden && !s.last &&
        !IsGearKey(g_gearInputs.load(std::memory_order_relaxed), vk, k.MakeCode, (k.Flags & RI_KEY_E0) != 0))
        return;
    if (GearInputEvent(s, press, true)) {
        k.VKey = 0xFF;
        k.MakeCode = 0;
    }
}

// XInput thread: gear switching by the held Wrath button ([Gear] ControllerHold, the Controller tab's "LB + D-pad"):
// while it is held the potion buttons step gear and never reach the game, alone they are the game's potions
// (gearcombologic.h). The buttons are the ones those actions are on now (padbinds::ButtonOf), so a remapped pad keeps
// the pairing. On the horse, where gear can't be switched, the pair does nothing (no potion either).
void OnPadCombo(XINPUT_GAMEPAD& pad) {
    const int hold = padbinds::ButtonOf(::padbinds::Wrath), next = padbinds::ButtonOf(::padbinds::GearRight),
              prev = padbinds::ButtonOf(::padbinds::GearLeft);
    auto down = [&](int b) { return ::padbinds::Down(pad.wButtons, pad.bLeftTrigger, pad.bRightTrigger, b); };
    auto o = gearcombo::Step(g_padCombo, down(hold), down(next), down(prev), PadHold() && InGameplay());
    if (o.step && g_owner && !g_mounted) g_padSteps += o.step;
    uint16_t buttons = pad.wButtons;
    if (o.hideNext) ::padbinds::Clear(buttons, pad.bLeftTrigger, pad.bRightTrigger, next);
    if (o.hidePrev) ::padbinds::Clear(buttons, pad.bLeftTrigger, pad.bRightTrigger, prev);
    pad.wButtons = buttons;
}

// XInput thread: the right trigger, the game's gear button on the pad (its pad map has no other layout). With Soul
// Splitter selected a press uses it, as a taken middle click does (same conditions, same use path: g_useQueued), and
// the trigger reads 0 to the game until it is released (splitterclicklogic.h PadStep). Anything else: untouched.
void OnPadState(DWORD user, XINPUT_GAMEPAD& pad) {
    if (user != 0) return;
    OnPadCombo(pad);
    // The gear button: the one the game's Use gear action (GEAR_DISPLAY) is on now (RT unless the controller bindings
    // moved it; padbinds::GearButton).
    const int gearButton = padbinds::GearButton();
    bool down = ::padbinds::Down(pad.wButtons, pad.bLeftTrigger, pad.bRightTrigger, gearButton);
    bool take = down && !g_padGear.last && SplitterInputTakeable();
    int pass = g_pass;
    auto o = splitterclick::PadStep(g_padGear, down, take, pass);
    if (o.use) {
        ++g_useQueued;
        ++g_padToSplitter;
        ++g_padUsesTotal;
    }
    if (o.passed && pass > 0 && pass < splitterclick::kCount) ++g_padToGame[pass];  // the reason at the press
    if (o.hide) {
        uint16_t buttons = pad.wButtons;
        ::padbinds::Clear(buttons, pad.bLeftTrigger, pad.bRightTrigger, gearButton);
        pad.wButtons = buttons;
    }
}
}  // namespace

unsigned short PadStepButtons() { return static_cast<unsigned short>(g_padNext.load() | g_padPrev.load()); }
// Buttons named in ControllerNext / ControllerPrev win: an ini that has them keeps its behaviour.
bool PadHold() { return g_padHold.load(std::memory_order_relaxed) && !PadStepButtons(); }
unsigned short PadNextButton() { return g_padNext.load(); }
unsigned short PadPrevButton() { return g_padPrev.load(); }
unsigned PadSplitterUses() { return g_padUsesTotal.load(std::memory_order_relaxed); }

unsigned GearInputsPacked() { return g_gearInputs.load(std::memory_order_relaxed); }
bool WheelLeftToGame() { return g_wheelBound.load(std::memory_order_relaxed); }

bool Riding() { return g_mounted; }
// Soul Splitter selected, or left less than 0.6 s ago: the gear change away from it plays Redemption's pips for a
// moment (2026-12-20 report: Soul Splitter -> Voidwalker showed the pistol's ammo for a split second).
bool InstantSelected() { return g_virtual != nullptr; }
bool InstantInIcon() {
    return g_virtual != nullptr || timing::Seconds() - g_instantLeftT.load(std::memory_order_relaxed) < 0.6;
}
bool CarryWins() { return g_carryWins.load(); }
void SetCarryWins(bool on) {
    if (g_carryWins.exchange(on) != on)
        logger::Info("GearScroll: with Soul Splitter selected, a carried object {} (F2 Dev > Testing)",
                     on ? "gets the middle click (throw)" : "doesn't change the middle click (as before)");
}
bool Carrying() { return g_carrying.load(std::memory_order_relaxed); }
int ClickPass() { return g_pass.load(std::memory_order_relaxed); }
bool SplitNow() { return g_splitNow.load(std::memory_order_relaxed); }
unsigned SplitterClicks() { return g_splitterClicksTotal.load(std::memory_order_relaxed); }
bool MoveState(void** state, void** desc) {
    void* owner = g_owner;
    if (!g_stateOff || !OwnerAlive(owner)) return false;
    __try {
        auto* st = *reinterpret_cast<char* const*>(static_cast<const char*>(owner) + g_stateOff);
        *state = st;
        *desc = st ? *reinterpret_cast<void* const*>(st + g_descOff) : nullptr;
        return st != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool EnemyWins() { return g_enemyWins.load(); }
void SetEnemyWins(bool on) {
    if (g_enemyWins.exchange(on) != on)
        logger::Info("GearScroll: with Deathgrip under Soul Splitter, an enemy in Deathgrip's reach {} (test switch)",
                     on ? "gets the middle click (Deathgrip)" : "doesn't change the middle click (Soul Splitter)");
}
bool SplitGrip() { return g_splitGrip.load(); }
void SetSplitGrip(bool on) {
    if (g_splitGrip.exchange(on) != on)
        logger::Info("GearScroll: split, a Deathgrip target other than the other soul {} (test switch)",
                     on ? "gets the press (Deathgrip)" : "doesn't change the press (rejoin)");
}
void SetClearUnder(bool on) { g_clearUnder = on; }
bool SplitStill() { return g_splitStill.load(); }
void SetSplitStill(bool on) {
    if (g_splitStill.exchange(on) != on)
        logger::Info("GearScroll: middle-click split {} (dev switch)",
                     on ? "stops the movement first" : "at once, as before");
}
// Only an owner that can be read: one being taken apart is no owner for the callers either (gun.cpp's input context
// detour called the game's BFG item lookup on it every frame after a travel while split: 5 first-chance exceptions in
// getComponent and a crash dump, 2026-12-12).
void* Owner() {
    void* o = g_owner;
    return OwnerAlive(o) && OwnerComponentsOk(o) ? o : nullptr;
}

bool GearRefresh() { return g_refreshOn.load(); }
void SetGearRefresh(bool on) {
    if (g_refreshOn.exchange(on) != on)
        logger::Info("GearScroll: gear refresh after a story swap {} (F2 Dev > Testing)", on ? "on" : "off");
}

namespace {
int ActiveSlotOf(void* owner) {
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    if (!active.p) return -1;
    void* cls = ClassOf(active.p);
    for (int slot = 0; slot < gearlist::kSlots; ++slot)
        for (std::string_view name : gearlist::kRadialGear[slot]) {
            if (name.empty()) break;
            uint64_t h = gearlist::NameHash(name);
            if (g_isAName(cls, &h)) return slot;
        }
    return -1;
}

int ActiveSlotGuarded(void* owner) {
    __try {
        return ActiveSlotOf(owner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}

int SlotOfItem(void* item) {
    void* cls = ClassOf(item);
    for (int slot = 0; slot < gearlist::kSlots; ++slot)
        for (std::string_view name : gearlist::kRadialGear[slot]) {
            if (name.empty()) break;
            uint64_t h = gearlist::NameHash(name);
            if (g_isAName(cls, &h)) return slot;
        }
    return -1;
}

int SlotOfItemGuarded(void* item) {
    __try {
        return SlotOfItem(item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}

// ---- gear refresh after a story swap (#48; see the top of the file). Game thread.
namespace gs = scriptfix::gearswap;
constexpr int kVEquip = 0x540, kVUnequip = 0x550;  // item vfuncs (the load's attach 0x450 equips through 0x540)
constexpr int kItemEquipped = 0x330;
constexpr const char* kSlotNames[gearlist::kSlots] = {"Redemption", "Deathgrip", "Interdiction / Soul Splitter",
                                                      "Voidwalker / Phasewalker"};
gs::Snapshot g_gearSnap;
gs::Pending g_gearPending;
const void* g_pendingOwner = nullptr;
double g_gearLook = 0;
double g_staleFor = 0;
const void* g_staleDone = nullptr;  // stale active gear already replaced (once per pointer)
std::atomic<unsigned> g_swaps{0}, g_refreshes{0};
std::atomic<int> g_lastSwapSlot{-1}, g_afterEquipped{-1}, g_afterActive{-1};

const char* SlotName(int slot) { return slot >= 0 && slot < gearlist::kSlots ? kSlotNames[slot] : "no radial slot"; }

void ReadGear(void* owner, gs::Snapshot& out) {
    out = {};
    Handle active, inv, gear;
    g_getActiveHook.call<Handle*>(owner, &active);
    out.active = active.p;
    if (!g_nameReady) {  // getGearByHotKey initializes the cached "Gear" name on its first call
        Handle unused;
        g_getByHotKey(owner, &unused, 0);
        g_nameReady = true;
    }
    g_invGet(owner, &inv);
    if (!inv.p) return;
    g_containerGet(inv.p, &gear, g_gearName);
    if (!gear.p) return;
    auto* base = static_cast<char*>(gear.p);
    int count = *reinterpret_cast<int32_t*>(base + 0x38);
    void** items = count > 0 ? *reinterpret_cast<void***>(base + 0x30) : nullptr;
    for (int i = 0; i < count && out.n < gs::kMaxItems; ++i) {
        void* item = items[i];
        if (!item) continue;
        void* cls = ClassOf(item);
        auto isA = reinterpret_cast<bool(__fastcall*)(void*, void*)>((*reinterpret_cast<void***>(cls))[4]);
        if (!isA(cls, *g_gearClass)) continue;
        out.items[out.n++] = {item, SlotOfItem(item), *(static_cast<const uint8_t*>(item) + kItemEquipped) != 0};
    }
    out.owner = owner;  // only a complete read counts
}

bool ReadGearGuarded(void* owner, gs::Snapshot& out) {
    __try {
        ReadGear(owner, out);
        return out.owner != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = {};
        return false;
    }
}

bool CallItemVfunc(void* item, int slot) {
    __try {
        (*reinterpret_cast<void(__fastcall***)(void*)>(item))[slot / 8](item);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetActiveGuarded(void* owner, void* item) {
    __try {
        if (!g_canSet(owner)) return false;
        CallSetter(owner, item);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The refresh, as a load does it: (unequip,) equip, active gear.
void RefreshSwapped(void* owner, const gs::Swap& swap, const gs::Snapshot& now) {
    gs::Plan plan = gs::Decide(swap, now);
    if (!plan.act) {
        logger::Info("GearScroll: gear refresh skipped: the new {} item is no longer owned", SlotName(swap.slot));
        return;
    }
    void* item = const_cast<void*>(swap.newItem);
    bool wantActive = plan.setActive || now.active == swap.newItem;
    bool un = !plan.unequipFirst || CallItemVfunc(item, kVUnequip);
    bool eq = un && CallItemVfunc(item, kVEquip);
    gs::Snapshot after;
    ReadGearGuarded(owner, after);
    bool setter = false;
    if (eq && wantActive && after.active != swap.newItem) {
        setter = SetActiveGuarded(owner, item);
        ReadGearGuarded(owner, after);
    }
    const gs::Item* it = after.Find(swap.newItem);
    g_afterEquipped = it ? (it->equipped ? 1 : 0) : -1;
    g_afterActive = after.active == swap.newItem ? 1 : 0;
    ++g_refreshes;
    logger::Info("GearScroll: gear refresh after the swap ({}): {}equip {}{}; now equipped {}, active gear {}",
                 SlotName(swap.slot), plan.unequipFirst ? (un ? "unequip + " : "unequip FAILED, no ") : "",
                 eq ? "done" : (un ? "FAILED" : "not run"),
                 wantActive ? (setter ? ", made the active gear (setActiveGear)"
                                      : (after.active == swap.newItem ? ", already the active gear"
                                                                      : ", NOT made active (the game refused)"))
                            : ", active gear left as the player chose",
                 it ? (it->equipped ? "yes" : "no") : "?", after.active == swap.newItem ? "is it" : "is another");
}

void GearRefreshTick() {
    double now = timing::Seconds();
    if (now - g_gearLook < 0.25) return;
    double dt = g_gearLook > 0 ? now - g_gearLook : 0;
    g_gearLook = now;
    void* owner = g_owner;
    bool broken = owner && OwnerAlive(owner) && !OwnerComponentsOk(owner);
    if (broken) NoteBrokenOwner(owner);
    if (framelimiter::Loading() || !owner || !OwnerAlive(owner) || broken || !g_invGet || !g_containerGet ||
        !g_isAName || !g_gearClass) {
        g_gearSnap = {};  // a load equips everything afresh itself
        g_gearPending.active = false;
        return;
    }
    gs::Snapshot cur;
    if (!ReadGearGuarded(owner, cur)) return;
    gs::Swap swap = gs::Detect(g_gearSnap, cur);
    if (swap.found) {
        const gs::Item* added = cur.Find(swap.newItem);
        ++g_swaps;
        g_lastSwapSlot = swap.slot;
        logger::Info("GearScroll: gear swap by a script: {} item {} ({}equipped{}) left the inventory, new item {} "
                     "(equipped flag {}) came in its place; {}",
                     SlotName(swap.slot), swap.oldItem, swap.oldEquipped ? "" : "not ",
                     swap.oldActive ? ", the active gear" : "", swap.newItem, added && added->equipped ? 1 : 0,
                     g_refreshOn ? "refreshing it as a load does after 1 s of gameplay"
                                 : "NOT refreshed (F2 Dev > Testing switch off)");
        if (g_refreshOn) {
            g_gearPending.Start(swap);
            g_pendingOwner = owner;
        }
    }
    // Remember the slot of the active gear while it is owned (for a stale one below).
    static const void* activeSeen = nullptr;
    static int activeSlot = -1;
    if (const gs::Item* a = cur.Find(cur.active)) {
        activeSeen = a->p;
        activeSlot = a->slot;
    }
    g_gearSnap = cur;
    if (g_pendingOwner != owner) g_gearPending.active = false;
    bool gameplay = gamestate::InGameplay() && !Mounted(owner);
    if (g_gearPending.Step(gameplay, dt)) {
        RefreshSwapped(owner, g_gearPending.swap, cur);
        g_staleFor = 0;
        return;
    }
    // An active gear that isn't owned any more (and no swap pending): the owned item of its radial slot takes over.
    bool stale = g_refreshOn && cur.active && !cur.Find(cur.active) && cur.active == activeSeen && activeSlot >= 0 &&
                 cur.active != g_staleDone && !g_gearPending.active;
    g_staleFor = stale && gameplay ? g_staleFor + std::min(dt, 0.5) : 0;
    if (g_staleFor < gs::kGameplayFor) return;
    g_staleFor = 0;
    g_staleDone = cur.active;
    for (int i = 0; i < cur.n; ++i)
        if (cur.items[i].slot == activeSlot) {
            bool ok = SetActiveGuarded(owner, const_cast<void*>(cur.items[i].p));
            logger::Info("GearScroll: the active gear ({}) is no longer in the inventory: the owned {} item made active "
                         "({})",
                         SlotName(activeSlot), SlotName(activeSlot), ok ? "setActiveGear" : "the game refused");
            return;
        }
    logger::Info("GearScroll: the active gear ({}) is no longer in the inventory and nothing owned replaces it; left "
                 "alone",
                 SlotName(activeSlot));
}

bool SelectSlot(void* owner, int slot) {
    if (!g_canSet(owner)) return false;
    Handle gear[kMaxGear];
    int n = OwnedGear(owner, gear);
    for (int i = 0; i < n; ++i)
        if (SlotOfItem(gear[i].p) == slot) {
            if (g_virtualOwner == owner) g_virtual = nullptr, g_underCleared = false;
            CallSetter(owner, gear[i].p);
            return true;
        }
    return false;
}
}  // namespace

bool TestSelectGear(int slot) {
    void* owner = g_owner;
    if (!owner || !OwnerAlive(owner) || !g_setActive || !g_isAName) return false;
    bool ok = SelectSlot(owner, slot);
    logger::Info("GearScroll: check: radial gear slot {} {}", slot, ok ? "selected" : "not owned / not selectable now");
    return ok;
}

bool DeathgripTarget(void** gear, int* type, bool* valid) {
    void* owner = g_owner;
    if (!g_hookGear || !owner || !OwnerAlive(owner)) return false;
    __try {
        auto* g = static_cast<const char*>(g_hookGear(owner, false));
        if (!g) return false;
        *gear = const_cast<char*>(g);
        *type = *reinterpret_cast<const int32_t*>(g + g_hookTargetOff);
        *valid = *reinterpret_cast<const uint8_t*>(g + g_hookValidOff) != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

GearSwapInfo GearSwapNow() {
    GearSwapInfo i;
    i.swaps = g_swaps.load();
    i.refreshes = g_refreshes.load();
    i.slot = g_lastSwapSlot.load();
    i.equipped = g_afterEquipped.load();
    i.active = g_afterActive.load();
    i.pending = g_gearPending.active;
    return i;
}

int GearSummary(char* out, size_t cap) {
    out[0] = 0;
    const gs::Snapshot& g = g_gearSnap;
    size_t len = 0;
    for (int i = 0; i < g.n && len + 64 < cap; ++i)
        len += std::snprintf(out + len, cap - len, "%s%s%s%s", i ? ", " : "", SlotName(g.items[i].slot),
                             g.items[i].equipped ? " (equipped)" : " (not equipped)",
                             g.items[i].p == g.active ? " [active]" : "");
    if (g.active && !g.Find(g.active) && len + 40 < cap)
        std::snprintf(out + len, cap - len, "%sactive gear not in the inventory", g.n ? "; " : "");
    return g.owner ? g.n : -1;
}

int ActiveRadialSlot() {
    void* owner = g_owner;
    return owner && OwnerAlive(owner) && g_isAName ? ActiveSlotGuarded(owner) : -2;
}

void Reload() {
    g_padNext = ReadPadButton(L"ControllerNext", L"None");
    g_padPrev = ReadPadButton(L"ControllerPrev", L"None");
    g_padHold = config::GetBool(kSection, L"ControllerHold", true);
}

void Install() {
    Reload();
    uintptr_t get = memory::Resolve(patches::kGetActiveGear);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (!g_getPlayer) logger::Write("GearScroll: getPlayer not found (a gear owner left from a gone world isn't dropped)");
    g_getByHotKey = reinterpret_cast<GetGearByHotKey_t>(memory::Resolve(patches::kGetGearByHotKey));
    g_setActive = reinterpret_cast<SetActiveGear_t>(memory::Resolve(patches::kSetActiveGear));
    g_canSet = reinterpret_cast<CanSetActiveGear_t>(memory::Resolve(patches::kCanSetActiveGear));
    uintptr_t lookup = memory::Resolve(patches::kGearLookup), find = memory::Resolve(patches::kGearFind);
    g_isAName = reinterpret_cast<ClassIsAName_t>(memory::Resolve(patches::kClassIsAName));
    if (lookup && find && g_getByHotKey) {
        g_invGet = reinterpret_cast<InventoryGet_t>(memory::RelTarget(lookup + 0x39, 1, 5));
        g_containerGet = reinterpret_cast<ContainerGet_t>(memory::RelTarget(lookup + 0x8B, 1, 5));
        g_gearClass = reinterpret_cast<void**>(memory::RelTarget(find + 0x53, 3, 7));
        g_gearName = reinterpret_cast<void*>(memory::RelTarget(reinterpret_cast<uintptr_t>(g_getByHotKey) + 0x62, 3, 7));
    }
    // setActiveGear's mount check: mov al, [gear desc +0x3C0]; shr al, 5; test al, 1; jne; mov eax, [rdi + flags];
    // shr eax, N; test al, 1 (refused while mounted unless the gear is MountEquippable).
    if (auto* c = reinterpret_cast<const uint8_t*>(g_setActive)) {
        const uint8_t* m = c + 0x58;
        if (m[0] == 0x8A && m[1] == 0x81 && m[6] == 0xC0 && m[7] == 0xE8 && m[11] == 0x75 && m[13] == 0x8B &&
            m[14] == 0x87 && m[19] == 0xC1 && m[20] == 0xE8 && m[21] < 32) {
            g_mountedOff = *reinterpret_cast<const int32_t*>(m + 15);
            g_mountedMask = 1u << m[21];
        } else {
            logger::Write("GearScroll: mounted check not found (wheel stays on while riding Despair)");
        }
    }
    g_isCarrying = reinterpret_cast<IsCarrying_t>(memory::Resolve(patches::kIsCarrying));
    if (!g_isCarrying) logger::Write("GearScroll: isCarrying not found (a carried object doesn't win over Soul Splitter)");
    // The game's GhostHookConditional: the Deathgrip gear lookup it calls and the two target fields it tests.
    if (uintptr_t cond = memory::Resolve(patches::kGhostHookConditional)) {
        g_hookGear = reinterpret_cast<GetHookGear_t>(memory::RelTarget(cond + 0x65, 1, 5));
        g_hookTargetOff = *reinterpret_cast<const int32_t*>(cond + 0x85);
        g_hookValidOff = *reinterpret_cast<const int32_t*>(cond + 0x8E);
    } else {
        logger::Write("GearScroll: Deathgrip target check not found (middle click always uses a selected Soul Splitter)");
    }
    // The gear-button handler's state check (mov rsi, [rcx+D]; mov eax, [rsi+F]; shr eax, N) and where the gear
    // owner keeps its move state (canSetActiveGear: lea rdx, [rcx+S] at +0x1B).
    uintptr_t input = memory::Resolve(patches::kGearInputState);
    uintptr_t canSet = reinterpret_cast<uintptr_t>(g_canSet);
    if (input && canSet) {
        g_stateOff = *reinterpret_cast<const int32_t*>(canSet + 0x1E);
        g_descOff = *reinterpret_cast<const int8_t*>(input + 0x22);
        g_flagsOff = *reinterpret_cast<const int32_t*>(input + 0x25);
        g_allowGearMask = 1u << (*reinterpret_cast<const uint8_t*>(input + 0x2B) & 31);
    } else {
        logger::Write("GearScroll: gear state check not found (middle click uses a selected Soul Splitter in every state)");
    }
    if (!get || !g_getByHotKey || !g_setActive || !g_canSet || !g_invGet || !g_isAName || !gfx::Install()) {
        logger::Write("GearScroll: NOT applied");
        buildcheck::MarkOff(buildcheck::Feature::GearScroll);
        return;
    }
    hooks::Inline(g_getActiveHook, reinterpret_cast<void*>(get), reinterpret_cast<void*>(&GetActiveGearDetour));
    if (!g_getActiveHook) {
        logger::Info("GearScroll: failed to hook {:#x}", get);
        return;
    }
    // The gear-button handler's "no gear" answer: mov rax, [r14+0x10]; mov eax, [rax+disp32] at +0x250.
    static constexpr uint8_t kNoGear[] = {0x49, 0x8B, 0x46, 0x10, 0x8B, 0x80};
    if (input && std::memcmp(reinterpret_cast<const void*>(input + 0x250), kNoGear, sizeof kNoGear) == 0) {
        g_gearDefaultOff = *reinterpret_cast<const int32_t*>(input + 0x256);
        hooks::Inline(g_gearButtonHook, reinterpret_cast<void*>(input), reinterpret_cast<void*>(&GearButtonDetour));
    }
    if (!g_gearButtonHook)
        logger::Write("GearScroll: gear-button handler not hooked (the gear key can aim the gear under Soul Splitter)");
    hooks::Inline(g_setActiveHook, reinterpret_cast<void*>(g_setActive), reinterpret_cast<void*>(&SetActiveGearDetour));
    if (!g_setActiveHook)
        logger::Write("GearScroll: setActiveGear not hooked (a gear picked in the radial keeps a Soul Splitter selection)");
    framelimiter::AddTickListener(OnTick);
    audio::SetPostWatcher(OnSoundPosted);
    input::AddPadFilter(OnPad);
    input::AddPadStateFilter(OnPadState);
    g_installed = true;
    logger::Info("GearScroll: installed (mouse wheel switches gear)");
}

// After keycombos (keybinds::Install): its filters turn a combo's key / button into the spare key first, so a combo
// isn't taken as its plain key, and a gear-use input bound to a combo (a spare key) is seen as the game sees it.
void InstallInputFilters() {
    if (!g_installed) return;
    input::AddMouseFilter(OnMouse);
    input::AddKeyFilter(OnKey);
}
}  // namespace fixes::gearscroll
