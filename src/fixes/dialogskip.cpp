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

void OnTick() {
    double now = timing::Seconds();
    double dt = now - g_last;
    g_last = now;
    if (dt < 0 || dt > 1.0) dt = 0;  // first frame, or a long stall: count from here
    auto* mgr = static_cast<uint8_t*>(*g_managerRef);
    if (!mgr || !memory::Readable(mgr, kFrameCount + 4)) {
        g_watch = {};
        return;
    }
    bool early = mgr[kEarlyFlag] != 0;
    int frames = *reinterpret_cast<const int*>(mgr + kFrameCount);
    if (!g_watch.Step(early, frames, dt)) return;
    mgr[kEarlyFlag] = 0;
    ++g_clears;
    int unlogged = 0;
    if (g_log.Allow(now, unlogged))
        logger::Info("DialogSkip: the dialog manager's early topic wheel flag stayed on after a talk ended (game bug: "
                     "Space wouldn't skip dialogue lines); cleared ({} this session{})",
                     g_clears, unlogged ? std::format(", {} not logged", unlogged) : std::string());
}
}  // namespace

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
