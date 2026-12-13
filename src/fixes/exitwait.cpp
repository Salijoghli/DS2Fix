// Close hang after a story video skip (2026-12-12, test sessions videokeys / videokeys2: WM_CLOSE within about a second
// of skipping a story video, with the game's own pad skip as with DS2Fix's keys, hung the game in its shutdown for
// minutes; a close later was clean).
//
// What waits (hang dumps, static): the game singleton (0x141FF3210) shutdown 0x1401324E4 calls 0x1409EB6C8 on its
// +0x38 object, gfc::SteamLeaderboardManager (vtable 0x14137B6F8). If the manager is set up (+0x72, +0x74) it loops
// `while (vtbl+0x10 IsBusy()) { vtbl+0x28 Pump(); Sleep(100); }`. IsBusy (0x14077E2C0) = its current request (+0x90)
// still has a Steam API call out (+0x18, the SteamAPICall_t; != 0). The request (0x14077DD38, created when the leaderboards are set up, e.g. as
// gameplay starts after the story video) asks Steam to find each leaderboard (a CCallResult for
// LeaderboardFindResult_t, callback 1104, at +0x28); +0x18 goes back to 0 when the result is in. Steam hands call
// results over only in SteamAPI_RunCallbacks, which the game calls from its main loop, not from this wait, and Pump
// (0x14077DE7C) does nothing while lookups are out. A close while the lookups are in flight therefore waits forever.
//
// The fix: a mid hook on the loop's busy test (0x1409EB713, right after IsBusy returned) ends the wait once it has
// lasted 2 s (exitwaitlogic::kLimit): the shutdown then goes on as after a finished request (the leaderboard lists
// are flushed, the manager is released), only without the lookups' results, which nothing needs at exit. Always on.
#include "fixes/exitwait.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "exitwaitlogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::exitwait {
namespace {
constexpr int kRequest = 0x90;  // SteamLeaderboardManager: the current request (null = none)
constexpr int kPending = 0x18;  // request: the Steam API call still out (0 = none)

exitwaitlogic::Wait g_wait;
std::atomic<int> g_loops{0};

void OnBusyTest(safetyhook::Context& ctx) {
    bool busy = (ctx.rax & 0xFF) != 0;
    int n = ++g_loops;
    if (busy && n == 1) {
        auto* mgr = reinterpret_cast<const uint8_t*>(ctx.rdi);
        uint64_t pending = 0;
        if (memory::Readable(mgr + kRequest, 8)) {
            auto* req = *reinterpret_cast<const uint8_t* const*>(mgr + kRequest);
            if (req && memory::Readable(req + kPending, 8)) pending = *reinterpret_cast<const uint64_t*>(req + kPending);
        }
        logger::Info("ExitWait: a Steam leaderboard lookup is still out at the close (call {:#x}); waiting for it at "
                     "most {:.0f} s (its result only comes in the game's main loop)",
                     pending, exitwaitlogic::kLimit);
    }
    if (!g_wait.Step(busy, timing::Seconds())) {
        if (!busy && n > 1) logger::Info("ExitWait: the leaderboard lookups finished during the close ({} checks)", n);
        return;
    }
    ctx.rax &= ~uintptr_t{0xFF};  // al = 0: the loop's `test al, al` ends the wait
    logger::Info("ExitWait: stopped waiting for the leaderboard lookups after {:.1f} s ({} checks); the close goes on",
                 exitwaitlogic::kLimit, n);
}
}  // namespace

void Install() {
    uintptr_t at = memory::Resolve(patches::kLeaderboardExitWait);
    if (!at) {
        logger::Write("ExitWait: NOT applied (leaderboard wait at close not found)");
        return;
    }
    // Never destroyed: the hook runs at exit, after static destructors may have run (docs/development.md).
    auto& hook = *new SafetyHookMid;
    hook = safetyhook::create_mid(reinterpret_cast<void*>(at), &OnBusyTest);
    logger::Write(hook ? "ExitWait: installed (a close while leaderboard lookups are out no longer hangs)"
                       : "ExitWait: NOT applied (hook failed)");
}
}  // namespace fixes::exitwait
