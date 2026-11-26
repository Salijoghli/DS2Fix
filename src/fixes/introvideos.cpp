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

void InstallHooks() {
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
