#pragma once
#include <string>

namespace fixes::workers {
// Caps the job system's worker threads (one per logical processor minus one) on many-core CPUs. Before WinMain.
void InstallEarly(const std::wstring& gameDir);  // gameDir: the probe flag DS2Fix_workerstest (workers.cpp)
}  // namespace fixes::workers
