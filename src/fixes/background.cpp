// Keep running in the background.
//
// When its window loses focus the game half-paused: the window procedure (0x1400A19E4) calls the window "suspend"
// (0x1400A18E0) on WM_ACTIVATEAPP (deactivate), which
//   - sets the inactive flag (0x14074F828()->+0x40),
//   - raises the game's pause count through the script pause object (0x140142EB8 -> Game::SetPaused 0x1409E7B44:
//     game+0x188 += 1), so Game::Tick stops updating the world (game+0x50 = 0) while it keeps rendering (water and
//     other shader animation still move),
//   - pauses the sound and fades its volume (sound system 0x140783944(), vtbl +0xE0 / +0x130).
// The resume (0x1400A196C, on WM_ACTIVATEAPP activate, WM_SIZE restore, WM_EXITSIZEMOVE) undoes all three while the
// flag is set. The same suspend also runs on WM_SIZE minimized, WM_MOVE and WM_ENTERSIZEMOVE.
//
// Fix (always on): the suspend does nothing, so the flag is never set and the resume has nothing to undo. Everything
// else the window procedure does on focus loss stays:
//   - WM_ACTIVATE (inactive) and WM_KILLFOCUS clear the game's key state (0x1407452B0), so no key stays held;
//   - WM_ACTIVATEAPP (deactivate) still calls ClipCursor(NULL). The game never confines the cursor otherwise, and it
//     recentres it (SetCursorPos, 0x140752700) only while its window has the keyboard focus, so the cursor is free
//     while another window is active;
//   - minimized, Game::Tick still sleeps 50 ms per frame (game+0x18 bit 8, set by WM_SIZE): measured about 4 fps and
//     0.57 s of world time per 6 s, so the world nearly stands still. Kept on purpose (user, 2026-11-29: fine as it
//     is; it saves power while minimized).
// The pause count the suspend raised also made the game show its cursor (a paused game shows it); without it the game
// kept hiding the cursor in gameplay while another window was active, so it vanished over the game's window.
// fixes/cursor.cpp keeps it visible then (and logs the cursor state on focus changes).
// Input stays blocked by input.cpp (no raw input sink, keys / mouse / pad blanked while another window is active).
// A pause the player opens (pause menu, inventory) is a pause count of its own and is not affected. The D3D9 device is
// windowed (borderless), so focus changes never lose or reset it.

#include "fixes/background.h"

#include <windows.h>
#include <atomic>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::background {
namespace {
SafetyHookInline g_hook;
std::atomic<uint32_t> g_skipped{0};
std::atomic<bool> g_letPause{false};

void __fastcall SuspendDetour() {
    if (g_letPause) {
        // The only DS2Fix path that lets the game pause its sound (sound manager pause + flush); fixes::audio logs the
        // sound categories' pause / resume itself.
        logger::Write("Background: (test) the game's own focus-loss suspend runs: world and sound paused until the window is active again");
        g_hook.call<void>();
        return;
    }
    g_skipped.fetch_add(1, std::memory_order_relaxed);
}

// Game thread, every frame: one log line per focus change.
int g_lastActive = -1;
void OnTick() {
    int active = input::IsGameActive() ? 1 : 0;
    if (active == g_lastActive) return;
    if (g_lastActive >= 0)
        logger::Write(active ? "Background: game window active again"
                             : "Background: another window is active; the game keeps running, input stays blocked");
    g_lastActive = active;
}
}  // namespace

uint32_t SuspendsSkipped() { return g_skipped.load(std::memory_order_relaxed); }
void SetTestLetGamePause(bool on) { g_letPause = on; }

void Install() {
    uintptr_t addr = memory::Resolve(patches::kFocusSuspend);
    if (!addr) {
        logger::Write("Background: NOT applied (the game still pauses when its window loses focus)");
        return;
    }
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(addr), reinterpret_cast<void*>(&SuspendDetour));
    if (!g_hook) {
        logger::Info("Background: failed to hook {:#x}", addr);
        return;
    }
    framelimiter::AddTickListener(&OnTick);
    logger::Info("Background: the game keeps running when its window loses focus (suspend at {:#x} skipped)", addr);
}
}  // namespace fixes::background
