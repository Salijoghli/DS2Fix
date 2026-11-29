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
//      skip key ([CutsceneSkip] Key, default Space) skips at once, once the scene has run 1 s.
//   2. The skip fast-forwards the scene to its end within the frame: the instance's own update is called with ~100 time
//      steps until the director says it is over, so every track runs to the end in order (all VisScript events fire,
//      camera states, fades, slow time, input / attacks switches and curves end in their final state). Sound, VO,
//      rumble and camera shake triggers are muted on the way (all of them would fire in one frame).
//   3. The stop then takes the game's skip path (camera back at once, cinematic sounds stopped) and right after it
//      the skipped flag is cleared again, so the listener is told a normal finish: the CinematicModule fires output 1
//      (onCinematicComplete) and the level script carries on as if the scene had played out.
// Each skip is logged ("CutsceneSkip: skipped <scene> ...") with what the module was told.

#include "fixes/cutsceneskip.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>

#include <safetyhook.hpp>

#include "config.h"
#include "cutscenelogic.h"
#include "gearlist.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menu/menu.h"
#include "patches.h"
#include "timing.h"

namespace fixes::cutsceneskip {
namespace {
constexpr const wchar_t* kSection = L"CutsceneSkip";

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
SafetyHookMid g_skippableHook, g_triggerHook, g_playedHook, g_moduleHook;
uintptr_t g_skippableTo = 0, g_triggerSkipTo = 0;

std::atomic<bool> g_enabled{true};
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
char g_curName[96] = "";
float g_curTime = 0, g_curLength = 0;
double g_curSeen = 0;  // when it last updated
unsigned g_serial = 0;
bool g_keyWas = false;
bool g_skipRequest = false;

void* g_pendingClear[4] = {};  // skipped instances whose skipped flag goes back to 0 after their stop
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

const char* NameOf(void* inst) {
    for (auto& n : g_names)
        if (n.inst == inst) return n.name;
    return "";
}

// ---- hooks

using Update_t = bool(__fastcall*)(void*, float);

// Runs the scene to its end within this frame, then lets it stop through the game's skip path.
bool FastForward(uint8_t* inst, const cutscenelogic::Scene& s, const char* reason) {
    auto plan = cutscenelogic::PlanFastForward(s.length, s.time);
    SkippedFlag(inst) = false;
    g_fastForward = true;
    g_fired = g_muted = 0;
    int steps = 0;
    bool ended = false;
    while (steps < plan.maxSteps) {
        ++steps;
        if (!g_updateHook.call<bool>(inst, plan.step)) {
            ended = true;
            break;
        }
    }
    g_fastForward = false;
    SkippedFlag(inst) = true;  // the stop takes the game's skip path; cleared again right after it (StopDetour)
    for (auto& p : g_pendingClear)
        if (!p || p == inst) {
            p = inst;
            break;
        }
    const char* name = NameOf(inst);
    strncpy_s(g_lastSkipped, name, _TRUNCATE);
    logger::Info("CutsceneSkip: skipped {} at {:.1f} of {:.1f} s ({}): {} {}, {} timed events fired on the way, {} "
                 "sound/VO/rumble/shake muted",
                 name[0] ? name : "scene", s.time, s.length, reason, ended ? "ran to its end in" : "did NOT reach its end in",
                 steps, g_fired, g_muted);
    if (!ended) logger::Write("CutsceneSkip: stopping it with the game's own skip instead");
    Notify({Event::Skipped, name, reason, s.time, s.length, steps, g_fired, g_muted, ended, true});
    return false;
}

bool __fastcall UpdateDetour(uint8_t* inst, float dt) {
    if (g_fastForward) return g_updateHook.call<bool>(inst, dt);  // not reached (the loop calls the original)
    auto s = Inspect(inst);
    bool eligible = cutscenelogic::Eligible(s);
    if (eligible) {
        if (inst != g_cur) {
            g_cur = inst;
            ++g_serial;
            strncpy_s(g_curName, NameOf(inst), _TRUNCATE);
            int key = g_key.load();
            g_keyWas = key && input::KeyDown(key);  // a key still held from gameplay doesn't count
            logger::Info("CutsceneSkip: scene {} started ({:.1f} s, no skip in the game{})",
                         g_curName[0] ? g_curName : "(unnamed)", s.length, g_enabled ? "; skippable now" : "");
        }
        g_curTime = s.time;
        g_curLength = s.length;
        g_curSeen = timing::Seconds();

        const char* reason = nullptr;
        if (g_enabled) {
            int key = g_key.load();
            bool down = key && input::KeyDown(key) && !input::Blocked() && !menu::IsOpen();
            if (down && !g_keyWas && cutscenelogic::KeyAllowed(s)) reason = "key";
            g_keyWas = down;
        }
        if (g_skipRequest) {
            g_skipRequest = false;
            reason = "test";
        }
        if (reason) return FastForward(inst, s, reason);
    }
    bool running = g_updateHook.call<bool>(inst, dt);
    // The game's own prompt (switched on for these scenes in OnSkippableTest) was confirmed this frame.
    if (!running && eligible && g_enabled && SkippedFlag(inst)) return FastForward(inst, s, "skip prompt");
    return running;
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
        Notify({Event::Stopped, name, "", 0, 0, 0, 0, 0, true, false});
    }
    if (inst == g_cur) g_cur = nullptr;
    for (auto& n : g_names)
        if (n.inst == inst) n.inst = nullptr;
}

// Director's Skippable test: rax = director desc. Enters the game's skip-prompt block for eligible scenes.
void OnSkippableTest(safetyhook::Context& ctx) {
    if (!g_enabled || g_fastForward) return;
    if (DescEligible(reinterpret_cast<uint8_t*>(ctx.rax))) ctx.rip = g_skippableTo;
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
    logger::Info("CutsceneSkip: CinematicModule {} got {} -> {}", name[0] ? name : "?",
                 skipped ? "skipped" : "a normal finish", skipped ? "onSkipped (output 3)" : "onCinematicComplete (output 1)");
    Notify({Event::ModuleDone, name, "", 0, 0, 0, 0, 0, true, skipped});
}

void LoadSettings() {
    g_enabled = config::GetBool(kSection, L"Enabled", true);
    g_key = config::GetKey(kSection, L"Key", VK_SPACE);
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
    c.serial = g_serial;
    return c;
}

void RequestSkip() { g_skipRequest = true; }

void SetListener(void (*fn)(const Event&)) { g_listener = fn; }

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
        return;
    }
    // Mid hooks first: the update / stop detours rely on the trigger muting and the prompt.
    bool trig = Mid(g_triggerHook, patches::kCineTrigger, OnTrigger, &g_triggerSkipTo);
    bool prompt = Mid(g_skippableHook, patches::kCineSkippable, OnSkippableTest, &g_skippableTo);
    if (!trig) {
        logger::Write("CutsceneSkip: NOT installed (trigger hook missing)");
        return;
    }
    Mid(g_playedHook, patches::kCinePlayed, OnPlayed);
    Mid(g_moduleHook, patches::kCineModuleDone, OnModuleDone);
    g_updateHook = safetyhook::create_inline(reinterpret_cast<void*>(upd), reinterpret_cast<void*>(&UpdateDetour));
    g_stopHook = safetyhook::create_inline(reinterpret_cast<void*>(stop), reinterpret_cast<void*>(&StopDetour));
    if (!g_updateHook || !g_stopHook) {
        logger::Info("CutsceneSkip: failed to hook the cinematic update {:#x} / stop {:#x}", upd, stop);
        g_updateHook = {};
        g_stopHook = {};
        return;
    }
    logger::Info("CutsceneSkip: installed ({}, key {:#x}{})", g_enabled ? "on" : "off", g_key.load(),
                 prompt ? ", game's skip prompt" : ", no skip prompt (hook missing)");
}
}  // namespace fixes::cutsceneskip
