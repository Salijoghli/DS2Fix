// Dialogue line skip with Space after a talk that ended at its topic choice (vanilla bug).
//
// The game (docs/development.md, Dialogue line skip with Space): a DialogVO line ends early on its onButtonUp
// (0x1403DFD70): button 1 (the interact command) always, button 0 (Jump: Space / pad A) only while the dialog manager's
// "early topic wheel" flag (+0x38) is 0. The manager (singleton, pointer 0x141FF7158) sets it while it shows the topic
// wheel during a dialog's last line, and clears it only when the wheel step runs or a topic is picked; ending the
// conversation (0x1405A4DD8) doesn't. A talk that ends with it on (Thane's sparring topic: no line, then DialogExit)
// leaves Space unable to skip any line until a later wheel shows.
//
// The fix (always on): every frame, game thread (the manager runs there too), it reads the flag and the manager's dialog
// frame count (+0xC0, the stack at +0xB8; 0 = no dialog running). When the flag has been on with no dialog running for
// dialogskiplogic::kSettle seconds, it sets it back to 0, as the game's own wheel step would. While a dialog runs the
// flag is never touched, so the early wheel works as in the game.
#include "fixes/dialogskip.h"

#include <cstdint>
#include <format>
#include <string>

#include "dialogskiplogic.h"
#include "gearownerlogic.h"
#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::dialogskip {
namespace {
constexpr int kEarlyFlag = 0x38;   // byte: early topic wheel up (Jump doesn't skip lines)
constexpr int kFrameCount = 0xC0;  // int: dialog frames on the stack (+0xB8)

void** g_managerRef = nullptr;  // the game's pointer to the dialog manager (null until the first talk)
dialogskiplogic::Watch g_watch;
dialogskiplogic::LogLimit g_log;
double g_last = 0;
unsigned g_clears = 0;

// The manager sits in a large heap region: a VirtualQuery there costs 0.1-0.5 ms (gearowner::LookupCache), so a range
// found readable is taken as readable for the cache's reuse time; the reads stay under SEH.
bool ManagerReadable(const uint8_t* mgr, double now) {
    static gearowner::LookupCache cache;
    auto v = reinterpret_cast<uintptr_t>(mgr);
    if (cache.Hit(v, kFrameCount + 4, now)) return true;
    if (!memory::Readable(mgr, kFrameCount + 4)) return false;
    cache.Store(v, kFrameCount + 4, now);
    return true;
}
bool ReadManager(const uint8_t* mgr, bool& early, int& frames) {
    __try {
        early = mgr[kEarlyFlag] != 0;
        frames = *reinterpret_cast<const int*>(mgr + kFrameCount);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool ClearFlag(uint8_t* mgr) {
    __try {
        mgr[kEarlyFlag] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnTick() {
    double now = timing::Seconds();
    double dt = now - g_last;
    g_last = now;
    if (dt < 0 || dt > 1.0) dt = 0;  // first frame, or a long stall: count from here
    auto* mgr = static_cast<uint8_t*>(*g_managerRef);
    bool early = false;
    int frames = 0;
    if (!mgr || !ManagerReadable(mgr, now) || !ReadManager(mgr, early, frames)) {
        g_watch = {};
        return;
    }
    if (!g_watch.Step(early, frames, dt)) return;
    if (!ClearFlag(mgr)) return;
    ++g_clears;
    int unlogged = 0;
    if (g_log.Allow(now, unlogged))
        logger::Info("DialogSkip: the dialog manager's early topic wheel flag stayed on after a talk ended (game bug: "
                     "Space wouldn't skip dialogue lines); cleared ({} this session{})",
                     g_clears, unlogged ? std::format(", {} not logged", unlogged) : std::string());
}
}  // namespace

bool EarlyWheel() {
    if (!g_managerRef) return false;
    auto* mgr = static_cast<uint8_t*>(*g_managerRef);
    bool early = false;
    int frames = 0;
    return mgr && ManagerReadable(mgr, timing::Seconds()) && ReadManager(mgr, early, frames) && early && frames > 0;
}

void Install() {
    if (uintptr_t at = memory::Resolve(patches::kDialogManagerRef))
        g_managerRef = reinterpret_cast<void**>(memory::RelTarget(at, 3, 7));
    if (!g_managerRef) {
        logger::Write("DialogSkip: dialog manager not found; the Space line skip fix is off");
        return;
    }
    framelimiter::AddTickListener(&OnTick);
    logger::Write("DialogSkip: on (Space skips dialogue lines again after a talk that ended at its topic choice)");
}
}  // namespace fixes::dialogskip
