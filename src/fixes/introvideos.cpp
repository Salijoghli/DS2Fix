// Intro logo videos (Vigil, Gunfire, Nordic Games) at startup.
//
// Videos are Bink files opened through binkw64.dll!BinkOpen (single call site 0x140742550). Each frame the
// player checks `bink->FrameNum >= bink->Frames` and calls its finish routine (0x14074391D). We track the
// handles of the logo files and send them down that finish path early, exactly as if the video had ended.
//
// Note: returning null from BinkOpen is NOT safe. The open-failure path (0x140742CCB) skips creating the
// frame textures, but the player's cleanup (0x1407433F1) releases them unconditionally -> null read crash.
//
// [IntroVideos] Skip = 1 finishes each logo on its first frame check (at most one frame may show); 0 leaves
// them alone. Only the logo files are affected; story cutscenes are untouched.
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
#include <atomic>
#include <cstring>

#include <safetyhook.hpp>

#include "config.h"
#include "iat.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::introvideos {
namespace {
constexpr const wchar_t* kSection = L"IntroVideos";
constexpr const char* kLogoFiles[] = {"Vigil_Logo", "Gunfire_Logo", "NG_Logo"};

using BinkOpen_t = void*(__stdcall*)(const char*, unsigned);
BinkOpen_t g_BinkOpen;
SafetyHookMid g_endHook;
uintptr_t g_skipTo = 0;  // finish call in the end check

// Handles of logo videos currently open (only ever a few).
std::atomic<void*> g_logoHandles[4];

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

void* __stdcall HookBinkOpen(const char* name, unsigned flags) {
    if (IsLogo(name)) {
        void* h = g_BinkOpen(name, flags);
        if (h) {
            for (auto& s : g_logoHandles) {
                void* expected = nullptr;
                if (s.compare_exchange_strong(expected, h)) break;
            }
            logger::Info("IntroVideos: skipping {}", BaseName(name));
        }
        return h;
    }
    return g_BinkOpen(name, flags);
}

void OnEndCheck(safetyhook::Context& ctx) {
    void* bink = *reinterpret_cast<void**>(ctx.rbx + 0x90);
    if (!IsLogoHandle(bink)) return;
    for (auto& s : g_logoHandles) {
        void* expected = bink;
        s.compare_exchange_strong(expected, nullptr);
    }
    ctx.rip = g_skipTo;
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

void InstallEarly() {
    if (!config::GetBool(kSection, L"Skip", true)) {
        logger::Write("IntroVideos: installed (skip off, videos play)");
        return;
    }
    g_BinkOpen = reinterpret_cast<BinkOpen_t>(iat::Hook("binkw64.dll", "BinkOpen", reinterpret_cast<void*>(&HookBinkOpen)));
    if (!g_BinkOpen) {
        logger::Write("IntroVideos: import binkw64.dll!BinkOpen not found, NOT applied");
        return;
    }
    logger::Write("IntroVideos: installed (skipping logo videos)");
}

void Reload() { LoadSettings(); }

void InstallHooks() {
    InstallRecap();
    if (!g_BinkOpen) return;
    uintptr_t at = memory::Resolve(patches::kVideoEndCheck);
    if (!at) {
        logger::Write("IntroVideos: NOT applied");
        return;
    }
    g_skipTo = at + patches::kVideoEndCheck.skipOffset;
    g_endHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnEndCheck);
    if (!g_endHook) logger::Info("IntroVideos: failed to hook {:#x}", at);
}
}  // namespace fixes::introvideos
