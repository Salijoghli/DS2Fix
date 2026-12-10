// Job worker count on many-core CPUs (known bug #72: low FPS, better with `start /affinity 3`).
//
// The engine's ThreadSystem (init 0x1400C3634, from WinMain at 0x1400A2CE0) starts one worker thread
// ("ThreadSystem::Worker%d") per logical processor minus one. The count comes from the platform object's
// processor count (vtable slot +0x20, 0x1409E2208: GetSystemInfo().dwNumberOfProcessors; the vtable is put in
// place at 0x14074F876). The workers share one job queue guarded by a spin lock that backs off with `pause` and
// then Sleep(0) (worker loop 0x1400C3204), so on a 16-32 thread CPU dozens of threads fight over that lock every
// job, and the game thread waits on them. The game was made for 4-8 hardware threads.
//
// DS2Fix replaces that vtable slot (a pointer in .rdata, before WinMain runs) with one that reports at most
// kMaxProcessors, so the ThreadSystem starts at most kMaxProcessors - 1 workers. Nothing else changes: the same
// code runs as on an 8-thread CPU. Logs once when it caps.
//
// Measurement probe: a flag file DS2Fix_workerstest with `cap=<n>` (2..8) caps the job system at n processors for that
// launch (n - 1 workers), to measure the game tick with fewer workers (docs/development.md, CPU per thread). The flag
// file is deleted when read.

#include "fixes/workers.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smallfixlogic.h"

namespace fixes::workers {
namespace {
constexpr DWORD kMaxProcessors = smallfix::kMaxProcessors;
DWORD g_cap = kMaxProcessors;  // the probe's cap
constexpr int kCountSlot = 0x20 / 8;

int __fastcall ProcessorCount(void*) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    DWORD n = si.dwNumberOfProcessors;
    DWORD c = smallfix::CappedProcessors(n, g_cap);
    if (c == n) return static_cast<int>(n);
    static LONG logged = 0;
    if (!InterlockedExchange(&logged, 1))
        logger::Info("Workers: {} logical processors, job system capped at {} (so {} worker threads)", n, c, c - 1);
    return static_cast<int>(c);
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_workerstest";
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        char buf[128]{};
        size_t got = std::fread(buf, 1, sizeof buf - 1, f);
        buf[got] = 0;
        std::fclose(f);
        DeleteFileW(flag.c_str());
        if (const char* c = std::strstr(buf, "cap=")) g_cap = smallfix::CappedProcessors(64, static_cast<uint32_t>(std::atoi(c + 4)));
        logger::Info("Workers: test cap {} processors (DS2Fix_workerstest)", g_cap);
    }
    uintptr_t at = memory::Resolve(patches::kPlatformVtable);
    if (!at) {
        logger::Write("Workers: NOT applied (platform vtable not found)");
        return;
    }
    auto** vt = reinterpret_cast<void**>(memory::RelTarget(at, 3, 7));
    // The slot must hold the game's processor count (sub rsp,58h; lea rcx,[rsp+20h]; call [GetSystemInfo]).
    static const uint8_t kExpect[] = {0x48, 0x83, 0xEC, 0x58, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xFF, 0x15};
    if (!vt[kCountSlot] || std::memcmp(vt[kCountSlot], kExpect, sizeof(kExpect)) != 0) {
        logger::Write("Workers: NOT applied (processor count slot differs)");
        return;
    }
    DWORD old;
    if (!VirtualProtect(&vt[kCountSlot], sizeof(void*), PAGE_READWRITE, &old)) return;
    vt[kCountSlot] = reinterpret_cast<void*>(&ProcessorCount);
    VirtualProtect(&vt[kCountSlot], sizeof(void*), old, &old);
    logger::Info("Workers: job system uses at most {} logical processors", g_cap);
}
}  // namespace fixes::workers
