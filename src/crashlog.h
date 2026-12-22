#pragma once
#include <string>

namespace crashlog {
// Logs fatal exceptions (address as Darksiders2.exe+offset, registers) to DS2Fix.log and writes a minidump
// (DS2Fix_crash_<date>_<time>.dmp, the newest 5 kept) next to the game when the process is about to die.
void Install(const std::wstring& gameDir);

// Around a DS2Fix call into game code (or the OS) that is guarded by its own __try / __except and may fault on game
// state (a null inside the game's function): the first-chance logger neither logs nor dumps such a fault, its guard
// handles it (a dump costs ~0.2 s, measured in a player's log 2026-12-17: arena path query, 219 ms frame). Nests;
// per thread. Must not wrap anything that is not guarded.
struct ExpectedFault {
    ExpectedFault();
    ~ExpectedFault();
    ExpectedFault(const ExpectedFault&) = delete;
    ExpectedFault& operator=(const ExpectedFault&) = delete;
};
bool InExpectedFault();
}
