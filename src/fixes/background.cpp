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
//     0.57 s of world time per 6 s, so the world nearly stands still. Kept on purpose (2026-11-29: fine as it
//     is; it saves power while minimized).
// The pause count the suspend raised also made the game show its cursor (a paused game shows it); without it the game
// kept hiding the cursor in gameplay while another window was active, so it vanished over the game's window.
// fixes/cursor.cpp keeps it visible then (and logs the cursor state on focus changes).
// Input stays blocked by input.cpp (no raw input sink, keys / mouse / pad blanked while another window is active).
// Startup: the hook goes in first thing on the hook thread, but the window exists ~0.4 s after launch, so a focus loss
// right then can still reach the game's own suspend. The game then sat paused (logos and title held, frames still
// drawn) until its window was active again (test 2026-12-05: 3 min 11 s). So every tick checks the inactive flag and,
// while it is set, calls the game's own resume (kFocusResume) on the game thread, as the window procedure would on
// activation; logged once.
// A pause the player opens (pause menu, inventory) is a pause count of its own and is not affected. The D3D9 device is
// windowed (borderless), so focus changes never lose or reset it.

#include "fixes/background.h"

#include <windows.h>
#include <atomic>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/framelimiter.h"
#include "input.h"
#include "testinput.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::background {
namespace {
SafetyHookInline g_hook;
std::atomic<uint32_t> g_skipped{0};
std::atomic<bool> g_letPause{false};
uintptr_t g_suspendAt = 0;
void (*g_resume)() = nullptr;                    // the game's resume (kFocusResume)
std::atomic<uint8_t* const*> g_platform{nullptr};  // the platform object's global (its +0x40: inactive flag)
std::atomic<uint32_t> g_lifted{0};

// 1 / 0: the game's inactive flag; -1: not known (not found, or the object not made yet).
int FlagState() {
    uint8_t* const* global = g_platform.load(std::memory_order_relaxed);
    if (!global) return -1;
    const uint8_t* obj = *global;
    return obj ? (obj[patches::kPlatformInactiveFlag] != 0 ? 1 : 0) : -1;
}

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

// Game thread, every frame: lifts a focus-loss pause the game took before the hook was in; one log line per focus
// change.
int g_lastActive = -1;
void OnTick() {
    if (g_resume && !g_letPause && FlagState() == 1) {
        g_resume();
        if (g_lifted.fetch_add(1) == 0)
            logger::Info("Background: the game had paused itself for a focus loss before DS2Fix's hook was in "
                         "(frame {}); resumed it, so the start goes on with the window in the background",
                         framelimiter::Frame());
    }
    int active = input::IsForeground() ? 1 : 0;
    if (active == g_lastActive) return;
    if (g_lastActive < 0 && testinput::Active())  // a test session: whether the game opened in the background
        logger::Info("Background: (test session) first frame with the game window {}",
                     active ? "ACTIVE" : "in the background");
    if (g_lastActive >= 0)
        logger::Write(active ? "Background: game window active again"
                             : "Background: another window is active; the game keeps running, input stays blocked");
    g_lastActive = active;
}
}  // namespace

uint32_t SuspendsSkipped() { return g_skipped.load(std::memory_order_relaxed); }
uintptr_t SuspendAddress() { return g_suspendAt; }
int GameFocusPause() { return FlagState(); }
uint32_t PausesLifted() { return g_lifted.load(std::memory_order_relaxed); }
void SetTestLetGamePause(bool on) { g_letPause = on; }

void Install() {
    uintptr_t addr = memory::Resolve(patches::kFocusSuspend);
    g_suspendAt = addr;
    if (!addr) {
        logger::Write("Background: NOT applied (the game still pauses when its window loses focus)");
        return;
    }
    // The pause the game may have taken already: its resume, and the flag through the platform object's getter. Read
    // from the resume (never hooked), before the suspend is hooked: the hook's jump overwrites the suspend's call at
    // +4 (a run with the read after the hook never had the lift).
    if (uintptr_t resume = memory::Resolve(patches::kFocusResume)) {
        uintptr_t call = resume + patches::kFocusPlatformCall;
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) {
            uintptr_t getter = memory::RelTarget(call, 1, 5) + patches::kPlatformGetterLoad;
            auto* b = reinterpret_cast<const uint8_t*>(getter);
            if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x05) {  // mov rax, [rip+X]
                g_platform = reinterpret_cast<uint8_t* const*>(memory::RelTarget(getter, 3, 7));
                g_resume = reinterpret_cast<void (*)()>(resume);
            }
        }
    }
    // fixes::audio reads the suspend's sound manager call at +0x54 later (SuspendAddress); the hook only rewrites the
    // first two instructions (9 bytes), so that call stays as it is.
    hooks::Inline(g_hook, reinterpret_cast<void*>(addr), reinterpret_cast<void*>(&SuspendDetour));
    if (!g_hook) {
        logger::Info("Background: failed to hook {:#x}", addr);
        g_resume = nullptr;
        return;
    }
    framelimiter::AddTickListener(&OnTick);
    int flag = FlagState();
    logger::Info("Background: the game keeps running when its window loses focus (suspend at {:#x} skipped); a "
                 "focus-loss pause taken before this is lifted: {}{}",
                 addr, g_resume ? "on" : "NOT available",
                 flag == 1 ? " (the game is paused for a focus loss now)" : "");
}
}  // namespace fixes::background
