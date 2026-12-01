// Intro logo videos (Vigil, Gunfire, Nordic Games) at startup.
//
// Videos are Bink files opened through binkw64.dll!BinkOpen (single call site 0x140742550). Each frame the
// player checks `bink->FrameNum >= bink->Frames` and calls its finish routine (0x14074391D). We track the
// handles of the logo files and send them down that finish path early, exactly as if the video had ended.
//
// Note: returning null from BinkOpen is NOT safe. The open-failure path (0x140742CCB) skips creating the
// frame textures, but the player's cleanup (0x1407433F1) releases them unconditionally -> null read crash.
//
// [IntroVideos] Skip = 1 finishes each logo on the player's first update, before its first frame is put into the video
// textures or drawn (kVideoBeforeDraw, where the first-update path and the BinkWait path meet); 0 leaves them alone.
// Only the logo files are affected; story cutscenes are untouched.
//
// The logo list is the game's `base/logos` object (scripts.obsp: Media = three Movie entries plus a ui_logos slide,
// GracePeriod, CanInterrupt); the player for each movie is still created and opened (~0.1 s apart), only its frames
// never show. Two things let logo frames through:
//   - the code hooks went in from the hook thread after a dozen other modules, ~1.6 s after launch: the first logo
//     (NG_Logo) opened before them in some runs and played until they were in. Now they are installed first on the
//     hook thread, and if a logo opens before that, from the BinkOpen hook itself (the video thread waits for it).
//   - the first update (right after the open) decodes and draws frame 1 without asking BinkWait, so a hook after
//     BinkWait (the earlier kVideoAfterWait) never saw it.
// Between the skipped logos the game presents whatever is behind the videos. [Debug] IntroBlackout (F2 Testing, read
// at start, default on) presents black from the first logo's open until 0.25 s after the last one finished (back
// buffer ColorFill at Present, before the overlay), so the start goes black -> loading screen.
// Probe: DS2Fix_introtest (introtest.h) logs every Present of the startup with its picture and the video events.
//
// Stuck videos (#64, always on): cutscenes are Bink videos with their sound in the file (BinkSetSoundTrack picks the
// music / effects tracks and the language's voice track before BinkOpen; Bink plays them through its own DirectSound
// output, BinkSetSoundSystem at 0x1400A3881) and Bink times the picture by that sound: the player (0x140743700 area)
// asks BinkWait each frame and only decodes the next frame when it says the frame is due. Players report a green
// screen with the subtitles running (the frame textures never get a picture: zero YUV is green) at unusual Windows
// output formats (384 kHz, some 32-bit ones), fixed by choosing 48 kHz / 24-bit: the sound output doesn't run, so no
// frame ever comes due. DS2Fix wraps BinkWait (import hook): when a video has said "wait" for 2.5 s in a row while
// not paused (BinkPause, import hook), its sound is turned off (BinkSetSoundOnOff(bink, 0)); Bink then times it by
// the clock and the picture plays, without the video's own sound. Logged. A video that plays is never touched.
//
// Story recap ("story so far" painting + narration when a save loads) is the engine's storyboard load screen,
// not a video: the StoryboardMenu Scaleform screen (package ui_core/storyboardloading; natives displayStoryboard
// 0x14020E40C, onStoryboardComplete 0x14020E7D4). The load state's update (0x14015CC9C) decides to show it once
// the save's SaveGameHelper.AllowStoryboardLoadScreen (+0x3F) is set and the storyboard ID is > 0: it sets its
// storyboard flag (+0x72) and adds that package. With the flag set, "world loaded" is forwarded to the movie
// (onMenuWorldLoaded) and the load only finishes when the movie calls onStoryboardComplete; without it the state
// finishes as soon as the world is loaded. [IntroVideos] SkipRecap = 1 jumps over the flag store to the game's
// own no-storyboard branch, so the load runs exactly as a load without a recap (normal loading screen).

#include "fixes/introvideos.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "config.h"
#include "d3d9hook.h"
#include "iat.h"
#include "introtest.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::introvideos {
namespace {
constexpr const wchar_t* kSection = L"IntroVideos";
constexpr const char* kLogoFiles[] = {"Vigil_Logo", "Gunfire_Logo", "NG_Logo"};

using BinkOpen_t = void*(__stdcall*)(const char*, unsigned);
using BinkHandleInt_t = int(__stdcall*)(void*, int);
using BinkWait_t = int(__stdcall*)(void*);
BinkOpen_t g_BinkOpen;
BinkHandleInt_t g_BinkPause, g_BinkSetSoundOnOff;
BinkWait_t g_BinkWait;
bool g_skipLogos = true;
constexpr double kStuckSeconds = 2.5;
SafetyHookMid g_endHook, g_drawHook;
std::mutex g_hookMutex;
bool g_hooksTried = false;
std::atomic<bool> g_hooksIn{false};
bool g_blackout = true;               // [Debug] IntroBlackout, read at start
std::atomic<double> g_blackUntil{0};  // timing::Seconds(): present black until then
constexpr double kBlackAfterLogo = 0.25;
uintptr_t g_endCheckAt = 0;  // the end check itself (its hook finishes the video)
uintptr_t g_skipTo = 0;  // finish call in the end check

// Handles of logo videos currently open (only ever a few).
std::atomic<void*> g_logoHandles[4];

// Stuck-video watch. BinkOpen and BinkWait run on the game's video player thread; one video plays at a time.
std::atomic<unsigned> g_opens{0};      // BinkOpen calls: a new video restarts the watch even at the same address
std::atomic<void*> g_paused{nullptr};  // handle the game paused (BinkPause), until it resumes
char g_lastName[96] = {};
struct Watch {
    void* bink = nullptr;
    unsigned open = 0;
    double lastDue = 0;  // BinkWait last said a frame is due (or the video was paused / just opened)
    double lastCall = 0;  // a gap in the calls (game paused, alt-tab) restarts the count
    bool soundOff = false, reported = false;
} g_watch;

SafetyHookMid g_recapHook;
uintptr_t g_recapSkipTo = 0;  // no-storyboard branch of the load-state update
std::atomic<bool> g_skipRecap{true};

void LoadSettings() { g_skipRecap = config::GetBool(kSection, L"SkipRecap", false); }

// At `mov byte [rbx+0x72], 1` (show storyboard); r14 = storyboard object, [r14+0x30] = its ID.
void OnStoryboardLoad(safetyhook::Context& ctx) {
    if (!g_skipRecap) return;
    logger::Info("IntroVideos: skipping story recap (storyboard {})", *reinterpret_cast<int*>(ctx.r14 + 0x30));
    ctx.rip = g_recapSkipTo;
}

bool ContainsNoCase(const char* hay, const char* needle) {
    size_t n = std::strlen(needle);
    for (; *hay; ++hay)
        if (_strnicmp(hay, needle, n) == 0) return true;
    return false;
}

bool IsLogo(const char* name) {
    if (!name) return false;
    for (auto* f : kLogoFiles)
        if (ContainsNoCase(name, f)) return true;
    return false;
}

const char* BaseName(const char* path) {
    const char* b = path;
    for (const char* p = path; *p; ++p)
        if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}

bool IsLogoHandle(void* h) {
    for (auto& s : g_logoHandles)
        if (h && s.load() == h) return true;
    return false;
}

void InstallVideoHooks(const char* from);

void* __stdcall HookBinkOpen(const char* name, unsigned flags) {
    if (name) strncpy_s(g_lastName, BaseName(name), _TRUNCATE);
    g_opens.fetch_add(1);
    if (g_skipLogos && IsLogo(name)) {
        // Before the first update of this player: the hook thread may not have got to the code hooks yet.
        if (!g_hooksIn.load()) InstallVideoHooks("the first logo's open");
        if (g_blackout) g_blackUntil = timing::Seconds() + 1.0;  // until its finish (+0.25 s), at most 1 s
        void* h = g_BinkOpen(name, flags);
        if (h) {
            for (auto& s : g_logoHandles) {
                void* expected = nullptr;
                if (s.compare_exchange_strong(expected, h)) break;
            }
            logger::Info("IntroVideos: skipping {}", BaseName(name));
        }
        introtest::NoteOpen(h, name ? BaseName(name) : "", true);
        return h;
    }
    void* h = g_BinkOpen(name, flags);
    introtest::NoteOpen(h, name ? BaseName(name) : "", false);
    return h;
}

int __stdcall HookBinkPause(void* bink, int pause) {
    if (pause) {
        g_paused = bink;
    } else {
        void* expected = bink;
        g_paused.compare_exchange_strong(expected, nullptr);
    }
    return g_BinkPause(bink, pause);
}

// Bink: FrameNum at +0xC (1-based, the frame shown).
unsigned FrameNum(void* bink) { return *reinterpret_cast<unsigned*>(static_cast<char*>(bink) + 0xC); }

int __stdcall HookBinkWait(void* bink) {
    int wait = g_BinkWait(bink);
    if (!bink) return wait;
    double now = timing::Seconds();
    Watch& w = g_watch;
    unsigned open = g_opens.load();
    if (w.bink != bink || w.open != open) w = Watch{bink, open, now, now};
    if (now - w.lastCall > 0.5) w.lastDue = now;
    w.lastCall = now;
    if (!wait || g_paused.load() == bink) {
        if (!wait && w.soundOff && !w.reported) {
            w.reported = true;
            logger::Info("IntroVideos: {} plays now (frame {}), without its sound", g_lastName, FrameNum(bink));
        }
        w.lastDue = now;
        return wait;
    }
    if (w.soundOff || now - w.lastDue < kStuckSeconds) return wait;
    w.soundOff = true;
    w.lastDue = now;
    if (g_BinkSetSoundOnOff) g_BinkSetSoundOnOff(bink, 0);
    logger::Info("IntroVideos: {} stuck at frame {} for {:.1f} s, its sound output isn't running (unusual Windows output "
                 "format?): {}",
                 g_lastName, FrameNum(bink), kStuckSeconds,
                 g_BinkSetSoundOnOff ? "sound turned off for this video so the picture plays" : "BinkSetSoundOnOff not found");
    return wait;
}

void OnEndCheck(safetyhook::Context& ctx) {
    void* bink = *reinterpret_cast<void**>(ctx.rbx + 0x90);
    if (!IsLogoHandle(bink)) return;
    for (auto& s : g_logoHandles) {
        void* expected = bink;
        s.compare_exchange_strong(expected, nullptr);
    }
    if (g_blackout) g_blackUntil = timing::Seconds() + kBlackAfterLogo;
    introtest::NoteFinish(bink);
    ctx.rip = g_skipTo;
}

// Before the frame goes into the video textures and is drawn (first update and BinkWait path alike): a logo video goes
// straight to the end check, so none of its frames reaches the screen.
void OnBeforeDraw(safetyhook::Context& ctx) {
    void* bink = *reinterpret_cast<void**>(ctx.rbx + 0x90);
    if (IsLogoHandle(bink)) {
        ctx.rip = g_endCheckAt;
        return;
    }
    introtest::NoteDraw(bink);
}

// Present (before the overlay): black while logos are being skipped. The probe looks at the game's picture first.
void OnPresent(IDirect3DDevice9* device) {
    bool black = g_blackout && timing::Seconds() < g_blackUntil.load();
    introtest::OnPresent(device, black);
    if (!black) return;
    IDirect3DSurface9* bb = nullptr;
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb) {
        device->ColorFill(bb, nullptr, D3DCOLOR_XRGB(0, 0, 0));
        bb->Release();
    }
}

void OnBeforeReset() { introtest::OnBeforeReset(); }

// The two player hooks. Hook thread (first thing) or the video thread (a logo opening before that); once.
void InstallVideoHooks(const char* from) {
    std::lock_guard lk(g_hookMutex);
    if (g_hooksTried) return;
    g_hooksTried = true;
    uintptr_t at = memory::Resolve(patches::kVideoEndCheck);
    if (!at) {
        logger::Write("IntroVideos: NOT applied");
        return;
    }
    g_skipTo = at + patches::kVideoEndCheck.skipOffset;
    g_endCheckAt = at;
    g_endHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnEndCheck);
    if (!g_endHook) {
        logger::Info("IntroVideos: failed to hook {:#x}", at);
        return;
    }
    if (uintptr_t d = memory::Resolve(patches::kVideoBeforeDraw)) {
        g_drawHook = safetyhook::create_mid(reinterpret_cast<void*>(d), OnBeforeDraw);
        if (!g_drawHook) logger::Info("IntroVideos: failed to hook {:#x}", d);
    }
    g_hooksIn = true;
    introtest::NoteHooksIn();
    logger::Info("IntroVideos: logo skip hooks in (from {}; logo frames drawn: {}; black while skipping: {})", from,
                 g_drawHook ? "none" : "the first of each (draw hook missing)", g_blackout ? "on" : "off");
}

// Always hooked (the hook does nothing while SkipRecap = 0), so the menu toggle works without a restart.
void InstallRecap() {
    LoadSettings();
    uintptr_t at = memory::Resolve(patches::kStoryboardLoad);
    if (!at) {
        logger::Write("IntroVideos: story recap skip NOT applied");
        return;
    }
    g_recapSkipTo = at + patches::kStoryboardLoad.skipOffset;
    g_recapHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnStoryboardLoad);
    if (!g_recapHook) {
        logger::Info("IntroVideos: failed to hook {:#x}", at);
        return;
    }
    logger::Info("IntroVideos: story recap hook installed (skip {})", g_skipRecap ? "on" : "off");
}

}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    g_skipLogos = config::GetBool(kSection, L"Skip", true);
    g_blackout = config::GetBool(L"Debug", L"IntroBlackout", true);
    introtest::InstallEarly(gameDir);
    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
    g_BinkOpen = reinterpret_cast<BinkOpen_t>(iat::Hook("binkw64.dll", "BinkOpen", reinterpret_cast<void*>(&HookBinkOpen)));
    if (!g_BinkOpen) {
        logger::Write("IntroVideos: import binkw64.dll!BinkOpen not found, NOT applied");
        return;
    }
    // Stuck-video watch: BinkSetSoundOnOff isn't imported by the game; binkw64.dll is loaded (an import of the exe).
    if (HMODULE bink = GetModuleHandleW(L"binkw64.dll"))
        g_BinkSetSoundOnOff = reinterpret_cast<BinkHandleInt_t>(GetProcAddress(bink, "BinkSetSoundOnOff"));
    if (g_BinkSetSoundOnOff) {
        g_BinkPause = reinterpret_cast<BinkHandleInt_t>(
            iat::Hook("binkw64.dll", "BinkPause", reinterpret_cast<void*>(&HookBinkPause)));
        if (g_BinkPause)
            g_BinkWait = reinterpret_cast<BinkWait_t>(
                iat::Hook("binkw64.dll", "BinkWait", reinterpret_cast<void*>(&HookBinkWait)));
    }
    logger::Info("IntroVideos: installed ({}; stuck-video watch {})",
                 g_skipLogos ? "skipping logo videos" : "skip off, logo videos play", g_BinkWait ? "on" : "NOT available");
}

void Reload() { LoadSettings(); }

bool BlackoutEnabled() { return config::GetBool(L"Debug", L"IntroBlackout", true); }
void SetBlackout(bool on) {
    if (on)
        config::RemoveKey(L"Debug", L"IntroBlackout");  // the default
    else
        config::SetBool(L"Debug", L"IntroBlackout", false);
}

void InstallHooks() {
    // The logo hooks first: the first logo opens ~1.5 s after launch.
    if (g_BinkOpen && g_skipLogos) InstallVideoHooks("the hook thread");
    InstallRecap();
}
}  // namespace fixes::introvideos
