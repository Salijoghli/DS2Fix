#pragma once
// Shared between the diagnostics files (not for other modules).
#include <windows.h>

#include <string>
#include <vector>

#include "diaglogic.h"

namespace diag {
std::string Utf8(const std::wstring& w);
diaglogic::DateTime Now();
// Lines found after the header (Direct3D adapter, modules) for the report's summary.
void AddLateInfo(const std::string& line);
std::vector<std::string> LateInfo();
// Run time so far, "1 h 05 min" / "3 min 20 s".
std::string RunTime();
// Non-system modules in the process, "name (folder)" with notable ones marked (overlays, injectors).
std::vector<std::string> ModuleList(bool& anyNotable);
// The report's "Other software in the game" block (software.cpp; reads files, slow-ish: the export's worker thread).
std::vector<std::string> OtherSoftwareLines();
// The game's options file path ("" if none).
std::wstring OptionsFilePath();

// The watchdog's stack capture (monitor.cpp), shared with the stall sampler (stall.cpp). The main thread (the one
// running the frame loop; nullptr / 0 before it is known): a handle with suspend / context access, and its id.
HANDLE MainThread();
DWORD MainThreadId();
// Suspends `th` only while its registers and the top of its stack (up to `maxWords` 8-byte words from rsp) are copied:
// no heap, no locks in between. False if it can't be read.
bool CopyThread(HANDLE th, CONTEXT& ctx, uint64_t* stack, size_t maxWords, size_t& words);
// The bytes before `ret` are a call instruction: `ret` is a return address, not some other value on the stack.
bool AfterCall(uintptr_t ret);
}  // namespace diag
