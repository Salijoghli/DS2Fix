// Skip in-game scenes the game gives no skip for: camera pans to a door or a bridge, Karn walking, boss intros and
// phase scenes, the short "cinematic_NN" reveals. [CutsceneSkip] Enabled, Key.
//
// How these scenes run (worlds.bin, decoded with the BOD package dumper; addresses in patches.h, kCine*):
//   A scene is a "cinematic" world object with a CinematicComponent holding a DSCinematic: a DSCinematicDirector group
//   (Length, MainCinematic = takes the camera, Skippable, camera in/out times, PlayerPositionObject...) and world-object
//   groups, each a list of tracks: DSCameraStateTrack (switches to a freecamera, the "cinematic camera" fov.cpp sees),
//   MovementTrack / property tracks (curves), SAnimationTrack / DSAnimationTrack (stage animations), VisScriptTrack
//   (named script events at set times, e.g. 'DLC1_Crypt_Rm05_SummonIce'), SoundTrack, VOTrack, RumbleTrack,
//   CameraShakeTrack, FadeSceneTrack, SlowTimeTrack, Enable{Input,Attacks}Track, ShowUITrack, JumpTrack, SkipTrack.
//   Level scripts play them with a CinematicModule (CinematicName): output 0 when it starts, output 1
//   (onCinematicComplete) when it ends, output 3 (onSkipped) instead when the player skipped it (output 1 too only if
//   the module has FireCompleteOnSkipped, which 4 of ~290 modules set). The script's follow-up (re-enable control,
//   set the "..._Completed" save flag, open the door, spawn the wave) hangs off output 1.
//   worlds.bin has 641 scenes: 60 flagged Skippable (the story cutscenes, the 3 pre-rendered videos), 451 main scenes
//   without the flag (0.3 s to 95 s, median 7 s; these get no skip), 130 background ones (no camera).
//   Skippable scenes: after 2 s any key or pad button shows the game's "Skip" prompt (HudButtons) for 5 s, a second
//   press sets the instance's skipped flag; the instance then stops where it is, the camera snaps back, sounds marked
//   StopOnSkip stop, and the listener is told onCinematicComplete(skipped = true).
//
// Why the game's own skip alone isn't safe for the other scenes: it stops the sequence where it is, so VisScript
// events after that point never fire (193 of the 451 scenes have them), curves stop mid-way, and the CinematicModule
// fires onSkipped, which those scripts don't listen to: control would stay off, the door shut, the flag unset.
//
// What DS2Fix does instead, for main scenes without the Skippable flag (pre-rendered videos and Skippable cutscenes
// keep the game's own skip unchanged):
//   1. The game's own skip prompt is switched on for them (the director's Skippable test, kCineSkippable): any key or
//      pad button after 2 s shows "Skip", a second press confirms, exactly as in the game's skippable cutscenes. The
//      skip key (Space) and a left click skip at once, once the scene has run 1 s (the click's press and release are
//      kept from the game by the raw mouse filter). The prompt's state sits in the
//      DSCinematic (+0x30) and the game never clears it, so it is cleared when the scene starts again. From the
//      keyboard DS2Fix decides the prompt itself (the game's show check missed keyboard presses, its confirm takes any
//      key still held): any fresh key but Esc shows it, only a later fresh Enter confirms it, the game's own confirm
//      counts only from a controller (cutscenelogic::PromptShows / PromptConfirms / GameConfirmCounts). Space's and
//      the click's press and release are kept from the game (raw keyboard / mouse filter).
//      Esc pauses in every scene and never skips (user decision 2026-12-07; until then it skipped DS2Fix's scenes and
//      in the game's own cutscenes showed / confirmed the game's prompt instead of pausing): it always reaches the
//      game, DS2Fix never counts it for the prompt, and the game's own prompt block is passed over while Esc is down
//      and 0.15 s after its release (cutscenelogic::PromptKeptFromEsc; OnSkippableTest), so its key check can't take
//      it either. The scene then runs as with the prompt hidden, where Esc opens the pause menu.
//      The prompt's key picture on keyboard / mouse is the left click: the HUD movie's cancel picture is chosen when the
//      HUD loads (OnCancelPicture, cutscenelogic::PromptShowsClick); the menus' Back keeps Esc.
//   2. The skip fast-forwards the scene to its end within the frame: the instance's own update is called with ~100 time
//      steps until the director says it is over, so every track runs to the end in order (all VisScript events fire,
//      camera states, fades, slow time, input / attacks switches and curves end in their final state). Sound, VO,
//      rumble and camera shake triggers are muted on the way (all of them would fire in one frame).
//   3. The stop then takes the game's skip path (camera back at once, cinematic sounds stopped) and right after it
//      the skipped flag is cleared again, so the listener is told a normal finish: the CinematicModule fires output 1
//      (onCinematicComplete) and the level script carries on as if the scene had played out.
//   4. Scenes whose level script runs timed steps alongside them (world-time Delay chains started together with the
//      scene: spawns, move states, method calls; cutscenetimed.h lists them). Skipping before them handed the script
//      its "finished" too early: in Z2_MD3_Rm04_Combat_Cine (skipped at 3.1 of 12 s) the finish set Ben, Rick, Tick
//      and Tavi to combat at 3.1 s, but the script summons Rick, Tick and Tavi at 7.7-9.3 s and then sets them to
//      their intro idle, so they never got the combat behaviour; afterwards the throne in Z2_MD3 gave no Action prompt.
//      v0.6.x held the skip until the table's time (many DLC scenes waited seconds or couldn't be skipped). Now the
//      script's delays run on with the fast-forward: every running DelayModule timer of the scene's world (the
//      world's timer list, kDelayInput / kTimerTick) is moved on by each step's time, and those that come due fire in
//      due order, as the list's tick does (marked removed, then the module's callback: output 0, restart if it
//      loops), so they happen in the scene's order and before its finish. Delays due after the scene's natural end
//      are moved on by its remaining time; looping ones keep their pace. A delay may play another scene, so the
//      fast-forward runs at the start of the CinematicManager's update (kCineManagerUpdate) in the next frame, not
//      inside its loop over the playing scenes. Without those (game code not found) a skip waits for the table's
//      time as before, with no skip prompt until then.
//   5. Scenes whose finish cancels a walk their start began (cutscenetimed::kWalks, z3_Earth_Rm03/Rm05_AngelBarrier_Cine:
//      the start sends Uriel to the barrier, her arrival plays "Cine - RemoveBarrier" and 1.5 s later removes the
//      barrier, the finish sets her ambient). The scene's CinematicModule firing its start output (Module::fireOutput
//      hook) names the walk module: the link's target whose own links match worlds.bin. A skip first warps the
//      character onto the walk's end (Monster.warp, as the arena fix does) and keeps the scene playing until the walk
//      module fires its arrival output itself (at most 2 s), then fast-forwards. If the finish comes before the arrival
//      (that wait ran out, or in the game alone a walk slower than the scene), the walk module's arrival output is
//      fired right before the finish runs, through the game's own fireOutput, so the script runs in the game's order
//      (arrival chain, then the finish's "ambient"). A walk scene whose walk module wasn't found isn't skipped.
//   6. Control back after a skip (cutscenelogic::AfterSkip; always on). The table in 4 comes from worlds.bin; a step it
//      misses can still land after the skip and undo the scene's own end: v0.6.0, Z4_LD_08 Intro_Cine (the Samael boss
//      intro, 12 s): its start turns control off, and control-off's InputDisabled output starts a 5 s Delay -> Death
//      "Special - Walk Forward"; the scene's VisScript event EndWalk at 12.0 s puts him back in "Idle - Move". Skipped
//      at 3.3 s (the table said 3.0), EndWalk fired in the fast-forward, the finish gave control back, and 1.7 s later
//      the walk started with nothing left to stop it: Death stuck in a slow scripted walk. The table now covers those
//      outputs, the skip runs that 5 s delay before the scene's EndWalk (4), and as a safety net, from the skip until
//      the scene's natural end + 1 s, with no other scene playing: Death in a move state only scripts set and that
//      holds him (the walk, the cinematic idles) while the player has control is put in "Idle - Move" with
//      Character::stateByName, the call the scripts' setcharactermovestate makes and the state they end those with;
//      control switched off after the skip and still off at the natural end is switched back on
//      (Game.setEnableCharacterControl). Logged "CutsceneSkip: control given back after the skip ...".
// Each skip is logged ("CutsceneSkip: skipped <scene> ...") with what the module was told.
//
// Story videos (the new game / NG+ opening; cutscenelogic::VideoKeys, OnVideoPrompt): the video the level's load
// plays has the game's skip prompt (same routine, state at player +0x60), which reads no keyboard once a pad is the
// game's active user. Right after that routine DS2Fix decides for keyboard and mouse: Space / a left click skip
// (confirmed set, the game's own finish), Esc and other keys show the prompt, Enter confirms it, the game's confirm
// counts only from a controller. Always on (game tests 2026-12-12: with a pad and keyboard only). Logged
// "CutsceneSkip: story video ...". Probe: DS2Fix_videokeystest.
//
// Scenes stuck at their end (vanilla #19, "the Guardian scene never ends": after the Heart of the Mountain boss the
// objective stayed and the way on stayed shut): a main scene's instance runs until its director passes its length,
// then the manager stops it and the CinematicModule fires onCinematicComplete, which the level script's follow-up hangs
// off (Z1_OS_03_Cinema_9_1_VSM: Z1_Boss_Corruption_Cinematic's complete -> "Cutscene9.1 Done" -> control back, the
// boss-dead flag, the reward and objective chain). Every scene ends within a frame of its length (the skip above
// relies on it), so a main scene (any: the game's Skippable ones too) whose update still says "running" after
// sitting at its end for scenestuck::kStuckAfter (5 s) of its own updates, with no popup or menu window up (an item
// popup the scene waits for resets the wait), is stuck. DS2Fix then ends it the way a skip does: the stop takes the
// game's skip path and the skipped flag is cleared again before the listener runs, so the module gets a normal
// finish and the script carries on as if the scene had ended. Nothing else (no control-back watch). Logged
// "CutsceneSkip: scene <name> stuck at its end ...".
// The probe DS2Fix_scenestucktest holds the next main scene at its end as if stuck.
//
// Esc / Start after any scene (escguardlogic.h): the game opens its pause menu on the pause key's release. A press made
// while any scene runs (the game's own skip prompt in its cutscenes or in these, a video, an NPC dialogue camera)
// reaches the game and does its job there, but when the scene ends before the key is let go, the release used to land
// in gameplay and open the pause menu (v0.6.0: a scene in Z4_LD_04 skipped with the game's own prompt). Such a
// release is now kept from the game (Esc: raw keyboard filter; Start: pad filter, which keeps reporting the button
// held), and a press within 0.3 s of that end, when the key was pressed in the scene within 0.5 s of its end, is taken
// as more of the same skip. The game then still thinks the key is held; it gets the release at the next scene or
// loading screen (Esc: sent then; Start: reported up then), or the player's next press settles it. "A scene runs" =
// the camera is cinematic or the NPC dialogue camera (camera::ScriptedCameraActive), a Bink video plays, and not in
// the 0.25 s after a main scene's update said it is over (the camera follows a frame or two later). Not while the game
// is paused (a pause menu over a scene keeps the state). Logged "CutsceneSkip: Esc ... after the scene". F2 Dev >
// Testing switches it until confirmed. Esc no longer skips any scene (it pauses), so for Esc this now covers a press
// meant for the pause menu whose scene ended (a natural end, a Space / click skip) before its release, and the NPC
// dialogue camera.
//
// Rides: the griffon flight to the Lostlight (Z3_AO_03, after Cutscene 15.1; the only ride in worlds.bin) is no scene:
// the level script spawns a Bird actor (griffon/griffon_ao, native class Bird, PathToFollowNames =
// Z3_AO_03_Griffin_FlightPath_01, 86,235 units), which grabs Death and flies its BirdFlight move state along that
// path (HUD on, player steers a little). Its end is a trigger region on the path (Z3_AO_03_Dismount_Trg_01 at ~78,700):
// the dismount cinematic, onDismountEvent, minimap, Dust, fast travel, spawn point, save. Space / a click (while the
// ride is skippable, ridelist.h) move the flight forward along its own path to skipTo (~69,700: 2,000 units before the
// first trigger the rest of the path runs into, the Z3_LD region name), so every trigger is still flown through and
// the script ends the ride as usual; the jump only cuts the open-sky stretch. Logged "CutsceneSkip: ride <path>
// skipped ...". Not confirmed in game yet: on only with the probe's flag file.

#include "fixes/cutsceneskip.h"

#include "buildcheck.h"
#include "config.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <format>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "cutscenelogic.h"
#include "escguardlogic.h"
#include "fixes/arena.h"
#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/introvideos.h"
#include "gearlist.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menu/menu.h"
#include "fixes/gamestate.h"
#include "patches.h"
#include "scriptfixlogic.h"
#include "timing.h"

namespace fixes::cutsceneskip {
namespace {

// CinematicInstance
constexpr int kInstGroups = 0x90;   // group instance handles (array); [0] = director instance
constexpr int kInstSkipped = 0xD8;  // bool
// director group instance / desc
constexpr int kDirInstDesc = 0x20;  // -> DSCinematicDirector desc
constexpr int kDirInstTime = 0x30;  // float, scene time
constexpr int kDescLength = 0x20;   // float
constexpr int kDescMain = 0x24;     // bool MainCinematic
constexpr int kDescFlags = 0x4C;    // word; bit 2 Skippable
constexpr int kModuleName = 0x58;   // CinematicModule: Name CinematicName
constexpr int kComponentOwner = 0x10;
constexpr int kGetNameSlot = 0x58;  // WorldObject vtable: const Name* getName()

using Name = uint64_t;
using IsAName_t = bool(__fastcall*)(void* cls, const uint64_t* nameHash);
using GetClass_t = void*(__fastcall*)(void*);
using NameStr_t = const char*(__fastcall*)(const Name*);
using GetName_t = const Name*(__fastcall*)(void*);

constexpr uint64_t kDirectorHash = gearlist::NameHash("CinematicDirector");
constexpr uint64_t kMutedHash[] = {gearlist::NameHash(cutscenelogic::kMutedTracks[0]),
                                   gearlist::NameHash(cutscenelogic::kMutedTracks[1]),
                                   gearlist::NameHash(cutscenelogic::kMutedTracks[2]),
                                   gearlist::NameHash(cutscenelogic::kMutedTracks[3])};

IsAName_t g_isAName = nullptr;
NameStr_t g_nameStr = nullptr;

SafetyHookInline g_updateHook, g_stopHook;
SafetyHookMid g_videoHook, g_skippableHook, g_triggerHook, g_playedHook, g_moduleHook, g_fireHook, g_pictureHook;
uintptr_t g_skippableTo = 0, g_triggerSkipTo = 0;
uintptr_t g_skippablePast = 0;  // past the game's prompt block (the Skippable test's je target)

std::atomic<bool> g_enabled{true};
std::atomic<bool> g_showPrompt{true};  // [CutsceneSkip] ShowPrompt
std::atomic<int> g_key{VK_SPACE};

// ---- game thread state
bool g_fastForward = false;  // inside a fast-forward: triggers counted / muted, no forced prompt
int g_fired = 0, g_muted = 0;

struct Named {
    void* inst;
    char name[96];
};
Named g_names[8] = {};
int g_nextName = 0;

void* g_cur = nullptr;  // eligible scene seen last
std::atomic<bool> g_skipGame{false};  // SkipGameScenes
void* g_native = nullptr;  // the game's own Skippable scene seen last (prompt hidden)
char g_curName[96] = "";
float g_curTime = 0, g_curLength = 0;
double g_curSeen = 0;  // when it last updated
unsigned g_serial = 0;
bool g_keyWas = false;  // mouse-button skip key only (keyboard keys come from OnKey)
bool g_skipRequest = false;
float g_curSkipFrom = 0;          // scene time from which the current scene may be skipped (0 = at once)
bool g_curNoSkip = false;         // its script's timed steps run to (nearly) its end: no skip offered
const char* g_pending = nullptr;  // a skip asked for before g_curSkipFrom (its reason)
bool g_promptShownLogged = false;  // "skip prompt shown by DS2Fix" logged for the current scene
bool g_promptUndoLogged = false;   // "the game's confirm from a key undone" logged for the current scene
double g_promptShownAt = 0;        // when the current scene's prompt was first seen up (0 = not up)

// ---- the script's delays run on with a skip (kCineManagerUpdate, kDelayInput, kTimerTick; game thread)
constexpr int kInstWorld = 0xA8;     // CinematicInstance: World
constexpr int kWorldTimers = 0xA0;   // World: the script timer list
constexpr int kArrayPtr = 0x10;      // timer list / CinematicManager: pointer array
constexpr int kArrayCount = 0x18;    // its count
constexpr int kTimerDuration = 0x10, kTimerElapsed = 0x14, kTimerOneShot = 0x18, kTimerRemoved = 0x19;
constexpr int kTimerOwner = 0x20, kTimerCallback = 0x28;
constexpr int kDelayLoop = 0x5D;     // DelayModule: Loop
constexpr int kMaxTimers = 2048;     // per list and step (every kind of timer of the world is on that list)
using DelayFire_t = void(__fastcall*)(void* module);

SafetyHookInline g_managerHook;
const void* g_timerVt = nullptr;      // the delegate timer's vtable
DelayFire_t g_delayFire = nullptr;    // DelayModule's timer callback
bool g_delaysOn = false;              // all found and hooked: a skip runs the script's delays on, so no hold

std::atomic<bool> g_testLate{false};  // test only (dev cutlate=1): no delay run, no hold, as before the hold table
bool DelaysNow() { return g_delaysOn && !g_testLate.load(); }
void* g_ffInst = nullptr;             // a skip asked for: fast-forwarded at its manager's next update
const char* g_ffReason = nullptr;
int g_ffWait = 0;                     // updates it waited for that
void* g_ffDone = nullptr;             // fast-forwarded this frame: its update returns "over"

struct DelayRun {
    void* lists[2] = {};
    int nLists = 0;
    float remaining = 0, advanced = 0;  // scene time left at the skip, world time moved on so far
    float sceneTime = 0;                // scene time at the skip
    int fired = 0, moved = 0, loops = 0, logged = 0;
    bool capped = false;
};
DelayRun g_run;

void Hold(const char* reason) {
    if (g_pending) return;
    g_pending = reason;
    logger::Info("CutsceneSkip: skip ({}) held until {:.1f} s: the scene's script still runs timed steps until then",
                 reason, g_curSkipFrom);
}

// ---- skip presses kept from the game (OnKey runs on the window thread, before the game sees the event)
// While a scene DS2Fix skips plays, the skip key (Space) is DS2Fix's: the press and its release never reach the game
// (no jump after the scene), and the press asks for the skip. Esc always reaches the game (it pauses).
std::atomic<int64_t> g_sceneUntilMs{0};  // an eligible scene updated lately (set each update, game thread)
// Esc on the keyboard (window thread): down now, and when it was last released (ms, 0 = never). The game's own prompt
// block is passed over meanwhile (cutscenelogic::PromptKeptFromEsc).
std::atomic<bool> g_escDown{false};
std::atomic<int64_t> g_escUpMs{0};
std::atomic<unsigned> g_clickPictures{0};     // UI_CANCEL picture lookups seen (the first few are logged)
std::atomic<int> g_pressedVk{0};         // a skip press waiting for the game thread
std::atomic<bool> g_promptPress{false};  // a key press for the game's skip prompt waiting for the game thread
std::atomic<bool> g_promptKeyPress{false};  // ... of the prompt key (Enter), which may confirm it
std::atomic<bool> g_keyHeld[256] = {};   // keys down (window thread): a press is counted once, not its auto-repeat
std::atomic<bool> g_swallowUp[256] = {};  // swallowed presses whose release (and auto-repeat) is swallowed too

// ---- the game's own Skippable scenes with both options on (cutscenelogic::GameSceneConfirmCounts): DS2Fix shows the
// game's prompt on a keyboard press its own check missed, and undoes its confirm from a key that isn't a confirm.
// Always on (game test 2026-12-14: CS03, Nathaniel's scene); dev sw=gamekeys=0 for comparisons.
std::atomic<bool> g_gameKeysOn{true};
std::atomic<int64_t> g_gameSceneUntilMs{0};   // such a scene updated lately (game thread)
std::atomic<bool> g_gamePromptPress{false};   // a fresh key (not Esc) pressed in it (window thread)
std::atomic<int64_t> g_gameConfirmMs{0};      // last fresh Enter / Space / left click in it
void* g_gameInst = nullptr;                   // the scene seen last (game thread)
int64_t g_gameShownMs = 0;                    // when its prompt was first seen up (0 = not up)
bool g_gameShowLogged = false, g_gameUndoLogged = false;

// ---- story videos (cutscenelogic::VideoKeys): the game's Skippable scenes while a Bink video plays
// 0 = DS2Fix's keys in videos (always), test only: 1 = as before them (the game's prompt check alone; dev
// sw=videokeys=0), 2 = none of DS2Fix's scene input or prompt handling at all (sw=cutvanilla, videokeystest).
std::atomic<int> g_videoMode{0};
std::atomic<int64_t> g_videoUntilMs{0};  // a story video with DS2Fix's keys updated lately (game thread)
float g_videoTime = 0;
double g_videoSeen = 0, g_videoShownAt = 0;
bool g_videoShown = false, g_videoConfirmed = false;  // the prompt state at the last update
bool g_videoShowLogged = false, g_videoUndoLogged = false;
unsigned g_videoSerial = 0, g_videoSkips = 0;
const char* g_videoLastSkip = "";
uintptr_t g_inputMgrSlot = 0;  // the game's input manager pointer (read from the prompt routine; log only)
bool Vanilla() { return g_videoMode.load() == 2; }

bool IsMouseVk(int vk) {
    return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2;
}

// ---- Esc / Start after any scene (escguardlogic.h; see the top of this file)
std::atomic<bool> g_endGuardOn{true};  // always on (game test 2026-12-12); dev sw=endguard for tests
std::atomic<bool> g_sceneOn{false};    // a scene runs (game thread; read by the keyboard and pad filters)
std::atomic<int64_t> g_sceneEndMs{-1000000};  // a main scene's update said it is over
std::atomic<unsigned> g_endKept{0};           // presses / releases kept from the game (probe)
std::mutex g_guardMutex;                      // window thread (Esc), pad and game threads
escguard::Guard g_escGuard, g_startGuard[4];

void NoteSceneEnd() { g_sceneEndMs = static_cast<int64_t>(timing::Ms()); }

void* g_pendingClear[4] = {};  // skipped instances whose skipped flag goes back to 0 after their stop

// ---- scenes stuck at their end (#19; game thread unless noted)
scriptfix::scenestuck::Watch g_stuck;
double g_stuckLast = 0;           // the watched instance's previous update
bool g_stuckNoted = false;        // "sits at its end" logged for the watched instance
bool g_stuckBlockLogged = false;  // "waits while <window> is up" logged for it
void* g_rescued = nullptr;        // instance finished by DS2Fix, until its stop
double g_rescueStop = -100;       // its stop
std::atomic<unsigned> g_stuckFinished{0}, g_stuckTold{0};
char g_stuckName[96] = "";
bool g_simArm = false;      // probe: hold the next main scene at its end
void* g_simInst = nullptr;  // probe: the instance held there
double g_simSince = 0;      // probe: held since (let go after 20 s, e.g. with the F2 switch off)
char g_lastSkipped[96] = "";
double g_lastStop = -100;

void (*g_listener)(const Event&) = nullptr;

void Notify(const Event& e) {
    if (g_listener) g_listener(e);
}

// ---- guarded reads (no C++ objects here: SEH)

void* ClassOf(void* obj) {
    __try {
        auto getClass = reinterpret_cast<GetClass_t>((*reinterpret_cast<void***>(obj))[1]);
        return getClass(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool IsA(void* obj, uint64_t hash) {
    void* cls = obj && g_isAName ? ClassOf(obj) : nullptr;
    if (!cls) return false;
    __try {
        return g_isAName(cls, &hash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Director instance and desc of a playing instance, null if it has none.
bool Director(uint8_t* inst, uint8_t*& dirInst, uint8_t*& desc) {
    dirInst = desc = nullptr;
    __try {
        auto groups = *reinterpret_cast<uint8_t***>(inst + kInstGroups);
        if (!groups) return false;
        dirInst = groups[0];
        desc = dirInst ? *reinterpret_cast<uint8_t**>(dirInst + kDirInstDesc) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return desc != nullptr;
}

cutscenelogic::Scene Inspect(uint8_t* inst) {
    cutscenelogic::Scene s;
    uint8_t *dirInst, *desc;
    if (!Director(inst, dirInst, desc) || !IsA(desc, kDirectorHash)) return s;
    __try {
        s.director = true;
        s.main = desc[kDescMain] != 0;
        s.skippable = (*reinterpret_cast<uint16_t*>(desc + kDescFlags) & 4) != 0;
        s.length = *reinterpret_cast<float*>(desc + kDescLength);
        s.time = *reinterpret_cast<float*>(dirInst + kDirInstTime);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s.director = false;
    }
    return s;
}

bool DescSkippable(uint8_t* desc) {  // the game's own Skippable flag (its prompt runs for it)
    __try {
        return (*reinterpret_cast<uint16_t*>(desc + kDescFlags) & 4) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool DescEligible(uint8_t* desc) {  // from the director desc alone (pre-update hook)
    __try {
        return desc[kDescMain] != 0 && (*reinterpret_cast<uint16_t*>(desc + kDescFlags) & 4) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CopyName(const Name* n, char* out, size_t cap) {
    out[0] = 0;
    __try {
        const char* s = n && *n && g_nameStr ? g_nameStr(n) : nullptr;
        if (s) strncpy_s(out, cap, s, _TRUNCATE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

void OwnerName(void* component, char* out, size_t cap) {
    out[0] = 0;
    const Name* n = nullptr;
    __try {
        void* owner = *reinterpret_cast<void**>(static_cast<char*>(component) + kComponentOwner);
        if (owner) n = reinterpret_cast<GetName_t>((*reinterpret_cast<void***>(owner))[kGetNameSlot / 8])(owner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = nullptr;
    }
    if (n) CopyName(n, out, cap);
}

bool& SkippedFlag(uint8_t* inst) { return *reinterpret_cast<bool*>(inst + kInstSkipped); }

// ---- the game's skip prompt state in the playing DSCinematic (instance +0xA0; +0x30 {bool shown, confirmed; float
// delay, shownAt, duration}, set up 0 / 2 s / 0 / 5 s by the DSCinematic's constructor 0x14030B418; the prompt routine
// sets shown and confirmed, nothing in the game clears them again: a scene played again starts with what was left)
constexpr int kInstCinematic = 0xA0, kCinePrompt = 0x30;
struct PromptState {
    bool shown = false, confirmed = false;
    float delay = 2.0f;
};

uint8_t* PromptOf(uint8_t* inst) {
    __try {
        auto cine = *reinterpret_cast<uint8_t**>(inst + kInstCinematic);
        return cine ? cine + kCinePrompt : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ReadPrompt(uint8_t* p, PromptState& out) {
    if (!p) return false;
    __try {
        out.shown = p[0] != 0;
        out.confirmed = p[1] != 0;
        out.delay = *reinterpret_cast<float*>(p + 4);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ShowPrompt(uint8_t* p, float time) {  // the game's code draws it from its next update and hides it after 5 s
    if (!p) return false;
    __try {
        *reinterpret_cast<float*>(p + 8) = time;
        p[0] = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool UndoConfirm(uint8_t* p) {  // cutscenelogic::UndoGameConfirm on the game's bytes (+0x38 shown-at kept)
    if (!p) return false;
    __try {
        auto f = cutscenelogic::UndoGameConfirm({p[0] != 0, p[1] != 0});
        p[0] = f.shown ? 1 : 0;
        p[1] = f.confirmed ? 1 : 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ClearPrompt(uint8_t* p) {
    if (!p) return false;
    __try {
        p[0] = p[1] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* NameOf(void* inst) {
    for (auto& n : g_names)
        if (n.inst == inst) return n.name;
    return "";
}

// ---- walks (cutscenetimed::kWalks)

using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using NameDtor_t = void(__fastcall*)(Name*);
using GetPlayer_t = void*(__fastcall*)(void*);
using FindObject_t = void*(__fastcall*)(void* world, const Name*);
using GetPos_t = float*(__fastcall*)(void*, float*);
using SetPos_t = void(__fastcall*)(void*, const float*);
using FireOutput_t = void(__fastcall*)(void*, int);
constexpr int kModuleLinks = 0x30, kModuleLinkCount = 0x38, kLinkSize = 0x18;  // Module: {int output, int input, target}
constexpr int kFireOutputSlot = 0xC8;                                         // Module vtable: fireOutput(module, output)
constexpr int kWorldOffset = 0x58;                                            // WorldObject: World*
constexpr int kSetPosSlot = 0x68, kGetPosSlot = 0x70;                         // WorldObject vtable

NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
GetPlayer_t g_getPlayer = nullptr;
FindObject_t g_find = nullptr;
uint64_t g_walkHash[std::size(cutscenetimed::kWalks)] = {};

struct WalkState {
    const cutscenetimed::Walk* walk = nullptr;  // started by its scene, not finished yet
    void* cine = nullptr;                       // the scene's CinematicModule
    void* module = nullptr;                     // its walk module (aifollowpathmodule)
    bool arrived = false, moved = false, warned = false;
    double heldAt = 0;  // a skip waits for the arrival since
};
WalkState g_walk;
void (*g_walkDone)(const char* scene) = nullptr;

// ---- control back after a skip (cutscenelogic::AfterSkip; game thread)
using StateByName_t = bool(__fastcall*)(void* character, const Name* state, bool onlyIfOther);
using SetControl_t = void(__fastcall*)(void* unused, bool on);
constexpr int kCharMoveStates = 0x3B0;  // Character: move state machine; its +0x10 = current state, Name at +0x18
constexpr int kGameControl = 0x1E0;     // game object: 1 = the player controls Death

StateByName_t g_stateByName = nullptr;
bool(__fastcall* g_playAnimation)(void*, const Name*) = nullptr;
SetControl_t g_setControl = nullptr;
void** g_gameObject = nullptr;            // the global that holds the game object
cutscenelogic::AfterSkip g_after;
char g_afterScene[96] = "";
float g_ffTime = 0, g_ffLength = 0;  // scene time and length at the last fast-forward
double g_afterStop = 0;
std::atomic<unsigned> g_afterResets{0}, g_afterControl{0};
std::atomic<bool> g_afterHeld{false}, g_afterWatching{false};

struct Link {
    int output, input;
    void* target;
};

int ReadLinks(void* module, Link* out, int cap) {  // the module's link count, -1 if unreadable
    __try {
        int n = *reinterpret_cast<int*>(static_cast<char*>(module) + kModuleLinkCount);
        auto arr = *reinterpret_cast<char**>(static_cast<char*>(module) + kModuleLinks);
        if (n < 0 || n > 256 || (n && !arr)) return -1;
        for (int i = 0; i < n && i < cap; ++i)
            out[i] = {*reinterpret_cast<int*>(arr + i * kLinkSize), *reinterpret_cast<int*>(arr + i * kLinkSize + 8),
                      *reinterpret_cast<void**>(arr + i * kLinkSize + 0x10)};
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

uint64_t ReadName(void* module) {  // CinematicModule: CinematicName (a Name is its 64-bit hash)
    __try {
        return *reinterpret_cast<uint64_t*>(static_cast<char*>(module) + kModuleName);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool FireOutput(void* module, int output) {  // the game's own call, as CinematicModule fires its outputs
    __try {
        (*reinterpret_cast<FireOutput_t**>(module))[kFireOutputSlot / 8](module, output);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* FindObject(const char* name) {  // in Death's world
    if (!g_nameCtor || !g_nameDtor || !g_getPlayer || !g_find) return nullptr;
    __try {
        void* player = g_getPlayer(nullptr);
        void* world = player ? *reinterpret_cast<void**>(static_cast<char*>(player) + kWorldOffset) : nullptr;
        if (!world) return nullptr;
        Name n = 0;
        g_nameCtor(&n, name, false);
        void* obj = g_find(world, &n);
        g_nameDtor(&n);
        return obj;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool GetPos(void* obj, float* out) {
    __try {
        (*reinterpret_cast<GetPos_t**>(obj))[kGetPosSlot / 8](obj, out);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetPos(void* obj, const float* p) {
    __try {
        (*reinterpret_cast<SetPos_t**>(obj))[kSetPosSlot / 8](obj, p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Puts the walking character on the walk's end (once per walk).
void MoveToEnd() {
    if (g_walk.moved) return;
    g_walk.moved = true;
    const auto& w = *g_walk.walk;
    char who[64] = "";
    strncpy_s(who, w.character.data(), std::min(w.character.size(), sizeof who - 1));
    void* c = FindObject(who);
    if (!c) {
        logger::Info("CutsceneSkip: {} not found; NOT moved to the walk's end", who);
        return;
    }
    alignas(16) float from[4] = {}, to[4] = {w.end[0], w.end[1], w.end[2], 0.f}, now[4] = {};
    bool had = GetPos(c, from);
    const char* how = "Monster.warp";
    bool ok = fixes::arena::WarpMonster(c, {to[0], to[1], to[2]});
    if (!ok) {
        how = "setPosition (not a Monster)";
        ok = SetPos(c, to);
    }
    bool read = GetPos(c, now);
    logger::Info("CutsceneSkip: {} moved to the walk's end ({:.0f}, {:.0f}, {:.0f}) with {}: {} (was at {:.0f}, {:.0f}, "
                 "{:.0f}{}; now {:.0f}, {:.0f}, {:.0f}{})",
                 who, to[0], to[1], to[2], how, ok ? "done" : "FAILED", from[0], from[1], from[2], had ? "" : " ?", now[0],
                 now[1], now[2], read ? "" : " ?");
}

// Module::fireOutput entry (rcx = module, edx = output), game thread.
void OnFireOutput(safetyhook::Context& ctx) {
    void* m = reinterpret_cast<void*>(ctx.rcx);
    int out = static_cast<int>(ctx.rdx & 0xFFFFFFFF);
    if (!m) return;
    if (out == 1 && g_walkDone) {
        uint64_t h = ReadName(m);
        for (size_t i = 0; h && i < std::size(cutscenetimed::kWalks); ++i)
            if (h == g_walkHash[i]) g_walkDone(cutscenetimed::kWalks[i].scene.data());
    }
    if (g_walk.walk && m == g_walk.module && out == 1) {
        if (!g_walk.arrived)
            logger::Info("CutsceneSkip: {}'s walk arrived (its arrival output fired){}", g_walk.walk->character,
                         g_walk.moved ? ", after the move to its end" : "");
        g_walk.arrived = true;
        return;
    }
    if (g_walk.walk && m == g_walk.cine && out == 1) {  // the scene's finish, about to run its links
        const auto* w = g_walk.walk;
        if (g_walk.module && !g_walk.arrived) {
            logger::Info("CutsceneSkip: {} finishing before {}'s walk arrived (the finish cancels it); completing the "
                         "walk first",
                         w->scene, w->character);
            MoveToEnd();
            bool ok = FireOutput(g_walk.module, 1);
            logger::Info("CutsceneSkip: {}'s walk: arrival output fired by DS2Fix ({}); now the scene's finish",
                         w->character, ok ? "its script chain ran" : "call FAILED");
        }
        g_walk = {};
        return;
    }
    if (out != 0) return;
    uint64_t h = ReadName(m);
    if (!h) return;
    for (size_t i = 0; i < std::size(cutscenetimed::kWalks); ++i) {
        if (h != g_walkHash[i]) continue;
        const auto& w = cutscenetimed::kWalks[i];
        Link links[16];
        int n = ReadLinks(m, links, 16);
        void* found = nullptr;
        for (int k = 0; k < n && k < 16 && !found; ++k) {
            if (links[k].output != 0 || links[k].input != w.startInput || !links[k].target) continue;
            Link tl[4];
            int tn = ReadLinks(links[k].target, tl, 4);
            if (tn < 0 || tn > 4) continue;
            cutscenetimed::WalkLink wl[4] = {};
            for (int j = 0; j < tn; ++j) wl[j] = {tl[j].output, tl[j].input};
            if (cutscenelogic::WalkLinksMatch(w, wl, tn)) found = links[k].target;
        }
        g_walk = {};
        g_walk.walk = &w;
        g_walk.cine = m;
        g_walk.module = found;
        if (found)
            logger::Info("CutsceneSkip: {} started {}'s walk (its finish cancels it): a skip completes the walk first",
                         w.scene, w.character);
        else
            logger::Info("CutsceneSkip: {} started {}'s walk but the walk module wasn't found ({} links); the scene won't "
                         "be skipped",
                         w.scene, w.character, n);
        return;
    }
}

// A skip asked for in the current scene: true = keep the scene playing this frame (its walk hasn't arrived yet).
bool WalkHold() {
    const auto* w = cutscenelogic::FindWalk(g_curName);
    if (!w) return false;
    if (g_walk.walk != w || !g_walk.module) {
        if (!g_walk.warned) {
            g_walk.warned = true;
            logger::Info("CutsceneSkip: {} NOT skipped: its finish cancels {}'s walk and the walk wasn't found", w->scene,
                         w->character);
        }
        return true;
    }
    double now = timing::Seconds();
    if (!g_walk.moved && !g_walk.arrived) {
        g_walk.heldAt = now;
        MoveToEnd();
        logger::Info("CutsceneSkip: skip waits up to {:.0f} s for {}'s arrival", cutscenelogic::kArrivalWait, w->character);
    }
    if (cutscenelogic::WaitForArrival(true, g_walk.arrived, now - g_walk.heldAt)) return true;
    if (!g_walk.arrived && !g_walk.warned) {
        g_walk.warned = true;
        logger::Info("CutsceneSkip: {} didn't arrive within {:.0f} s; finishing the scene (her arrival output is fired "
                     "before the finish)",
                     w->character, cutscenelogic::kArrivalWait);
    }
    return false;
}

// ---- the script's delays (DelayModule timers in the world's timer list) run on with a skip: SEH reads / calls

// A pointer array (+0x10, count +0x18: the timer list, the CinematicManager's instances): count, -1 if unreadable.
int ReadPtrArray(void* owner, void** out, int cap) {
    __try {
        int n = *reinterpret_cast<int*>(static_cast<char*>(owner) + kArrayCount);
        auto arr = *reinterpret_cast<void***>(static_cast<char*>(owner) + kArrayPtr);
        if (n < 0 || n > 4096 || (n && !arr)) return -1;
        for (int i = 0; i < n && i < cap; ++i) out[i] = arr[i];
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool ArrayHolds(void* owner, void* p) {
    __try {
        int n = *reinterpret_cast<int*>(static_cast<char*>(owner) + kArrayCount);
        auto arr = *reinterpret_cast<void***>(static_cast<char*>(owner) + kArrayPtr);
        if (n < 0 || n > 4096 || (n && !arr)) return false;
        for (int i = 0; i < n; ++i)
            if (arr[i] == p) return true;
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* TimerList(void* world) {
    __try {
        return world ? *reinterpret_cast<void**>(static_cast<char*>(world) + kWorldTimers) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* InstWorld(uint8_t* inst) {
    __try {
        return *reinterpret_cast<void**>(inst + kInstWorld);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* PlayerWorld() {
    if (!g_getPlayer) return nullptr;
    __try {
        void* player = g_getPlayer(nullptr);
        return player ? *reinterpret_cast<void**>(static_cast<char*>(player) + kWorldOffset) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// A running DelayModule timer: the delegate timer type with DelayModule's callback, one-shot, not removed.
bool ReadDelay(void* t, cutscenelogic::Delay& d, void*& owner) {
    owner = nullptr;
    if (!t) return false;
    __try {
        auto p = static_cast<uint8_t*>(t);
        if (*reinterpret_cast<const void**>(p) != g_timerVt) return false;
        if (*reinterpret_cast<void**>(p + kTimerCallback) != reinterpret_cast<void*>(g_delayFire)) return false;
        if (p[kTimerRemoved] || !p[kTimerOneShot]) return false;
        owner = *reinterpret_cast<void**>(p + kTimerOwner);
        if (!owner) return false;
        d.duration = *reinterpret_cast<float*>(p + kTimerDuration);
        d.elapsed = *reinterpret_cast<float*>(p + kTimerElapsed);
        d.loop = static_cast<uint8_t*>(owner)[kDelayLoop] != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        owner = nullptr;
        return false;
    }
}

void MoveOn(void* t, float dt) {
    __try {
        *reinterpret_cast<float*>(static_cast<char*>(t) + kTimerElapsed) += dt;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// What the timer list's tick does with a due one-shot timer: off the list (the removed flag: the next tick drops it,
// as after a module's Stop), then its callback, DelayModule's: fireOutput(0), and Start again if it loops.
bool FireDelay(void* t, void* owner) {
    __try {
        static_cast<uint8_t*>(t)[kTimerRemoved] = 1;
        g_delayFire(owner);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void DelaysBegin(uint8_t* inst, float time, float length) {
    g_run = {};
    if (!DelaysNow()) return;
    g_run.sceneTime = time;
    g_run.remaining = std::isfinite(length) && std::isfinite(time) ? std::max(0.0f, length - time) : 0.0f;
    void* worlds[2] = {PlayerWorld(), InstWorld(inst)};
    for (void* w : worlds) {
        void* l = TimerList(w);
        if (l && (g_run.nLists == 0 || g_run.lists[0] != l)) g_run.lists[g_run.nLists++] = l;
    }
}

// One fast-forward step of the scene: the script's delays move on by the same time, and those that come due fire, in
// the order they would have.
void DelaysStep(float step) {
    float dt = cutscenelogic::DelayStep(step, g_run.remaining, g_run.advanced);
    if (dt <= 0) return;
    bool first = g_run.advanced == 0;
    g_run.advanced += dt;
    static void* timers[kMaxTimers];
    static void* ptrs[kMaxTimers];
    static void* owners[kMaxTimers];
    static cutscenelogic::Delay d[kMaxTimers];
    static int order[kMaxTimers];
    static bool due[kMaxTimers];
    for (int li = 0; li < g_run.nLists; ++li) {
        void* list = g_run.lists[li];
        int n = std::min(ReadPtrArray(list, timers, kMaxTimers), kMaxTimers);
        int m = 0;
        for (int i = 0; i < n; ++i) {
            void* owner;
            if (!ReadDelay(timers[i], d[m], owner)) continue;
            if (d[m].loop) {
                if (first) ++g_run.loops;
                continue;
            }
            ptrs[m] = timers[i];
            owners[m] = owner;
            ++m;
        }
        if (first) g_run.moved += m;
        int k = cutscenelogic::DueInStep(d, m, dt, order, kMaxTimers);
        for (int i = 0; i < m; ++i) due[i] = false;
        for (int j = 0; j < k; ++j) due[order[j]] = true;
        for (int i = 0; i < m; ++i)
            if (!due[i] && cutscenelogic::DelayRunsOn(d[i])) MoveOn(ptrs[i], dt);
        for (int j = 0; j < k; ++j) {
            int i = order[j];
            if (g_run.fired >= cutscenelogic::kMaxDelayFires) {
                g_run.capped = true;
                MoveOn(ptrs[i], dt);
                continue;
            }
            // A delay fired before it in this step may have stopped it (its module's Stop takes it off the list).
            cutscenelogic::Delay again;
            void* owner;
            if (!ArrayHolds(list, ptrs[i]) || !ReadDelay(ptrs[i], again, owner) || owner != owners[i]) continue;
            float at = g_run.sceneTime + g_run.advanced - dt + std::max(0.0f, d[i].duration - d[i].elapsed);
            bool ok = FireDelay(ptrs[i], owners[i]);
            ++g_run.fired;
            if (g_run.logged < 12) {
                ++g_run.logged;
                logger::Info("CutsceneSkip:   script delay of {:.1f} s done in the fast-forward, at scene time {:.1f}{}",
                             d[i].duration, at, ok ? "" : ": its call FAILED");
            }
        }
    }
}

// ---- hooks

using Update_t = bool(__fastcall*)(void*, float);

// After a skip DS2Fix made through the game's own skip path.
void GuardAfterSkip() {
    g_sceneUntilMs = 0;
    g_pressedVk = 0;
    NoteSceneEnd();
}

// Runs the scene to its end within this frame, then lets it stop through the game's skip path.
bool FastForward(uint8_t* inst, const cutscenelogic::Scene& s, const char* reason) {
    auto plan = cutscenelogic::PlanFastForward(s.length, s.time);
    g_ffTime = s.time;
    g_ffLength = s.length;
    SkippedFlag(inst) = false;
    g_fastForward = true;
    g_fired = g_muted = 0;
    DelaysBegin(inst, s.time, s.length);
    int steps = 0;
    bool ended = false;
    while (steps < plan.maxSteps) {
        ++steps;
        bool running = g_updateHook.call<bool>(inst, plan.step);
        DelaysStep(plan.step);  // the script's world-time delays alongside, step by step
        if (!running) {
            ended = true;
            break;
        }
    }
    // The rest of the scene's time for the delays (the scene's last step may have ended it early, or the cap).
    for (int i = 0; i < 64 && g_run.nLists && g_run.advanced < g_run.remaining; ++i) DelaysStep(plan.step);
    g_fastForward = false;
    g_sceneUntilMs = 0;
    g_pressedVk = 0;
    NoteSceneEnd();
    SkippedFlag(inst) = true;  // the stop takes the game's skip path; cleared again right after it (StopDetour)
    for (auto& p : g_pendingClear)
        if (!p || p == inst) {
            p = inst;
            break;
        }
    const char* name = NameOf(inst);
    strncpy_s(g_lastSkipped, name, _TRUNCATE);
    logger::Info("CutsceneSkip: skipped {} at {:.1f} of {:.1f} s ({}): {} {}, {} scene events still due fired on the way, {} "
                 "sound/VO/rumble/shake muted",
                 name[0] ? name : "scene", s.time, s.length, reason, ended ? "ran to its end in" : "did NOT reach its end in",
                 steps, g_fired, g_muted);
    if (!ended) logger::Write("CutsceneSkip: stopping it with the game's own skip instead");
    if (g_run.nLists)
        logger::Info("CutsceneSkip: the script's delays ran on {:.1f} s with it: {} came due and fired in order{} ({} "
                     "were running at the skip; {} looping ones left at their pace)",
                     g_run.advanced, g_run.fired, g_run.capped ? " (cap reached: the rest fire later)" : "", g_run.moved,
                     g_run.loops);
    else if (DelaysNow())
        logger::Write("CutsceneSkip: the script's timer list wasn't found; its delays run on their own time");
    Notify({Event::Skipped, name, reason, s.time, s.length, steps, g_fired, g_muted, ended, true});
    return false;
}

// A skip that may run now. It runs at the start of the scene's CinematicManager update next frame: the script's delays
// run on with it and may play another scene, which must not be added while the manager's loop over its scenes runs
// (that loop reads the array's begin and end once). Without that hook it runs here. true = done here (the update then
// returns "over").
bool Skip(uint8_t* inst, const cutscenelogic::Scene& s, const char* reason) {
    if (!g_managerHook) {
        FastForward(inst, s, reason);
        return true;
    }
    g_ffInst = inst;
    g_ffReason = reason;
    g_ffWait = 0;
    return false;
}

// CinematicManager::Update entry (kCineManagerUpdate): a skip asked for in one of its scenes runs now, before its loop.
uintptr_t __fastcall ManagerUpdateDetour(uint8_t* mgr, float dt) {
    if (g_ffInst && !g_fastForward && ArrayHolds(mgr, g_ffInst)) {
        auto inst = static_cast<uint8_t*>(g_ffInst);
        const char* reason = g_ffReason;
        g_ffInst = nullptr;
        auto s = Inspect(inst);
        if (cutscenelogic::Eligible(s)) {
            FastForward(inst, s, reason);
            g_ffDone = inst;
        }
    }
    return g_managerHook.call<uintptr_t>(mgr, dt);
}

// A main scene's update said "still running" (or the probe holds it): true = DS2Fix finished it now (return false).
bool g_testStuckOn = true;  // game thread; dev sw=scenestuck

bool StuckCheck(uint8_t* inst, const cutscenelogic::Scene& s) {
    if (!g_testStuckOn) return false;
    double now = timing::Seconds();
    bool same = g_stuck.inst == inst;
    double dt = same ? now - g_stuckLast : 0;
    if (!same) g_stuckNoted = g_stuckBlockLogged = false;
    g_stuckLast = now;
    const char* window = nullptr;
    bool blocked = framelimiter::Loading() || gamestate::MenuWindowUpNow(&window);
    auto act = g_stuck.Step(inst, s.time, s.length, blocked, dt);
    const char* name = NameOf(inst);
    if (!name[0]) name = "(unnamed)";
    if (blocked && scriptfix::scenestuck::AtEnd(s.time, s.length) && !g_stuckBlockLogged) {
        g_stuckBlockLogged = true;
        logger::Info("CutsceneSkip: scene {} is at its end ({:.1f} of {:.1f} s) while {} is up: waiting for it", name,
                     s.time, s.length, window ? window : "a loading screen");
    }
    if (g_stuck.atEnd >= 1.0 && !g_stuckNoted) {
        g_stuckNoted = true;
        logger::Info("CutsceneSkip: scene {} sits at its end ({:.1f} of {:.1f} s) and still runs; DS2Fix finishes it in "
                     "{:.0f} s unless it ends",
                     name, s.time, s.length, scriptfix::scenestuck::kStuckAfter - 1.0);
    }
    if (act != scriptfix::scenestuck::Watch::Finish) return false;
    SkippedFlag(inst) = true;  // the stop takes the game's skip path; cleared again right after it (StopDetour)
    for (auto& p : g_pendingClear)
        if (!p || p == inst) {
            p = inst;
            break;
        }
    g_rescued = inst;
    if (inst == g_simInst) g_simInst = nullptr;
    NoteSceneEnd();
    strncpy_s(g_stuckName, name, _TRUNCATE);
    ++g_stuckFinished;
    logger::Info("CutsceneSkip: scene {} stuck at its end ({:.1f} of {:.1f} s) for {:.0f} s with no popup or menu up: "
                 "finished by DS2Fix as a normal finish (vanilla hang, e.g. the Guardian scene)",
                 name, s.time, s.length, scriptfix::scenestuck::kStuckAfter);
    return true;
}

// The game's input state the prompt routine reads (input manager +0x38 active user, +0x3D pad mode; log only).
int ReadInputUser(int& user, bool& pad) {  // 1 read, 0 not made yet, -1 not readable
    __try {
        auto mgr = *reinterpret_cast<uint8_t**>(g_inputMgrSlot);
        if (!mgr) return 0;
        user = *reinterpret_cast<int*>(mgr + 0x38);
        pad = mgr[0x3D] != 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

std::string InputUser() {
    if (!g_inputMgrSlot) return "input manager not found";
    int user = -1;
    bool pad = false;
    int r = ReadInputUser(user, pad);
    if (r <= 0) return r == 0 ? "input manager not made yet" : "input manager not readable";
    return std::format("active user {}, {}", user,
                       pad ? "a controller (the prompt reads no keyboard)" : "keyboard / mouse");
}

// The story video player (kVideoPrompt), right after the game's prompt routine ran on its prompt state p (+0x60 of the
// player; time = the video's time). DS2Fix's keyboard / mouse there (cutscenelogic::VideoKeys): Space / a left click
// skip (confirmed set, as the game's confirm does), a fresh Enter on the prompt confirms it, any other fresh key and Esc
// show it; the game's own confirm counts only from a controller. Test modes: g_videoMode 1 / 2 leave it to the game;
// g_videoDry (probe) logs a skip instead of making it and takes the prompt down.
std::atomic<bool> g_videoDry{false};
std::atomic<bool> g_videoHide{false};  // probe: take the prompt down now

bool ReadFloatAt(uintptr_t at, float& out) {
    __try {
        out = *reinterpret_cast<float*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void ConfirmPrompt(uint8_t* p) {  // as the game's confirm writes it (shown off, confirmed on)
    __try {
        p[0] = 0;
        p[1] = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void OnVideoPrompt(safetyhook::Context& ctx) {
    auto p = reinterpret_cast<uint8_t*>(ctx.r13 + 0x60);
    float time = 0;
    PromptState st;
    if (!ReadFloatAt(ctx.rbx + 0x40, time) || !ReadPrompt(p, st)) return;
    double now = timing::Seconds();
    if (now - g_videoSeen > 1.0) {  // a new video
        ++g_videoSerial;
        g_videoShowLogged = g_videoUndoLogged = false;
        g_videoShownAt = 0;
        g_videoShown = g_videoConfirmed = false;
        g_pressedVk = 0;
        g_promptPress = false;
        g_promptKeyPress = false;
        int mode = g_videoMode.load();
        logger::Info("CutsceneSkip: story video playing (the game's own skip prompt){}; the game's input: {}, button "
                     "platform {}",
                     mode == 2   ? ": test: DS2Fix's keys off (the game's own)"
                     : mode == 1 ? ": test: DS2Fix's video keys off"
                                 : ": Space / a left click skip, other keys and Esc show the prompt, Enter confirms",
                     InputUser(), input::GameButtonPlatform());
    }
    g_videoSeen = now;
    g_videoTime = time;
    bool dry = g_videoDry.load();
    bool keys = g_videoMode.load() == 0 && cutscenelogic::VideoKeys(g_enabled, g_showPrompt, true, true);
    const char* reason = nullptr;
    bool gameConfirm = st.confirmed;  // the game's routine confirmed it just now (nothing else sets it)
    if (gameConfirm) {
        bool counts = !keys || cutscenelogic::GameConfirmCounts(input::PadUsedLast());
        if (!counts) {
            UndoConfirm(p);  // shown again, the next Enter confirms
            st.shown = true;
            st.confirmed = false;
            if (!g_videoUndoLogged) {
                g_videoUndoLogged = true;
                logger::Info("CutsceneSkip: story video: the game's skip prompt confirm from a key undone at {:.1f} s "
                             "(Enter confirms it; Space and a left click skip at once)",
                             time);
            }
        } else {
            reason = keys ? "the game's prompt, from a controller" : "the game's prompt";
        }
    }
    if (keys) {
        g_sceneUntilMs = static_cast<int64_t>(timing::Ms()) + 250;
        g_videoUntilMs = static_cast<int64_t>(timing::Ms()) + 250;
        // Up since: from the update it was first seen up after being down (DS2Fix's hide below, the game's own 5 s).
        if (!st.shown) g_videoShownAt = 0;
        else if (!g_videoShown || g_videoShownAt <= 0) g_videoShownAt = now;
        int vk = g_pressedVk.load();
        if (!reason && vk && time >= cutscenelogic::kMinKeyTime) {
            g_pressedVk = 0;
            reason = vk == VK_LBUTTON ? "click" : "Space";
        }
        bool keyPress = g_promptKeyPress.exchange(false);
        bool press = g_promptPress.exchange(false);
        if (!reason && keyPress && cutscenelogic::PromptConfirms(st.shown, now - g_videoShownAt, true))
            reason = "Enter on the skip prompt";
        if (!reason && press && cutscenelogic::PromptShows(st.shown, time, st.delay)) {
            bool ok = ShowPrompt(p, time);
            st.shown = true;
            if (!g_videoShowLogged) {
                g_videoShowLogged = true;
                logger::Info("CutsceneSkip: story video prompt shown by DS2Fix at {:.1f} s (a key press){}", time,
                             ok ? "" : ": write FAILED");
            }
        }
    }
    if (reason) {
        if (dry) {
            ClearPrompt(p);
            st.shown = st.confirmed = false;
            logger::Info("CutsceneSkip: test: story video WOULD BE SKIPPED at {:.1f} s ({}); kept playing", time, reason);
        } else {
            ConfirmPrompt(p);  // the player finishes the video next (the game's skip)
            st.shown = false;
            st.confirmed = true;
            GuardAfterSkip();
            logger::Info("CutsceneSkip: story video skipped at {:.1f} s ({})", time, reason);
        }
        ++g_videoSkips;
        g_videoLastSkip = reason;
    }
    if (g_videoHide.exchange(false) && !st.confirmed) {
        ClearPrompt(p);
        st.shown = false;
    }
    if (st.shown != g_videoShown || st.confirmed != g_videoConfirmed)
        logger::Info("CutsceneSkip: story video prompt {}{} at {:.1f} s (controller used last: {})",
                     st.shown ? "shown" : "hidden", st.confirmed ? ", confirmed" : "", time, input::PadUsedLast());
    g_videoShown = st.shown;
    g_videoConfirmed = st.confirmed;
}

bool __fastcall UpdateDetour(uint8_t* inst, float dt) {
    if (inst == g_simInst && !g_fastForward) {  // probe: held at its end as if stuck; the game's update isn't run
        auto s = Inspect(inst);
        if (s.director && StuckCheck(inst, s)) return false;
        if (timing::Seconds() - g_simSince < 20.0) return true;
        g_simInst = nullptr;  // not finished by DS2Fix: let it end as the game would have
        NoteSceneEnd();
        logger::Write("CutsceneSkip: probe: held scene let go after 20 s (normal end)");
        return false;
    }
    if (g_fastForward) return g_updateHook.call<bool>(inst, dt);  // not reached (the loop calls the original)
    if (inst == g_ffDone) {  // fast-forwarded at its manager's update entry this frame: it is over
        g_ffDone = nullptr;
        return false;
    }
    auto s = Inspect(inst);
    bool eligible = cutscenelogic::Eligible(s);
    if (inst == g_ffInst && eligible && ++g_ffWait > 2) {  // the manager's entry never got to it: skip it here
        const char* r = g_ffReason;
        g_ffInst = nullptr;
        logger::Info("CutsceneSkip: skip ({}) not reached at the cinematic manager's update; fast-forwarded in the "
                     "scene's own update instead",
                     r);
        return FastForward(inst, s, r);
    }
    uint8_t* prompt = nullptr;  // the game's skip prompt (a key press answered after the game's update, below)
    PromptState before;
    bool press = false;
    if (eligible) {
        if (inst != g_cur) {
            g_cur = inst;
            ++g_serial;
            strncpy_s(g_curName, NameOf(inst), _TRUNCATE);
            int key = g_key.load();
            g_keyWas = key && input::KeyDown(key);  // a key still held from gameplay doesn't count
            g_pressedVk = 0;
            g_pending = nullptr;
            g_promptPress = false;
            g_promptKeyPress = false;
            g_promptShownLogged = g_promptUndoLogged = false;
            g_promptShownAt = 0;
            PromptState left;
            if (ReadPrompt(PromptOf(inst), left) && (left.shown || left.confirmed)) {
                ClearPrompt(PromptOf(inst));
                logger::Info("CutsceneSkip: skip prompt state left from an earlier play of this scene cleared ({}{})",
                             left.shown ? "shown" : "", left.confirmed ? (left.shown ? ", confirmed" : "confirmed") : "");
            }
            float table = cutscenelogic::SkipFrom(g_curName);
            g_curSkipFrom = g_testLate.load() ? 0.0f : cutscenelogic::HoldUntil(DelaysNow(), table);
            g_curNoSkip = !cutscenelogic::SkipPossible(g_curSkipFrom, s.length);
            const char* name = g_curName[0] ? g_curName : "(unnamed)";
            if (!g_enabled)
                logger::Info("CutsceneSkip: scene {} started ({:.1f} s, no skip in the game)", name, s.length);
            else if (g_curNoSkip)
                logger::Info("CutsceneSkip: scene {} started ({:.1f} s, no skip in the game); NOT skippable (no skip "
                             "prompt): its script runs timed steps alongside it until {:.1f} s and the delays aren't run "
                             "on with a skip (game code not found)",
                             name, s.length, g_curSkipFrom - cutscenelogic::kTimedMargin);
            else if (g_curSkipFrom > 0)
                logger::Info("CutsceneSkip: scene {} started ({:.1f} s, no skip in the game); skippable from {:.1f} s, "
                             "no skip prompt until then (its script runs timed steps alongside it until then and the "
                             "delays aren't run on with a skip)",
                             name, s.length, g_curSkipFrom);
            else if (table > 0)
                logger::Info("CutsceneSkip: scene {} started ({:.1f} s, no skip in the game; skippable now): its script "
                             "runs timed steps alongside it until {:.1f} s, a skip runs them on with the scene",
                             name, s.length, table - cutscenelogic::kTimedMargin);
            else
                logger::Info("CutsceneSkip: scene {} started ({:.1f} s, no skip in the game; skippable now)", name, s.length);
        }
        g_curTime = s.time;
        g_curLength = s.length;
        g_curSeen = timing::Seconds();

        const char* reason = nullptr;
        if (!g_enabled) {  // switched off: a prompt still up from before goes (the game no longer runs it)
            PromptState st;
            if (ReadPrompt(PromptOf(inst), st) && (st.shown || st.confirmed)) ClearPrompt(PromptOf(inst));
            g_pending = nullptr;
            g_pressedVk = 0;
        }
        if (g_enabled && !g_curNoSkip) {
            g_sceneUntilMs = static_cast<int64_t>(timing::Ms()) + 250;
            int key = g_key.load();
            if (IsMouseVk(key)) {  // mouse buttons aren't filtered: polled
                bool down = input::KeyDown(key) && !input::Blocked() && !menu::IsOpen();
                if (down && !g_keyWas) g_pressedVk = key;
                g_keyWas = down;
            }
            // A press before the scene has run kMinKeyTime waits for it (it was kept from the game already).
            int vk = g_pressedVk.load();
            if (vk && cutscenelogic::KeyAllowed(s)) {
                g_pressedVk = 0;
                reason = vk == VK_LBUTTON ? "click" : vk == VK_RETURN ? "Enter" : "key";
            }
        }
        if (g_skipRequest) {
            g_skipRequest = false;
            reason = "test";
        }
        // The game's skip prompt from the keyboard (cutscenelogic::PromptConfirms): the prompt key confirms it once it
        // has been up a moment; any key shows it (after the game's update, below).
        prompt = PromptOf(inst);
        bool haveState = ReadPrompt(prompt, before);
        double nowS = timing::Seconds();
        if (haveState && !before.shown) g_promptShownAt = 0;
        else if (haveState && g_promptShownAt <= 0) g_promptShownAt = nowS;
        bool allowed = haveState && g_enabled && !g_curNoSkip && s.time >= g_curSkipFrom;
        press = g_promptPress.exchange(false) && allowed && g_showPrompt;
        bool keyPress = g_promptKeyPress.exchange(false) && allowed;
        if (keyPress && !reason && cutscenelogic::PromptConfirms(before.shown, nowS - g_promptShownAt, true)) {
            reason = "skip prompt";
            logger::Info("CutsceneSkip: skip prompt confirmed with Enter at {:.1f} s (up for {:.1f} s)", s.time,
                         nowS - g_promptShownAt);
        }
        if (inst == g_ffInst) reason = nullptr;  // already on its way
        if (reason && s.time < g_curSkipFrom) Hold(reason);
        else if (reason && !WalkHold()) {
            if (Skip(inst, s, reason)) return false;
        } else if (reason && !g_pending) g_pending = reason;
        if (g_pending && inst != g_ffInst && s.time >= g_curSkipFrom && !WalkHold()) {
            const char* r = g_pending;
            g_pending = nullptr;
            if (Skip(inst, s, r)) return false;
        }
    }
    // The prompt hidden: the game's own Skippable scenes are skipped by DS2Fix on a skip key, through the game's skip
    // path (the instance's skipped flag, as the prompt's confirm sets it; their scripts take onSkipped).
    if (s.director && s.main && !g_fastForward &&
        cutscenelogic::HandlesGameSkippable(g_enabled, g_showPrompt, s.skippable)) {
        if (inst != g_native) {
            g_native = inst;
            g_pressedVk = 0;
        }
        g_sceneUntilMs = static_cast<int64_t>(timing::Ms()) + 250;
        int vk = g_pressedVk.load();
        if (vk && s.time >= cutscenelogic::kMinKeyTime && !SkippedFlag(inst)) {
            g_pressedVk = 0;
            SkippedFlag(inst) = true;
            GuardAfterSkip();
            const char* name = NameOf(inst);
            logger::Info("CutsceneSkip: skipped {} at {:.1f} of {:.1f} s ({}) with the game's own skip (skip prompt "
                         "hidden)",
                         name[0] ? name : "scene", s.time, s.length,
                         vk == VK_LBUTTON ? "click" : vk == VK_RETURN ? "Enter" : "key");
        }
    }
    const bool skipGame = g_skipGame.load() && s.director && s.main && s.skippable && !g_fastForward;
    if (skipGame && s.time >= 0.1f && !SkippedFlag(inst)) {
        SkippedFlag(inst) = true;
        GuardAfterSkip();
        logger::Info("CutsceneSkip: skipped {} at {:.1f} of {:.1f} s with the game's own skip (boss rematch)",
                     NameOf(inst)[0] ? NameOf(inst) : "scene", s.time, s.length);
    }
    // The game's own Skippable scenes with the prompt on: keyboard presses its check misses show the prompt (below).
    bool gameScene = !skipGame && s.director && s.main && s.skippable && !g_fastForward && !Vanilla() && g_gameKeysOn.load() &&
                     cutscenelogic::GamePromptAllowed(g_enabled, g_showPrompt);
    if (gameScene) {
        if (inst != g_gameInst) {
            g_gameInst = inst;
            g_gamePromptPress = false;
            g_gameConfirmMs = 0;
            g_gameShownMs = 0;
            g_gameShowLogged = g_gameUndoLogged = false;
        }
        g_gameSceneUntilMs = static_cast<int64_t>(timing::Ms()) + 250;
    }
    bool running = g_updateHook.call<bool>(inst, dt);
    if (!running && s.director && s.main && g_simArm && !SkippedFlag(inst)) {  // probe: hold it at its end
        g_simArm = false;
        g_simInst = inst;
        g_simSince = timing::Seconds();
        logger::Info("CutsceneSkip: probe: scene {} held at its end as if stuck (its normal end is kept back)",
                     NameOf(inst)[0] ? NameOf(inst) : "(unnamed)");
        return true;
    }
    if (gameScene) {
        uint8_t* gp = PromptOf(inst);
        int64_t nowMs = static_cast<int64_t>(timing::Ms());
        const char* name = NameOf(inst)[0] ? NameOf(inst) : "scene";
        PromptState st;
        if (!running && SkippedFlag(inst) && s.time < s.length) {  // the game's prompt was confirmed this frame
            if (!cutscenelogic::GameSceneConfirmCounts(input::PadUsedLast(), g_gameConfirmMs.load() / 1000.0,
                                                       g_gameShownMs / 1000.0, nowMs / 1000.0)) {
                SkippedFlag(inst) = false;
                UndoConfirm(gp);
                if (!g_gameUndoLogged) {
                    g_gameUndoLogged = true;
                    logger::Info("CutsceneSkip: {}: the game's skip prompt confirm from a key that isn't a confirm "
                                 "undone at {:.1f} s (Enter, Space or a left click confirms it)",
                                 name, s.time);
                }
                return true;
            }
        } else if (running && ReadPrompt(gp, st)) {
            bool press = g_gamePromptPress.exchange(false);
            if (st.shown) {
                if (!g_gameShownMs) g_gameShownMs = nowMs;
            } else if (!st.confirmed) {
                g_gameShownMs = 0;
                if (press && cutscenelogic::PromptShows(false, s.time, st.delay)) {
                    bool ok = ShowPrompt(gp, s.time);
                    g_gameShownMs = nowMs;
                    if (!g_gameShowLogged) {
                        g_gameShowLogged = true;
                        logger::Info("CutsceneSkip: {}: skip prompt shown by DS2Fix at {:.1f} s (a key press the "
                                     "game's own check didn't take){}",
                                     name, s.time, ok ? "" : ": write FAILED");
                    }
                }
            }
        }
    }
    bool promptSkip = !running && eligible && g_enabled && SkippedFlag(inst) && s.time < s.length;
    if (!running && s.director && s.main && !promptSkip) NoteSceneEnd();
    if (running && s.director && s.main && !SkippedFlag(inst)) {
        auto after = Inspect(inst);  // the time this update reached
        if (after.director && StuckCheck(inst, after)) return false;
    }
    // The game's own prompt (switched on for these scenes in OnSkippableTest) was confirmed this frame. It takes any key
    // or button, even one still held from the press that showed it: from the keyboard or mouse only DS2Fix's confirm
    // above counts (Enter), so it is undone: confirmed cleared (or it would be taken again every frame) and the prompt
    // put back up (the game's confirm took it down), so it stays drawn for the next Enter.
    if (promptSkip && !cutscenelogic::GameConfirmCounts(input::PadUsedLast())) {
        SkippedFlag(inst) = false;
        UndoConfirm(PromptOf(inst));
        if (!g_promptUndoLogged) {
            g_promptUndoLogged = true;
            logger::Info("CutsceneSkip: the game's skip prompt confirm from a key or mouse button undone at {:.1f} s "
                         "(from the keyboard Enter confirms it; Space and a left click skip at once)",
                         s.time);
        }
        return true;
    }
    if (promptSkip) {
        if (inst != g_ffInst && s.time >= g_curSkipFrom && !WalkHold()) {
            if (!g_managerHook) return FastForward(inst, s, "skip prompt");
            SkippedFlag(inst) = false;  // keeps playing until its manager's next update fast-forwards it
            Skip(inst, s, "skip prompt");
            return true;
        }
        SkippedFlag(inst) = false;  // too early for this scene's script (or its walk): keep playing, skip after
        if (inst == g_ffInst) return true;
        if (s.time < g_curSkipFrom) Hold("skip prompt");
        else if (!g_pending) g_pending = "skip prompt";
        return true;
    }
    // A key press the game's own check didn't show the prompt for: DS2Fix shows it (the game draws it from its next
    // update and hides it after 5 s). It never confirms it: that takes a later Enter (above).
    PromptState after;
    if (press && running && inst != g_ffInst && !before.shown && ReadPrompt(prompt, after) &&
        cutscenelogic::PromptShows(after.shown, s.time, before.delay)) {
        bool ok = ShowPrompt(prompt, s.time);
        if (!g_promptShownLogged) {
            g_promptShownLogged = true;
            logger::Info("CutsceneSkip: skip prompt shown by DS2Fix at {:.1f} s (a key press the game's own check "
                         "didn't take){}",
                         s.time, ok ? "" : ": write FAILED");
        }
    }
    return running;
}

// Window thread, every raw keyboard event before the game sees it.
void OnKey(RAWKEYBOARD& k) {
    int vk = k.VKey;
    if (vk <= 0 || vk >= 0xFF || Vanilla()) return;
    bool up = (k.Flags & RI_KEY_BREAK) != 0;
    // Presses for the game's skip prompt (any other key, as in the game's own check): a key's first press only, not
    // its auto-repeat, and not a key still held from before the scene.
    bool fresh = false;
    if (up) g_keyHeld[vk] = false;
    else fresh = !g_keyHeld[vk].exchange(true);
    if (vk == VK_ESCAPE) {  // the game's own prompt block is passed over around an Esc (OnSkippableTest)
        if (up && g_escDown.exchange(false)) g_escUpMs = static_cast<int64_t>(timing::Ms());
        else if (!up) g_escDown = true;
    }
    if (g_swallowUp[vk].load()) {  // release (or auto-repeat) of a press the game never saw
        if (up) g_swallowUp[vk] = false;
        k.VKey = 0xFF;
        return;
    }
    if (!up && fresh && g_enabled && !input::Blocked()) {  // the game's own Skippable scenes: the key still reaches it
        int64_t now = static_cast<int64_t>(timing::Ms());
        if (now < g_gameSceneUntilMs.load()) {
            if (cutscenelogic::GameSceneKeyShows(vk)) g_gamePromptPress = true;
            if (cutscenelogic::GameSceneConfirmKey(vk)) g_gameConfirmMs = now;
        }
    }
    if (!up && g_enabled && !input::Blocked()) {
        int64_t now = static_cast<int64_t>(timing::Ms());
        bool scene = now < g_sceneUntilMs.load();
        // Esc never skips nor counts for the prompt: it reaches the game, which pauses. In a story video (played
        // during the level's load: no pause menu) it shows the prompt.
        bool video = now < g_videoUntilMs.load();
        bool atOnce = cutscenelogic::SkipsAtOnce(vk, g_showPrompt.load()) || (vk == g_key.load() && vk != VK_ESCAPE);
        if (scene && fresh && !atOnce && cutscenelogic::ShowsPromptIn(vk, video)) {
            g_promptPress = true;
            if (cutscenelogic::IsPromptKey(vk)) g_promptKeyPress = true;
        }
        if (scene && atOnce && (fresh || vk != VK_RETURN)) {
            g_swallowUp[vk] = true;
            k.VKey = 0xFF;
            g_pressedVk = vk;
            return;
        }
    }
    if (vk != VK_ESCAPE || !g_endGuardOn.load()) return;
    // An Esc that reached the game: its release (or a mashed press) after the scene it was pressed in is kept from it.
    double now = timing::Seconds();
    bool scene = g_sceneOn.load();
    bool pass, first;
    {
        std::lock_guard<std::mutex> lock(g_guardMutex);
        first = !g_escGuard.down;
        pass = up ? g_escGuard.Release(now, scene) : g_escGuard.Press(now, scene);
    }
    if (pass) return;
    k.VKey = 0xFF;
    if (up || first) {
        ++g_endKept;
        logger::Write(up ? "CutsceneSkip: Esc pressed in a scene, released after the scene ended: release kept from the "
                           "game (no pause menu)"
                         : "CutsceneSkip: Esc pressed again right after the scene it was pressed in: kept from the game");
    }
}

// Mouse filter (window thread, every raw mouse event before the game sees it): a left click skips like Space while a
// skippable scene plays; its press and release are kept from the game.
std::atomic<bool> g_clickUp{false};  // the release of a click kept from the game is kept too

void OnMouse(RAWMOUSE& m) {
    if (Vanilla()) return;
    USHORT f = m.usButtonFlags;
    bool down = (f & RI_MOUSE_LEFT_BUTTON_DOWN) != 0, up = (f & RI_MOUSE_LEFT_BUTTON_UP) != 0;
    if (up && !down && g_clickUp.exchange(false)) {
        m.usButtonFlags &= static_cast<USHORT>(~RI_MOUSE_LEFT_BUTTON_UP);
        return;
    }
    if (!down || !g_enabled || input::Blocked()) return;
    if (static_cast<int64_t>(timing::Ms()) < g_gameSceneUntilMs.load())
        g_gameConfirmMs = static_cast<int64_t>(timing::Ms());  // the game's own scenes: the click reaches the game
    if (static_cast<int64_t>(timing::Ms()) >= g_sceneUntilMs.load()) return;
    m.usButtonFlags &= static_cast<USHORT>(~(RI_MOUSE_LEFT_BUTTON_DOWN | (up ? RI_MOUSE_LEFT_BUTTON_UP : 0)));
    g_clickUp = !up;
    g_pressedVk = VK_LBUTTON;
}

// Pad filter (every XInputGetState the game makes): Start, as Esc above. A release kept from the game is reported as
// still held until it is settled.
void OnPad(DWORD user, WORD& buttons) {
    if (user >= 4 || !g_endGuardOn.load() || Vanilla()) return;
    bool held = (buttons & XINPUT_GAMEPAD_START) != 0;
    double now = timing::Seconds();
    bool scene = g_sceneOn.load();
    bool show, kept;
    {
        std::lock_guard<std::mutex> lock(g_guardMutex);
        auto& g = g_startGuard[user];
        bool owed = g.owed, swallowing = g.swallowing;
        show = g.Poll(held, now, scene);
        kept = (g.owed && !owed) || (g.swallowing && !swallowing);
    }
    if (show) buttons |= XINPUT_GAMEPAD_START;
    else buttons &= static_cast<WORD>(~XINPUT_GAMEPAD_START);
    if (kept) {
        ++g_endKept;
        logger::Info("CutsceneSkip: controller {} Start {} after the scene it was pressed in: kept from the game (no "
                     "pause menu)",
                     user, held ? "pressed again right" : "released");
    }
}

// Game thread, every frame: scene state for the Esc / Start guard, and owed releases given back at a safe moment.
void GuardTick() {
    double now = timing::Seconds();
    bool on = g_endGuardOn.load();
    if (!framelimiter::Paused()) {  // a pause menu over a scene keeps its state (the camera may not be read meanwhile)
        bool ended = static_cast<int64_t>(timing::Ms()) - g_sceneEndMs.load() < 250;
        g_sceneOn = !ended && (camera::ScriptedCameraActive() || introvideos::VideoPlaying());
    }
    bool scene = g_sceneOn.load();
    bool safe = scene || framelimiter::Loading() || !on;
    bool settleEsc = false, settleStart = false;
    {
        std::lock_guard<std::mutex> lock(g_guardMutex);
        g_escGuard.Scene(scene, now);
        g_escGuard.Physical(input::PhysicalKeyDown(VK_ESCAPE), now);
        bool active = input::IsGameActive();
        if (!active) g_escGuard.GameCleared();  // the game clears its keys when it loses focus
        settleEsc = g_escGuard.Settle(safe);
        for (auto& g : g_startGuard) {
            g.Scene(scene, now);
            if (!active) g.GameCleared();  // the pad reads idle to the game meanwhile (input.cpp)
            settleStart |= g.Settle(safe);
        }
    }
    if (settleStart) logger::Write("CutsceneSkip: controller Start reported up to the game again (scene or loading)");
    if (settleEsc) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        bool sent = input::Send(in);
        logger::Info("CutsceneSkip: Esc release given to the game now ({}): {}", on ? "scene or loading" : "guard off",
                     sent ? "sent" : "not sent (game not active; it clears its keys itself)");
    }
}

// ---- control back after a skip: game calls (SEH; no C++ objects inside)

void* PlayerNow() {
    if (!g_getPlayer) return nullptr;
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The character's current move state name into out ("" if none, "?" if unreadable).
void MoveStateName(void* chr, char* out, size_t cap) {
    out[0] = 0;
    const Name* n = nullptr;
    __try {
        char* sm = *reinterpret_cast<char**>(static_cast<char*>(chr) + kCharMoveStates);
        char* st = sm ? *reinterpret_cast<char**>(sm + 0x10) : nullptr;
        n = st ? reinterpret_cast<const Name*>(st + 0x18) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = nullptr;
        out[0] = '?';
        out[1] = 0;
    }
    if (n) CopyName(n, out, cap);
}

// The player has control (Game.setEnableCharacterControl); true when it can't be read (nothing is done then).
bool ControlOn() {
    if (!g_gameObject) return true;
    __try {
        auto game = static_cast<const uint8_t*>(*g_gameObject);
        return !game || game[kGameControl] != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

bool SetMoveState(void* chr, const char* state) {
    if (!g_stateByName || !g_nameCtor || !g_nameDtor) return false;
    __try {
        Name n = 0;
        g_nameCtor(&n, state, false);
        bool ok = g_stateByName(chr, &n, false);
        g_nameDtor(&n);
        return ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetControl() {
    if (!g_setControl) return false;
    __try {
        g_setControl(nullptr, true);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Game thread, every frame: the watch after a skip (cutscenelogic::AfterSkip).
void ControlBackTick() {
    if (!g_after.active) return;
    if (framelimiter::Loading()) {
        g_after.active = false;
        g_afterWatching = false;
        return;
    }
    if (framelimiter::Paused()) return;  // a pause menu over gameplay: nothing to do meanwhile
    double now = timing::Seconds();
    // Another scene takes Death over: a new one of these (g_cur), a video, or any scene once the skipped one's camera
    // is surely gone (it goes back at once; 0.5 s of margin).
    bool scene = g_cur != nullptr || introvideos::VideoPlaying() ||
                 (now - g_afterStop > 0.5 && camera::ScriptedCameraActive());
    void* chr = scene ? nullptr : PlayerNow();
    char state[96] = "";
    if (chr) MoveStateName(chr, state, sizeof state);
    bool held = chr && cutscenelogic::IsHeldState(state);
    bool control = ControlOn();
    g_afterHeld = held;
    auto act = g_after.Tick(now, scene || !chr, held, control);
    if (act == cutscenelogic::AfterSkip::ResetMove) {
        bool ok = SetMoveState(chr, cutscenelogic::kFreeState);
        char after[96] = "";
        MoveStateName(chr, after, sizeof after);
        ++g_afterResets;
        logger::Info("CutsceneSkip: control given back after the skip of {}: Death's scripted move state '{}' ended "
                     "{:.1f} s after the skip, {:.1f} s before the scene would have ended -> '{}' ({}; now '{}')",
                     g_afterScene, state, now - g_afterStop,
                     std::max(0.0, g_after.until - cutscenelogic::kAfterSkipGrace - now), cutscenelogic::kFreeState,
                     ok ? "set" : "call FAILED", after);
    } else if (act == cutscenelogic::AfterSkip::GiveControl) {
        bool ok = SetControl();
        ++g_afterControl;
        logger::Info("CutsceneSkip: control given back after the skip of {}: control was switched off after the skip "
                     "and still off when the scene would have ended -> switched on ({}; now {})",
                     g_afterScene, ok ? "done" : "call FAILED", ControlOn() ? "on" : "off");
    }
    if (!g_after.active) g_afterWatching = false;
}

// Game thread, every frame.
void OnTick() {
    if (framelimiter::Loading()) {  // a level load: its modules and scenes are gone
        g_walk = {};
        g_ffInst = g_ffDone = nullptr;
    }
    GuardTick();
    ControlBackTick();
}

void __fastcall StopDetour(uint8_t* inst) {
    g_stopHook.call(inst);
    for (auto& p : g_pendingClear) {
        if (p != inst) continue;
        p = nullptr;
        SkippedFlag(inst) = false;  // the listener (next, in the manager) tells the script a normal finish
        g_lastStop = timing::Seconds();
        const char* name = NameOf(inst);
        logger::Info("CutsceneSkip: {} stopped (camera back at once); its script is told the scene finished normally",
                     name[0] ? name : "scene");
        if (inst == g_rescued) {  // a stuck scene finished at its end: nothing of it is left to run
            g_rescued = nullptr;
            g_rescueStop = g_lastStop;
        } else {  // until the scene's natural end nothing of its script may hold Death
            g_after.Start(g_lastStop, g_ffLength, g_ffTime);
            g_afterStop = g_lastStop;
            strncpy_s(g_afterScene, name[0] ? name : "scene", _TRUNCATE);
            g_afterWatching = true;
        }
        Notify({Event::Stopped, name, "", 0, 0, 0, 0, 0, true, false});
    }
    if (inst == g_cur) g_cur = nullptr;
    if (inst == g_native) g_native = nullptr;
    if (inst == g_ffInst) g_ffInst = nullptr;
    if (inst == g_ffDone) g_ffDone = nullptr;
    if (inst == g_simInst) g_simInst = nullptr;
    if (inst == g_stuck.inst) g_stuck = {};
    for (auto& n : g_names)
        if (n.inst == inst) n.inst = nullptr;
}

// Director's Skippable test: rax = director desc. Enters the game's skip-prompt block for eligible scenes.
void OnSkippableTest(safetyhook::Context& ctx) {
    if (g_fastForward || Vanilla()) return;
    if (!cutscenelogic::GamePromptAllowed(g_enabled, g_showPrompt)) {
        // Skip in-game scenes off, or the prompt hidden: no prompt in any in-game scene, the game's Skippable ones
        // included (their block is jumped over as for a scene without the flag; with skipping on, DS2Fix skips them
        // on a key itself, in UpdateDetour). The pre-rendered videos are Skippable scenes too and follow the same.
        if (g_skippablePast && DescSkippable(reinterpret_cast<uint8_t*>(ctx.rax))) ctx.rip = g_skippablePast;
        return;
    }
    // Esc pauses, never shows or confirms the prompt: while Esc is down and a moment after its release the prompt
    // block is passed over (its key check reads the keyboard device, which has Esc), as with the prompt hidden.
    int64_t upMs = g_escUpMs.load();
    bool escDown = g_escDown.load() && input::PhysicalKeyDown(VK_ESCAPE);  // a release lost to a focus change
    double sinceUp = upMs ? (static_cast<int64_t>(timing::Ms()) - upMs) / 1000.0 : -1.0;
    if (cutscenelogic::PromptKeptFromEsc(escDown, sinceUp)) {
        if (g_skippablePast && DescSkippable(reinterpret_cast<uint8_t*>(ctx.rax))) ctx.rip = g_skippablePast;
        return;  // DS2Fix's scenes: not sent into the block this frame
    }
    // No prompt while a confirmed skip couldn't run (a scene held for its script's timed steps; only without the
    // delays run on with a skip).
    if (reinterpret_cast<void*>(ctx.rdi) == g_cur && !cutscenelogic::PromptNow(g_curNoSkip, g_curTime, g_curSkipFrom))
        return;
    if (DescEligible(reinterpret_cast<uint8_t*>(ctx.rax))) ctx.rip = g_skippableTo;
}

// The image file the picture is looked up for: the game's image loader holds it a few frames up the stack as a Scaleform
// String ("ui_hud/!button_cancel-nopack.dds"), reached through a stack slot that points at a String whose first field is
// its data pointer (the text at +12; seen at [rsp+0x1E8] of this hook in game 2026-12-07). The first kImageSlots slots
// are searched; memory off this thread's stack is read only from committed, readable pages (VirtualQuery: no guard
// page touched), and the text must end in "-nopack.dds".
constexpr int kImageSlots = 0x100;
bool PageReadable(uintptr_t p) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
    if (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    return (mi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                          PAGE_EXECUTE_WRITECOPY)) != 0;
}

bool ImageFileAt(uintptr_t text, char* out, size_t cap) {
    if (text < 0x10000 || text > 0x7FFFFFFFFFFF || !PageReadable(text)) return false;
    __try {
        const char* c = reinterpret_cast<const char*>(text);
        size_t n = 0;
        for (; n + 1 < cap && c[n]; ++n)
            if (c[n] < 0x20 || c[n] > 0x7E) return false;
        if (c[n] || n < 12 || _stricmp(c + n - 11, "-nopack.dds") != 0) return false;
        std::memcpy(out, c, n);
        out[n] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FindImageFile(uintptr_t rsp, char* out, size_t cap) {
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    for (int i = 0; i < kImageSlots; ++i) {
        uintptr_t at = rsp + i * 8;
        if (at + 8 > high) return false;
        uintptr_t v = *reinterpret_cast<const uintptr_t*>(at);
        if (v < 0x10000 || v > 0x7FFFFFFFFFFF || (v & 7)) continue;
        if (!(v >= rsp && v + 8 <= high) && !PageReadable(v)) continue;  // on this thread's stack, or a readable page
        uintptr_t d = 0;
        __try {
            d = *reinterpret_cast<const uintptr_t*>(v);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            continue;
        }
        if (ImageFileAt((d & ~uintptr_t(3)) + 12, out, cap)) return true;
    }
    return false;
}

}  // namespace
bool ImageFileOnStack(uintptr_t rsp, char* out, size_t cap) { return FindImageFile(rsp, out, cap); }
namespace {

// UITextureReplacementItem's texture on PC (kUiCancelPicture): rdx = the texture name the UI_CANCEL picture is looked
// up by ("button_ui_cancel_64", the Esc key), rdi = the item. For the HUD movies' cancel image (the skip prompt's) the
// left-click picture's name instead (cutscenelogic::PromptShowsClick).
void OnCancelPicture(safetyhook::Context& ctx) {
    char file[128] = "";
    bool found = FindImageFile(ctx.rsp, file, sizeof file);
    bool click = cutscenelogic::PromptShowsClick(true, found ? file : nullptr);
    if (click) ctx.rdx = reinterpret_cast<uintptr_t>(cutscenelogic::kClickTexture);
    if (g_clickPictures.fetch_add(1) < 6)  // the first few: the title, menus and the HUD's
        logger::Info("CutsceneSkip: UI_CANCEL picture for {}: {}", found ? file : "(image file not found)",
                     click ? "the left click (skip prompt)" : "the game's (Esc)");
}

// Trigger about to fire (rdi = track desc), only acted on during a fast-forward.
void OnTrigger(safetyhook::Context& ctx) {
    if (!g_fastForward) return;
    void* track = reinterpret_cast<void*>(ctx.rdi);
    for (uint64_t h : kMutedHash)
        if (IsA(track, h)) {
            ++g_muted;
            ctx.rip = g_triggerSkipTo;
            return;
        }
    ++g_fired;
}

// CinematicComponent::play returned the instance (rax); rdi = component.
void OnPlayed(safetyhook::Context& ctx) {
    if (!ctx.rax) return;
    Named& n = g_names[g_nextName];
    g_nextName = (g_nextName + 1) % 8;
    n.inst = reinterpret_cast<void*>(ctx.rax);
    OwnerName(reinterpret_cast<void*>(ctx.rdi), n.name, sizeof n.name);
}

// CinematicModule told the scene ended (rcx = module, r8b = skipped). Logged for a few seconds after a skip.
void OnModuleDone(safetyhook::Context& ctx) {
    if (timing::Seconds() - g_lastStop > 5.0) return;
    char name[96];
    CopyName(reinterpret_cast<const Name*>(ctx.rcx + kModuleName), name, sizeof name);
    bool skipped = (ctx.r8 & 0xFF) != 0;
    if (!skipped && timing::Seconds() - g_rescueStop < 1.0) ++g_stuckTold;
    logger::Info("CutsceneSkip: CinematicModule {} got {} -> {}", name[0] ? name : "?",
                 skipped ? "skipped" : "a normal finish", skipped ? "onSkipped (output 3)" : "onCinematicComplete (output 1)");
    Notify({Event::ModuleDone, name, "", 0, 0, 0, 0, 0, true, skipped});
}

// ---- rides (a Bird flying the player along a path; kBirdFlightUpdate)

constexpr int kFlightBird = 0x18;    // the Bird actor
constexpr int kFlightCurve = 0xD8;   // BezierCurve being flown
constexpr int kFlightLength = 0xE0;  // its length
constexpr int kFlightDist = 0xE4;    // distance flown along it
constexpr int kBirdRiderSlot = 0x338;
using GetRider_t = void*(__fastcall*)(void*);

SafetyHookInline g_flightHook;
std::atomic<bool> g_rideSkip{false};  // until confirmed in game: on with the probe (DS2Fix_ridetest) only
bool g_rideRequest = false;
Ride g_ride;  // game thread
const ridelist::Ride* g_rideDef = nullptr;
void* g_rideState = nullptr;

bool ReadFlight(uint8_t* st, float& length, float& dist, bool& rider) {
    __try {
        if (!*reinterpret_cast<void**>(st + kFlightCurve)) return false;
        length = *reinterpret_cast<float*>(st + kFlightLength);
        dist = *reinterpret_cast<float*>(st + kFlightDist);
        void* bird = *reinterpret_cast<void**>(st + kFlightBird);
        rider = bird && reinterpret_cast<GetRider_t>((*reinterpret_cast<void***>(bird))[kBirdRiderSlot / 8])(bird);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteDist(uint8_t* st, float dist) {
    __try {
        *reinterpret_cast<float*>(st + kFlightDist) = dist;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall FlightDetour(uint8_t* st, float dt) {
    float length = 0, dist = 0;
    bool rider = false;
    const ridelist::Ride* r = ReadFlight(st, length, dist, rider) ? cutscenelogic::FindRide(length) : nullptr;
    if (r) {
        if (st != g_rideState || r != g_rideDef) {
            g_rideState = st;
            g_rideDef = r;
            ++g_ride.serial;
            g_ride.skipped = false;
            g_pressedVk = 0;
            g_rideRequest = false;
            logger::Info("CutsceneSkip: ride {} started ({:.0f} units, at {:.0f}); {}", r->path, length, dist,
                         g_rideSkip ? "Space / a click jumps it to " + std::to_string(static_cast<int>(r->skipTo)) +
                                          ", before " + r->trigger
                                    : std::string("skip off (test flag DS2Fix_ridetest only)"));
        }
        g_ride.name = r->path;
        g_ride.dist = dist;
        g_ride.length = length;
        g_ride.skipTo = r->skipTo;
        g_ride.rider = rider;
        g_ride.seen = timing::Seconds();
        const char* reason = nullptr;
        if (g_enabled && g_rideSkip && cutscenelogic::RideSkippable(*r, dist, rider)) {
            // Space / a click are the skip's while the ride can be skipped (OnKey / OnMouse keep them from the game).
            g_sceneUntilMs = static_cast<int64_t>(timing::Ms()) + 250;
            if (int vk = g_pressedVk.exchange(0)) reason = vk == VK_LBUTTON ? "click" : "key";
            if (g_rideRequest) reason = "test";
        }
        g_rideRequest = false;
        if (reason) {
            // Forward along its own path: every trigger from skipTo on (region name, the script's dismount trigger)
            // is still flown through, so the level script ends the ride as usual.
            if (!WriteDist(st, r->skipTo)) reason = nullptr;
        }
        if (reason) {
            g_sceneUntilMs = 0;
            g_ride.skipped = true;
            g_ride.skippedFrom = dist;
            logger::Info("CutsceneSkip: ride {} skipped ({}) at {:.0f} of {:.0f}: jumped to {:.0f}, just before {}; the "
                         "rest (its dismount trigger) is flown as usual",
                         r->path, reason, dist, length, r->skipTo, r->trigger);
        }
    }
    g_flightHook.call(st, dt);
}

void LoadSettings() {
    // [CutsceneSkip] Enabled (Mod Settings: General > Intros and scenes > Skip in-game scenes), on by default. Off: no skip
    // prompt in any in-game scene (the game's own Skippable ones too: OnSkippableTest jumps past its prompt block),
    // Space / Enter / a left click never skip one, no ride skip;
    // the pre-rendered videos included. Read live.
    bool on = config::GetBool(L"CutsceneSkip", L"Enabled", true);
    if (g_enabled.exchange(on) != on) logger::Info("CutsceneSkip: skip in-game scenes {}", on ? "on" : "off");
    // [CutsceneSkip] ShowPrompt: off hides the Skip prompt in every in-game scene (DS2Fix's and the game's own) while
    // skipping still works: Space / a left click and Enter skip at once (cutscenelogic::SkipsAtOnce); the game's
    // own Skippable scenes are then skipped by DS2Fix through the game's skip path (HandlesGameSkippable).
    bool show = config::GetBool(L"CutsceneSkip", L"ShowPrompt", true);
    if (g_showPrompt.exchange(show) != show) logger::Info("CutsceneSkip: skip prompt {}", show ? "shown" : "hidden");
    g_key = VK_SPACE;
}

// The script's delays run on with a skip: DelayModule's timer type and callback, the timer list's layout (its tick) and
// the CinematicManager update hook. Anything missing: a skip waits for the table's time instead (cutscenetimed.h).
void InstallDelays() {
    uintptr_t input = memory::Resolve(patches::kDelayInput), tick = memory::Resolve(patches::kTimerTick);
    uintptr_t mgr = memory::Resolve(patches::kCineManagerUpdate);
    uintptr_t make = 0;
    if (input && *reinterpret_cast<const uint8_t*>(input + patches::kDelayMakeTimerCall) == 0xE8)
        make = memory::RelTarget(input + patches::kDelayMakeTimerCall, 1, 5);
    auto lea = [](uintptr_t at) -> uintptr_t {  // lea rcx, [rip+X]
        auto b = reinterpret_cast<const uint8_t*>(at);
        return b[0] == 0x48 && b[1] == 0x8D && b[2] == 0x0D ? memory::RelTarget(at, 3, 7) : 0;
    };
    if (make) {
        g_timerVt = reinterpret_cast<const void*>(lea(make + patches::kTimerVtableLea));
        g_delayFire = reinterpret_cast<DelayFire_t>(lea(make + patches::kTimerCallbackLea));
    }
    if (mgr && g_timerVt && g_delayFire && tick && g_getPlayer)
        hooks::Inline(g_managerHook, reinterpret_cast<void*>(mgr), reinterpret_cast<void*>(&ManagerUpdateDetour));
    g_delaysOn = static_cast<bool>(g_managerHook);
    if (g_delaysOn)
        logger::Write("CutsceneSkip: a skip runs the script's delays on with the scene (skippable at once)");
    else
        logger::Info("CutsceneSkip: script delays NOT run on with a skip (delay {}, timer type {}, callback {}, tick {}, "
                     "manager {}, player {}): scenes with timed script steps wait for them",
                     input != 0, g_timerVt != nullptr, g_delayFire != nullptr, tick != 0, mgr != 0, g_getPlayer != nullptr);
}

template <class Fn>
bool Mid(SafetyHookMid& hook, const PatchSpec& spec, Fn fn, uintptr_t* skipTo = nullptr) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) return false;
    if (skipTo) *skipTo = at + spec.skipOffset;
    hook = safetyhook::create_mid(reinterpret_cast<void*>(at), fn);
    if (!hook) logger::Info("CutsceneSkip: failed to hook {} at {:#x}", spec.name, at);
    return static_cast<bool>(hook);
}
}  // namespace

Current Now() {
    Current c;
    c.active = g_cur && timing::Seconds() - g_curSeen < 0.5;
    c.name = g_curName;
    c.time = g_curTime;
    c.length = g_curLength;
    c.skipFrom = g_curSkipFrom;
    c.noSkip = g_curNoSkip;
    c.serial = g_serial;
    return c;
}

std::string MoveState(void* chr) {
    char state[96] = "";
    if (chr) MoveStateName(chr, state, sizeof state);
    return state;
}
bool FreeCharacter(void* chr, const char* state) { return chr && SetMoveState(chr, state ? state : cutscenelogic::kFreeState); }
bool PlayAnimation(void* chr, const char* name) {
    if (!chr || !g_playAnimation || !g_nameCtor || !g_nameDtor) return false;
    __try {
        Name n = 0;
        g_nameCtor(&n, name, false);
        const bool ok = g_playAnimation(chr, &n);
        g_nameDtor(&n);
        return ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool GiveControl() { return SetControl(); }
void RequestSkip() { g_skipRequest = true; }
void SkipGameScenes(bool on) { g_skipGame = on; }

bool GameKeys() { return g_gameKeysOn.load(); }
void SetGameKeys(bool on) {
    if (g_gameKeysOn.exchange(on) != on)
        logger::Info("CutsceneSkip: test: keyboard shows the story scene prompt {}", on ? "on" : "off");
}
bool EndGuard() { return g_endGuardOn.load(); }

void SetTestStuckScene(bool on) { g_testStuckOn = on; }
void SetEndGuard(bool on) {
    if (g_endGuardOn.exchange(on) != on)
        logger::Info("CutsceneSkip: Esc / Start after a scene guard {} (F2 Dev > Testing)", on ? "on" : "off");
}

unsigned EndGuardKept() { return g_endKept.load(); }

unsigned ClickPictures() { return g_clickPictures.load(); }

void SetVideoTestMode(int mode) {
    if (g_videoMode.exchange(mode) != mode)
        logger::Info("CutsceneSkip: test: story video keys {}", mode == 0 ? "DS2Fix's" : mode == 1 ? "as before (off)"
                                                                                     : "the game's own (DS2Fix's scene input off)");
}
int VideoTestMode() { return g_videoMode.load(); }

void SetVideoDryRun(bool on) { g_videoDry = on; }
void HideVideoPrompt() { g_videoHide = true; }

Video VideoNow() {
    Video v;
    v.active = g_videoSerial && timing::Seconds() - g_videoSeen < 0.5;
    v.time = g_videoTime;
    v.shown = g_videoShown;
    v.confirmed = g_videoConfirmed;
    v.serial = g_videoSerial;
    v.skips = g_videoSkips;
    v.lastSkip = g_videoLastSkip;
    return v;
}



void SetTestLateSkip(bool on) {
    g_testLate = on;
    logger::Info("CutsceneSkip: test: skips {}", on ? "without the delay run or hold (late script steps left)" : "as shipped");
}


AfterSkipInfo AfterSkipNow() {
    AfterSkipInfo a;
    a.watching = g_afterWatching.load();
    a.held = g_afterHeld.load();
    a.resets = g_afterResets.load();
    a.controlGiven = g_afterControl.load();
    return a;
}

Ride RideNow() {
    Ride r = g_ride;
    r.active = g_rideDef && timing::Seconds() - g_ride.seen < 0.5;
    return r;
}

void RequestRideSkip() { g_rideRequest = true; }

void EnableRideSkip(bool on) { g_rideSkip = on; }


StuckInfo StuckNow() {
    StuckInfo i;
    i.finished = g_stuckFinished.load();
    i.told = g_stuckTold.load();
    i.name = g_stuckName;
    i.holding = g_simInst != nullptr;
    return i;
}

void HoldNextSceneAtEnd() { g_simArm = true; }

void SetListener(void (*fn)(const Event&)) { g_listener = fn; }

void SetWalkSceneDoneListener(void (*fn)(const char* scene)) { g_walkDone = fn; }

void Reload() { LoadSettings(); }

void Install() {
    // Always hooked (pass-through while Enabled = 0) so the menu switch works without a restart.
    LoadSettings();
    g_isAName = reinterpret_cast<IsAName_t>(memory::Resolve(patches::kClassIsAName));
    if (uintptr_t site = memory::Resolve(patches::kItemListEntry)) {
        uintptr_t call = site + patches::kItemListEntryCStrCall;
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) g_nameStr = reinterpret_cast<NameStr_t>(memory::RelTarget(call, 1, 5));
    }
    uintptr_t upd = memory::Resolve(patches::kCineUpdate), stop = memory::Resolve(patches::kCineStop);
    if (!g_isAName || !upd || !stop) {
        logger::Info("CutsceneSkip: NOT installed (class check {}, update {}, stop {})", g_isAName != nullptr, upd != 0,
                     stop != 0);
        buildcheck::MarkOff(buildcheck::Feature::CutsceneSkip);
        return;
    }
    // Mid hooks first: the update / stop detours rely on the trigger muting and the prompt.
    bool trig = Mid(g_triggerHook, patches::kCineTrigger, OnTrigger, &g_triggerSkipTo);
    bool prompt = Mid(g_skippableHook, patches::kCineSkippable, OnSkippableTest, &g_skippableTo);
    if (prompt) {  // the hook's `test r8b, 1; je past` (kCineSkippableJe): where a scene without the flag goes
        uintptr_t je = g_skippableTo - patches::kCineSkippable.skipOffset + patches::kCineSkippableJe;
        if (*reinterpret_cast<const uint8_t*>(je) == 0x74)
            g_skippablePast = je + 2 + *reinterpret_cast<const int8_t*>(je + 1);
        // The prompt routine's call (7 bytes in) and, in it, its load of the input manager (`mov rsi, [rip+X]`), for
        // the log line of a story video (which device the game's prompt reads).
        uintptr_t call = g_skippableTo + 7;
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) {
            uintptr_t at = memory::RelTarget(call, 1, 5) + 0xDA;
            auto b = reinterpret_cast<const uint8_t*>(at);
            if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x35) g_inputMgrSlot = memory::RelTarget(at, 3, 7);
        }
    }
    if (!trig) {
        logger::Write("CutsceneSkip: NOT installed (trigger hook missing)");
        buildcheck::MarkOff(buildcheck::Feature::CutsceneSkip);
        return;
    }
    Mid(g_playedHook, patches::kCinePlayed, OnPlayed);
    if (!Mid(g_videoHook, patches::kVideoPrompt, OnVideoPrompt))
        logger::Write("CutsceneSkip: story video keys NOT installed (the video player's prompt not found)");
    if (!Mid(g_pictureHook, patches::kUiCancelPicture, OnCancelPicture))
        logger::Write("CutsceneSkip: UI picture hook missing; the skip prompt keeps the game's key picture");
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
    input::AddMouseFilter(&OnMouse);
    framelimiter::AddTickListener(&OnTick);
    Mid(g_moduleHook, patches::kCineModuleDone, OnModuleDone);
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(site + 0xB9));
    }
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_find = reinterpret_cast<FindObject_t>(memory::Resolve(patches::kFindObjectByName));
    for (size_t i = 0; i < std::size(cutscenetimed::kWalks); ++i)
        g_walkHash[i] = gearlist::NameHash(cutscenetimed::kWalks[i].scene);
    g_stateByName = reinterpret_cast<StateByName_t>(memory::Resolve(patches::kCharStateByName));
    g_playAnimation = reinterpret_cast<bool(__fastcall*)(void*, const Name*)>(memory::Resolve(patches::kPlayAnimationByName));
    if (uintptr_t ctl = memory::Resolve(patches::kSetCharacterControl)) {
        g_setControl = reinterpret_cast<SetControl_t>(ctl);
        g_gameObject = reinterpret_cast<void**>(memory::RelTarget(ctl + 6, 3, 7));  // mov rax, [rip+X]
    }
    if (!g_stateByName || !g_setControl || !g_nameCtor || !g_getPlayer)
        logger::Info("CutsceneSkip: control back after a skip incomplete (stateByName {}, setControl {}, name {}, "
                     "player {})",
                     g_stateByName != nullptr, g_setControl != nullptr, g_nameCtor != nullptr, g_getPlayer != nullptr);
    if (!Mid(g_fireHook, patches::kModuleFireOutput, OnFireOutput))
        logger::Write("CutsceneSkip: module output hook missing; scenes whose finish cancels a walk won't be skipped");
    hooks::Inline(g_updateHook, reinterpret_cast<void*>(upd), reinterpret_cast<void*>(&UpdateDetour));
    hooks::Inline(g_stopHook, reinterpret_cast<void*>(stop), reinterpret_cast<void*>(&StopDetour));
    if (!g_updateHook || !g_stopHook) {
        logger::Info("CutsceneSkip: failed to hook the cinematic update {:#x} / stop {:#x}", upd, stop);
        g_updateHook = {};
        g_stopHook = {};
        return;
    }
    InstallDelays();
    if (uintptr_t fly = memory::Resolve(patches::kBirdFlightUpdate)) {
        hooks::Inline(g_flightHook, reinterpret_cast<void*>(fly), reinterpret_cast<void*>(&FlightDetour));
        if (!g_flightHook) logger::Info("CutsceneSkip: failed to hook the ride update {:#x} (no ride skip)", fly);
    }
    logger::Info("CutsceneSkip: installed ({}, key {:#x}{})", g_enabled ? "on" : "off", g_key.load(),
                 prompt ? ", game's skip prompt" : ", no skip prompt (hook missing)");
}

void MoveStateNameOf(void* character, char* out, size_t cap) {
    if (!cap) return;
    out[0] = 0;
    if (character) MoveStateName(character, out, cap);
}
}  // namespace fixes::cutsceneskip
