#pragma once
// What the game's first frames after a loading screen touch (the "Hitches" research, docs/development.md
// Performance). Inactive unless the flag file DS2Fix_loadfaulttest is in the game folder at launch: then it deletes
// the flag file and, for the next `loads=<n>` loading screens (default 3), records from the last loading frame until
// `frames=<n>` game ticks (default 3) after it:
//   - every page fault of the process (the working set watch: InitializeProcessForWsWatch / GetWsChangesEx, drained
//     about every millisecond by a thread of its own): the code that faulted (function start by the modules' unwind
//     data), the thread, and the memory it touched (its allocation: base, size, private / mapped / image and module);
//   - stack samples of the game thread and the render thread (about every millisecond), as inclusive function counts,
//     so that a fault in a shared routine (memset, the allocator) can be given to its caller;
//   - the per-frame line of diag::perf for those ticks.
// Logs "LoadFaultTest:" lines per load and "LoadFaultTest: RESULT PASS" after the last one (SKIP when no load came
// within `total=<s>` of play, default 900). Diagnostic only: nothing in the game changes.
#include <string>

namespace loadfaulttest {
void Install(const std::wstring& gameDir);  // after fixes::framelimiter
}  // namespace loadfaulttest
