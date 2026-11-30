#pragma once
#include <string>

namespace crashlog {
// Logs fatal exceptions (address as Darksiders2.exe+offset, registers) to DS2Fix.log and writes a minidump
// (DS2Fix_crash_<date>_<time>.dmp, the newest 5 kept) next to the game when the process is about to die.
void Install(const std::wstring& gameDir);
}
