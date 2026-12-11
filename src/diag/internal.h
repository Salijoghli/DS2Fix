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
}  // namespace diag
