#pragma once
// XAudio2 2.7 device-loss deadlock fix, the patch itself (no DS2Fix dependencies, so tools/xaudiorepro can use it):
// replaces CLeapSystem::OnCriticalError in XAudio2_7.dll's vtable with a gated version (xaudiogatelogic.h). Only the
// one XAudio2_7.dll there is (DirectX June 2010, 9.29.1962.0) is patched, after its bytes were checked.
#include <cstdint>

namespace xaudiopatch {
enum class State { NotLoaded, Unknown, Patched, Failed };
// Patches the loaded XAudio2_7.dll if it isn't yet (cheap when it is). Any thread.
State Ensure();
// Reports from the engine: every critical error (hr), and every mixing-thread report skipped by the gate.
struct Counts {
    uint32_t errors = 0, skipped = 0;
    uint32_t lastError = 0;
};
Counts Now();
// What Ensure found wrong with an unknown XAudio2_7.dll (for the log), empty otherwise.
const char* UnknownReason();
}  // namespace xaudiopatch
