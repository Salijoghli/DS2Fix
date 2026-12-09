#pragma once
// Inline hooks that are safe to install while other threads run the hooked code.
//
// safetyhook::create_inline writes the jump into the target before it returns the hook object, so with
// `g_hook = safetyhook::create_inline(target, detour)` there is a moment in which the target already jumps to the
// detour but g_hook is still empty: a detour that calls `g_hook.call(...)` / `g_hook.original<...>()` then gets
// safetyhook's empty result (0 / nullptr) or a null function instead of the game's function. A game thread in that
// code at that moment breaks: 2026-12-10 startup crash, World::GetCameraMatrix (camera.cpp's matrix hook) returned
// null to World::GetViewMatrix 0x1409E7EF8, which read the matrix from address 0 at 0x140151CD8 in the title load.
// Here the hook is made disabled, stored in its global, and only then enabled (the jump written).
#include <safetyhook.hpp>

namespace hooks {
// Hooks `target` to `detour` into `into`. True when the hook is in place; false (and `into` empty) when not.
template <class T, class U>
bool Inline(SafetyHookInline& into, T target, U detour) {
    into = safetyhook::create_inline(target, detour, SafetyHookInline::StartDisabled);
    if (!into) return false;
    if (!into.enable()) {
        into = {};
        return false;
    }
    return true;
}
}  // namespace hooks
