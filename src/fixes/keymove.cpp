// Smooth keyboard movement (always on).
//
// Where the keys become the move vector. The player controller's update (0x1402D3A28) asks its active input map
// for the move stick through vtable slot 0x70 (x, y in the game's stick axes), then applies a 0.35 radial dead zone
// and turns it into a camera-relative move. With a controller the active map is the pad map, whose slot 0x70
// reads the left stick (0x140237B90). With keyboard and mouse it is the keyboard input map, whose slot 0x70
// (InputMap::GetMoveStick, 0x14016B66C) builds a digital stick from the bound keys: x = Move Right - Move Left,
// y = Move Back - Move Forward, each -1, 0 or +1 (see patches::kKeyMoveStick). That is why Death snaps to 45 / 90
// degree steps on W A S D.
//
// DS2Fix hooks that keyboard function. When the call comes from the player controller (return address =
// patches::kPlayerMoveStickRead) and the setting is on, the result goes through smoothmove::Easer, which turns the
// direction at smoothmove::kTurnDegPerSec (480 degrees per second, fixed) (an analog stick sweeping round) and keeps the keys' length. Releasing
// the keys stops at once; reversals (135 degrees or more) are not eased. Both copies the function writes (the
// controller state's +0x8 / +0xC and the two floats) get the eased values, so everything after it (dead zone, move,
// the state handed on to the move states) sees one consistent stick.
//
// Not touched: the controller (its own map and function), menus and the world map (they read commands through the
// menu input path, 0x140269FD0, not this function), and any other caller of this function (none found).

#include "fixes/keymove.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <intrin.h>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smoothmove.h"
#include "timing.h"

namespace fixes::keymove {
namespace {
constexpr const wchar_t* kSection = L"Movement";

// Controller state written by GetMoveStick: the stick at +0x8 (x) and +0xC (y).
constexpr int kStateX = 0x8, kStateY = 0xC;

using GetMoveStick_t = void(__fastcall*)(void* map, uint8_t* state, float* x, float* y);

SafetyHookInline g_hook;
uintptr_t g_playerRead = 0;  // return address of the player controller's read
std::atomic<bool> g_smooth{false};
std::atomic<bool> g_loggedEase{false};
void (*g_recorder)(const Sample&) = nullptr;
smoothmove::Easer g_easer;  // game thread only
std::atomic<int> g_stillReads{0};  // HoldStill: player reads still to answer with a zero stick
std::atomic<void (*)(float&, float&)> g_stickFilter{nullptr};  // SetStickFilter

void __fastcall GetMoveStickDetour(void* map, uint8_t* state, float* x, float* y) {
    g_hook.call<void>(map, state, x, y);
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != g_playerRead || !state || !x || !y) return;
    double now = timing::Seconds();
    if (auto filter = g_stickFilter.load(std::memory_order_relaxed)) {
        float fx = *x, fy = *y;
        filter(fx, fy);
        if (fx != *x || fy != *y) {
            *x = fx;
            *y = fy;
            *reinterpret_cast<float*>(state + kStateX) = fx;
            *reinterpret_cast<float*>(state + kStateY) = fy;
        }
    }
    float kx = *x, ky = *y;
    bool smooth = g_smooth.load(std::memory_order_relaxed);
    float sx = kx, sy = ky;
    if (smooth) {
        g_easer.Step(kx, ky, now, smoothmove::kTurnDegPerSec, sx, sy);
        if (sx != kx || sy != ky) {
            *x = sx;
            *y = sy;
            *reinterpret_cast<float*>(state + kStateX) = sx;
            *reinterpret_cast<float*>(state + kStateY) = sy;
            if (!g_loggedEase.exchange(true))
                logger::Info("KeyMove: easing a turn: keys {:.0f} deg, sent {:.0f} deg (first eased read since the "
                             "settings were loaded)",
                             smoothmove::HeadingDeg(kx, ky), smoothmove::HeadingDeg(sx, sy));
        }
    } else {
        g_easer.Reset();  // turning it on later starts from the keys
    }
    if (auto rec = g_recorder) rec(Sample{now, kx, ky, sx, sy, smooth});
    if (g_stillReads.load(std::memory_order_relaxed) > 0) {  // HoldStill: no movement for these reads
        g_stillReads.fetch_sub(1, std::memory_order_relaxed);
        *x = *y = 0;
        *reinterpret_cast<float*>(state + kStateX) = 0;
        *reinterpret_cast<float*>(state + kStateY) = 0;
        g_easer.Reset();
    }
}

void LoadSettings() {
    g_smooth.store(true);  // always on; the probe can still switch it per round
    g_loggedEase.store(false);
}

void LogSettings() {
    if (g_smooth.load())
        logger::Info("KeyMove: smooth keyboard movement on, turn speed {:.0f} deg/s (90 deg in {:.0f} ms)",
                     smoothmove::kTurnDegPerSec, 90.0f / smoothmove::kTurnDegPerSec * 1000.0f);
    else
        logger::Write("KeyMove: smooth keyboard movement off (game behaviour)");
}
}  // namespace

bool SmoothEnabled() { return g_smooth.load(std::memory_order_relaxed); }
bool Hooked() { return static_cast<bool>(g_hook); }
void HoldStill(int reads) { g_stillReads.store(reads, std::memory_order_relaxed); }
int StillReadsLeft() { return g_stillReads.load(std::memory_order_relaxed); }
void SetRecorder(void (*fn)(const Sample&)) { g_recorder = fn; }
void SetStickFilter(void (*fn)(float& x, float& y)) { g_stickFilter.store(fn, std::memory_order_relaxed); }

void SetSmoothForTest(bool on) {
    g_smooth.store(on, std::memory_order_relaxed);
    g_loggedEase.store(false);
    logger::Info("KeyMove: smooth keyboard movement {} for the check", on ? "on" : "off");
}

void Reload() {
    LoadSettings();
    LogSettings();
}

void Install() {
    LoadSettings();
    uintptr_t fn = memory::Resolve(patches::kKeyMoveStick);
    g_playerRead = memory::Resolve(patches::kPlayerMoveStickRead);
    if (!fn || !g_playerRead) {
        logger::Write("KeyMove: smooth keyboard movement NOT applied (code not found)");
        return;
    }
    hooks::Inline(g_hook, reinterpret_cast<void*>(fn), reinterpret_cast<void*>(&GetMoveStickDetour));
    if (!g_hook) {
        logger::Info("KeyMove: failed to hook the keyboard move stick at {:#x}", fn);
        return;
    }
    logger::Info("KeyMove: keyboard move stick hooked at {:#x} (player read returns to {:#x})", fn, g_playerRead);
    LogSettings();
}
}  // namespace fixes::keymove
