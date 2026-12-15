#pragma once
// Skip in-game scenes (src/fixes/cutsceneskip.cpp): which scenes may be skipped and how a skip fast-forwards them.
// Pure, unit tested (tests/test_cutsceneskip.cpp) without a game.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string_view>

#include "cutscenetimed.h"
#include "ridelist.h"

namespace cutscenelogic {

// What the skip reads from a playing sequence (CinematicInstance and its DSCinematicDirector desc).
struct Scene {
    bool director = false;   // the sequence has a director group (every scripted scene has one)
    bool main = false;       // MainCinematic: the scene takes the camera (the others animate props in the background)
    bool skippable = false;  // the game's own Skippable flag: those keep the game's own skip
    float length = 0;        // director Length, seconds
    float time = 0;          // current scene time, seconds
};

// Scenes the game gives no skip for: main scenes without the Skippable flag. Pre-rendered videos and the big story
// cutscenes are flagged Skippable in worlds.bin and keep the game's own skip unchanged.
inline bool Eligible(const Scene& s) { return s.director && s.main && !s.skippable; }

// The skip key works once the scene has run this long, so a key still held or pressed from gameplay (a jump into the
// trigger) doesn't skip the scene by accident. The game's own prompt waits 2 s.
constexpr float kMinKeyTime = 1.0f;
inline bool KeyAllowed(const Scene& s) { return Eligible(s) && s.time >= kMinKeyTime; }

// Scenes whose level script runs timed steps alongside them (cutscenetimed.h): they may only be skipped once the last
// of those steps has run, or the script gets "finished" first and its follow-up acts on things that don't exist yet
// (Z2_MD3_Rm04_Combat_Cine). A skip asked for earlier waits until then. 0 = no such steps known.
constexpr float kTimedMargin = 0.3f;
inline bool SameName(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
inline float SkipFrom(std::string_view scene) {
    for (auto& e : cutscenetimed::kScenes)
        if (SameName(e.name, scene)) return e.lastStep + kTimedMargin;
    return 0.0f;
}
// Not worth offering a skip when it could only come in the last second.
inline bool SkipPossible(float skipFrom, float length) { return skipFrom <= 0 || skipFrom < length - 1.0f; }

// The script's world-time delays (DelayModule timers) run on with a skip's fast-forward (see Delay below), so the
// steps of the table above happen inside the skip, in order with the scene's own events: a skip runs at once. Only
// when that isn't available (its game code wasn't found) does a skip wait for the table's time.
inline float HoldUntil(bool delaysRunOn, float tableSkipFrom) { return delaysRunOn ? 0.0f : tableSkipFrom; }
// The game's skip prompt is shown only when a confirmed skip would run at once (not for a scene that can't be
// skipped, nor before a held scene's time).
inline bool PromptNow(bool noSkip, float time, float skipFrom) { return !noSkip && time >= skipFrom; }

// The game's skip prompt keeps its state in the playing DSCinematic (+0x30: shown, confirmed; prompt delay 2 s, shown
// at, shown for 5 s). Its own key check (0x14030AF0C) missed keyboard presses for the show in a test session (Enter at
// 2.4 s showed nothing), while its confirm takes any key or button still held, so once DS2Fix showed the prompt the
// same 0.1 s press confirmed it a frame later. DS2Fix therefore decides both for the keyboard:
//   - show: any fresh key press but Esc (not its auto-repeat, not a key held from before the scene) once the prompt
//     delay has passed and the prompt isn't up;
//   - confirm: a fresh press of the prompt key (Enter) with the prompt up for kPromptMinShown already, so the press
//     that showed it never confirms it and movement keys never skip;
//   - the game's own confirm counts only when a controller was used last (its pad flow is the game's own); from the
//     keyboard or mouse it is undone. Space and a left click skip at once anyway.
constexpr double kPromptMinShown = 0.3;
constexpr int kSpace = 0x20, kEsc = 0x1B, kEnter = 0x0D;
inline bool IsPromptKey(int vk) { return vk == kEnter; }
inline bool PromptShows(bool shown, float time, float delay) {
    return !shown && std::isfinite(time) && std::isfinite(delay) && time > delay;
}
inline bool PromptConfirms(bool shown, double shownFor, bool promptKey) {
    return shown && promptKey && std::isfinite(shownFor) && shownFor >= kPromptMinShown;
}
inline bool GameConfirmCounts(bool padUsedLast) { return padUsedLast; }

// Esc pauses in every scene and never skips (the user's decision, 2026-12-07): it reaches the game, whose pause menu
// opens on its release, and it never shows or confirms the skip prompt. The keyboard keys that show DS2Fix's prompt:
inline bool ShowsPrompt(int vk) { return vk != kEsc; }
// The game's own prompt check (its key check in 0x14030AF0C reads the keyboard device: any key pressed shows the
// prompt, any key held confirms it) would take Esc too, and in the game's prompt Esc never opened the pause menu. So
// the game's prompt block is passed over while Esc is down and for kEscPromptGap after its release (the keyboard
// device sees the release a frame or two after the raw event): the scene then runs as with the prompt hidden, where
// Esc pauses. sinceEscUp = seconds since Esc's last release (negative or not finite = never).
constexpr double kEscPromptGap = 0.15;
inline bool PromptKeptFromEsc(bool escDown, double sinceEscUp) {
    return escDown || (std::isfinite(sinceEscUp) && sinceEscUp >= 0 && sinceEscUp < kEscPromptGap);
}

// The two options ([CutsceneSkip] Enabled = skip in-game scenes, ShowPrompt = show the Skip prompt; both on by
// default, read live). The game's prompt runs (its own in Skippable scenes, the one DS2Fix raises in the others) only
// with both on; the pre-rendered videos are Skippable scenes and follow the same.
inline bool GamePromptAllowed(bool enabled, bool showPrompt) { return enabled && showPrompt; }
// Keys that skip at once (keyboard; a left click too): Space always, Enter only with the prompt hidden (there is
// nothing to show, so it skips directly; with the prompt shown Enter confirms it). Esc never (it pauses), movement and
// other keys never.
inline bool SkipsAtOnce(int vk, bool showPrompt) { return vk == kSpace || (vk == kEnter && !showPrompt); }

// The skip prompt's key picture on keyboard and mouse. The prompt (hudcanvas.swf, _root.cinemaHelper.internal_mc: the
// text $UI.HUD.SkipCinema next to the external image "!button_cancel-nopack") gets its picture once, when the movie is
// loaded: the game's image loader asks its texture replacement list (UITextureReplacementItem, 0x1401F1904) for each
// external image of the movie, and on PC an item bound to a UI action gets that action's key picture (UI_CANCEL:
// "button_ui_cancel_64", the Esc key), one bound to a gameplay action the picture of the key bound to it (the left mouse
// button: "button_attack", the crossed scythes of the attack). Nothing asks again while the prompt shows (checked in game
// 2026-12-07: no lookup while it was up), so the picture is chosen at the load: the HUD movies' cancel picture (the
// image's file is "ui_hud/!button_cancel-nopack.dds"; in hudcanvas only the skip prompt shows it, the menus' Back
// pictures are "ui_core/..." and keep Esc) is the left click, the key that skips: "mouse_button1", the mouse with its
// left button lit, a texture of the same PC package (ui_buttons_pc; the game's text prompts show it for "M_1"); never
// for a controller (its pictures come from the platform's own package, not from this branch).
inline constexpr const char* kClickTexture = "mouse_button1";
// The image file an external image is loaded from ("<UI category>/!<image>.dds"): a HUD movie's cancel picture.
inline bool IsHudCancelImage(const char* file) {
    if (!file) return false;
    constexpr const char* kHud = "ui_hud/";
    constexpr const char* kTail = "button_cancel-nopack.dds";
    size_t n = std::strlen(file), h = std::strlen(kHud), t = std::strlen(kTail);
    return n >= h + t && _strnicmp(file, kHud, h) == 0 && _stricmp(file + n - t, kTail) == 0;
}
inline bool PromptShowsClick(bool on, const char* imageFile) { return on && IsHudCancelImage(imageFile); }
// With the prompt hidden, DS2Fix skips the game's own Skippable scenes itself (their prompt was the only way): the
// press sets the instance's skipped flag, the game's own skip path (its scripts expect onSkipped there).
inline bool HandlesGameSkippable(bool enabled, bool showPrompt, bool skippable) {
    return enabled && !showPrompt && skippable;
}
// Story videos (the new game / NG+ opening video, ~2 min, window ui_core/videosubtitles): not a scene but the video
// player of the level's load (0x1401EB7D4, patches::kVideoPrompt). Its skip prompt is the scenes' prompt routine
// (0x14030AF0C), whose key check looks only at the active controller once the game's active user is a pad (input
// manager +0x38 user, +0x3D pad mode; a pad connected at startup): then no key or click shows or confirms it (game test
// 2026-12-12: Esc, W, Enter, Space, a click did nothing; pad A showed "Skip", pad B skipped); with the keyboard as the
// user, any key held a frame confirms it. With skipping on and the prompt shown, DS2Fix runs the keyboard and mouse
// there as in its scenes: Space and a left click skip at once, any other fresh key shows the prompt, Enter confirms
// it; the game's own confirm counts only from a controller. The game opens no pause menu during the load (Esc did
// nothing), so there Esc shows the prompt too (it never confirms it).
inline bool VideoKeys(bool enabled, bool showPrompt, bool skippable, bool videoPlaying) {
    return enabled && showPrompt && skippable && videoPlaying;
}
inline bool ShowsPromptIn(int vk, bool video) { return vk != kEsc || video; }

// The game's own Skippable scenes (story cutscenes, the 3 scenes with a pre-rendered video) with both options on: the
// game's prompt check misses keyboard presses for the show there too (game test 2026-12-14, CS03: Enter, W, Enter
// showed nothing, a click showed "Skip", Enter then confirmed it), while its confirm takes any key held. So from the
// keyboard DS2Fix shows the prompt on any fresh key but Esc (after the game's own check had its chance, once the
// prompt delay has passed), and keeps the keys reaching the game as before. The game's confirm counts from a
// controller, or when a confirm key (Enter, Space, a left click) was pressed after the prompt came up and moments
// ago; else (the held key that showed it, a movement key) it is undone and the prompt stays up.
constexpr double kGameConfirmWindow = 0.6;
inline bool GameSceneKeyShows(int vk) { return vk != kEsc; }
inline bool GameSceneConfirmKey(int vk) { return vk == kEnter || vk == kSpace; }
// confirmAt / shownAt / now in seconds (confirmAt <= 0 = none yet; shownAt <= 0 = not seen shown).
inline bool GameSceneConfirmCounts(bool padUsedLast, double confirmAt, double shownAt, double now) {
    if (padUsedLast) return true;
    return confirmAt > 0 && shownAt > 0 && confirmAt > shownAt && now - confirmAt <= kGameConfirmWindow;
}
// The game's confirm sets "confirmed" and clears "shown" in one write (word 0x100 at +0x30), which also stops it
// drawing the prompt. Undoing it puts the prompt back up (it was up: the game only confirms a shown prompt), with its
// shown-at time kept, so it stays drawn and the next fresh Enter confirms it (Enter opening the prompt: its own press,
// still held a frame later, was taken by the game's confirm and left no prompt).
struct PromptFlags {
    bool shown = false, confirmed = false;
};
inline PromptFlags UndoGameConfirm(PromptFlags) { return {true, false}; }

// A DelayModule's running timer (the world's script timer list): it fires once its elapsed time passes its duration
// (the game's own test: elapsed > duration); the module then fires its output, and a looping one starts again.
// During a skip's fast-forward every one of them is moved on by each step's time, and those that come due fire in
// the order they would have, so the script reaches the state it would have at the scene's natural end. Looping ones
// (ambient cycles, not steps of a scene) keep their own pace.
struct Delay {
    float duration = 0, elapsed = 0;
    bool loop = false;
};
inline bool DelayRunsOn(const Delay& d) {
    return !d.loop && std::isfinite(d.duration) && std::isfinite(d.elapsed) && d.duration >= 0.0f;
}
// The delays (indices into d) that come due within the next dt, earliest first; returns how many (at most cap).
inline int DueInStep(const Delay* d, int n, float dt, int* order, int cap) {
    int k = 0;
    for (int i = 0; i < n && k < cap; ++i)
        if (DelayRunsOn(d[i]) && d[i].elapsed + dt > d[i].duration) order[k++] = i;
    std::stable_sort(order, order + k,
                     [d](int a, int b) { return d[a].duration - d[a].elapsed < d[b].duration - d[b].elapsed; });
    return k;
}
// The world time the delays are moved on by in one fast-forward step: the step, but never past the scene's end
// (remaining = the scene's length - its time at the skip; advanced = moved on so far).
inline float DelayStep(float step, float remaining, float advanced) {
    if (!std::isfinite(step) || !std::isfinite(remaining) || !std::isfinite(advanced)) return 0.0f;
    return std::clamp(remaining - advanced, 0.0f, std::max(step, 0.0f));
}
// Fires per skip at most (a chain that restarts itself would otherwise never end within the frame).
constexpr int kMaxDelayFires = 256;

// Scenes whose finish cancels a walk their start began (cutscenetimed::kWalks). A skip first moves the character to
// the walk's end and waits up to kArrivalWait for the game's own arrival before finishing the scene; if the walk still
// hasn't arrived when the finish comes (skip or not), its arrival output is fired then, before the finish runs.
constexpr double kArrivalWait = 2.0;
inline const cutscenetimed::Walk* FindWalk(std::string_view scene) {
    for (auto& w : cutscenetimed::kWalks)
        if (SameName(w.scene, scene)) return &w;
    return nullptr;
}
// The module a scene's start link leads to is the walk module when its links are the ones worlds.bin gives it.
inline bool WalkLinksMatch(const cutscenetimed::Walk& w, const cutscenetimed::WalkLink* links, int n) {
    if (n != w.links) return false;
    for (int i = 0; i < n; ++i)
        if (links[i].output != w.link[i].output || links[i].input != w.link[i].input) return false;
    return true;
}
// While a skip waits for the arrival: true = keep the scene playing this frame.
inline bool WaitForArrival(bool walking, bool arrived, double waited) {
    return walking && !arrived && waited < kArrivalWait;
}

// The fast-forward: the instance's own update is called again and again with this time step until the director says
// the scene is over (its time passed Length). Every trigger fires in order on the way, curves end on their last key.
// About 100 steps whatever the length, between 1/30 s and 0.5 s each.
struct FastForward {
    float step = 0;
    int maxSteps = 0;  // safety cap (a scene that jumps back in time, e.g. a JumpTrack loop, would never end)
};
inline FastForward PlanFastForward(float length, float time) {
    float remaining = std::isfinite(length) && std::isfinite(time) ? std::max(0.0f, length - time) : 0.0f;
    FastForward f;
    f.step = std::clamp(remaining / 100.0f, 1.0f / 30.0f, 0.5f);
    f.maxSteps = std::min(4000, static_cast<int>(remaining / f.step) + 16);
    return f;
}

// Trigger tracks muted during the fast-forward: they only make noise or shake (all their triggers would fire within
// one frame); everything else (VisScript events, camera states, input / attacks switches, fades, slow time,
// animations, movement) runs so the scene ends in the state its script expects.
inline constexpr const char* kMutedTracks[] = {"SoundTrack", "VOTrack", "RumbleTrack", "CameraShakeTrack"};

// Rides (ridelist.h): a Bird flying the player along a path (the griffon in Z3_AO_03). Known by its path's length; the
// skip moves the flight to the ride's skipTo distance, before every trigger the rest of the path flies through.
inline const ridelist::Ride* FindRide(float length) {
    for (auto& r : ridelist::kRides)
        if (std::fabs(r.length - length) < 1.0f) return &r;
    return nullptr;
}
// Offered once the flight is under way with the player on board and while the jump still saves a real stretch.
constexpr float kRideMinDist = 2000.0f;  // tools/rides.py START
constexpr float kRideMinSaved = 1000.0f;
inline bool RideSkippable(const ridelist::Ride& r, float dist, bool rider) {
    return rider && std::isfinite(dist) && dist >= kRideMinDist && dist < r.skipTo - kRideMinSaved;
}

// Control back after a skip. A scene's script can run steps on world time (Delay chains started with the scene) that
// in the game always land inside the scene and are undone by a later step of it: Z4_LD_08 Intro_Cine walks Death
// forward 5 s in and its EndWalk event at 12 s stops him. cutscenetimed.h holds a skip until such steps have run, for
// the scenes known from worlds.bin; this is the safety net for the rest. From the skip until the scene's natural end
// (plus kAfterSkipGrace), with no scene playing:
//   - Death in a move state that only level scripts set and that holds him (kHeldStates: the scripted walk, the
//     cinematic idles) while the player has control: he is put in "Idle - Move", the state the scripts end those
//     with (setcharactermovestate, 112 of them in worlds.bin), at once and again if a later step sets it again.
//     With control off it is left alone (a scripted sequence that walks him into the next scene runs with control off).
//   - control (Game.setEnableCharacterControl) going off after the skip and still off at the natural end: given back.
// A new scene (the cinematic camera, the NPC dialogue camera, a video) ends the watch: it owns Death from then on.
inline constexpr std::string_view kHeldStates[] = {
    "Special - Walk Forward",                  // 61 setcharactermovestate on Death in worlds.bin
    "Idle - Cinematic",                        // 25
    "Special - Idle No Look",                  // 9
    "Special - Idle Look Around (Cinematic)",  // 8
    "Special - Idle",                          // 5
    "Special - Scythe Idle",                   // 2
};
inline constexpr const char* kFreeState = "Idle - Move";
inline bool IsHeldState(std::string_view s) {
    for (auto h : kHeldStates)
        if (SameName(h, s)) return true;
    return false;
}
constexpr double kAfterSkipGrace = 1.0;  // seconds past the scene's natural end
constexpr double kAfterSkipMax = 40.0;   // the watch never lasts longer than this

struct AfterSkip {
    enum Action { None, ResetMove, GiveControl };
    bool active = false;
    double until = 0;          // the scene's natural end + grace
    bool started = false;      // first look taken (right after the stop)
    bool lastControl = true;   // control at the previous look
    bool controlLost = false;  // control went from on to off during the watch (and hasn't come back)
    int resets = 0;
    double lastReset = -100;

    static constexpr int kMaxResets = 5;      // a state that won't go away isn't fought every frame
    static constexpr double kResetGap = 0.5;  // seconds between two resets

    void Start(double now, float length, float time) {
        float remaining = std::isfinite(length) && std::isfinite(time) ? std::max(0.0f, length - time) : 0.0f;
        *this = {};
        active = true;
        until = now + std::min(kAfterSkipMax, static_cast<double>(remaining) + kAfterSkipGrace);
    }
    // Once per frame while active. held = Death is in a kHeldStates state now, controlOn = the player has control.
    Action Tick(double now, bool sceneRunning, bool held, bool controlOn) {
        if (!active) return None;
        if (sceneRunning) {
            active = false;
            return None;
        }
        if (!started) {
            started = true;  // control off right after the stop is the finish's own doing: left alone
        } else {
            if (lastControl && !controlOn) controlLost = true;
            if (controlOn) controlLost = false;  // the script gave it back itself
        }
        lastControl = controlOn;
        if (held && controlOn && resets < kMaxResets && now - lastReset >= kResetGap) {
            ++resets;
            lastReset = now;
            return ResetMove;
        }
        if (now < until) return None;
        active = false;
        return controlLost && !controlOn ? GiveControl : None;
    }
};

}  // namespace cutscenelogic
