#pragma once

namespace fixes::workers {
// Caps the job system's worker threads (one per logical processor minus one) on many-core CPUs. Before WinMain.
void InstallEarly();
}  // namespace fixes::workers
