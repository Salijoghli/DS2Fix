// Reproduces XAudio2 2.7's device-loss deadlock with the real XAudio2_7.dll (no game needed), with and without the
// fix (src/xaudiopatch.cpp). Usage: xaudiorepro [fix]. Exit 0 = no hang, 1 = hung (deadlock), 2 = can't run here
// (no XAudio2 2.7 / no playback device / unknown XAudio2_7.dll). Silent: the engine plays nothing.
//
// The game's hang (issue #1): Windows' audio session reported the device gone (OnSessionDisconnected on a thread pool
// thread -> CLeapSystem::OnCriticalError -> StopGraph, waiting for the mixing thread with the engine lock held) while
// the mixing thread's own pass failed, so its exit report blocked on that lock. Here: the mixing thread's renderer
// call (CEngineRendererConnection::QueuedFrames, vtable slot RVA 0x22830) is held, a second thread makes the session's
// report through the engine callback, and then the held call returns AUDCLNT_E_DEVICE_INVALIDATED.
#include <windows.h>
#include <objbase.h>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "xaudiopatch.h"

namespace {
constexpr CLSID kClsidXAudio2_7 = {0x5a508685, 0xa254, 0x4fba, {0x9b, 0x82, 0x9a, 0x24, 0xb0, 0x03, 0x06, 0xaf}};
constexpr IID kIidXAudio2_7 = {0x8bcf1f58, 0x9fe7, 0x4583, {0x8a, 0xc6, 0xe2, 0xad, 0xc4, 0x65, 0xc8, 0xbb}};
constexpr HRESULT kDeviceInvalidated = static_cast<HRESULT>(0x88890004);
constexpr uintptr_t kQueuedFramesSlot = 0x22830, kPassStartSlot = 0x224D8;

using QueuedFrames_t = HRESULT(__fastcall*)(void*, UINT32*);
using PassStart_t = void(__fastcall*)(void*);
QueuedFrames_t g_queued;
PassStart_t g_passStart;
std::atomic<void*> g_callback{nullptr};
std::atomic<bool> g_armed{false};
HANDLE g_inQueued, g_go;

HRESULT __fastcall QueuedHook(void* self, UINT32* out) {
    if (g_armed.exchange(false)) {
        SetEvent(g_inQueued);
        WaitForSingleObject(g_go, INFINITE);
        return kDeviceInvalidated;
    }
    return g_queued(self, out);
}
void __fastcall PassStartHook(void* self) {
    g_callback = self;
    g_passStart(self);
}

void* Swap(uint8_t* base, uintptr_t slot, void* with) {
    auto** p = reinterpret_cast<void**>(base + slot);
    DWORD old;
    VirtualProtect(p, sizeof(void*), PAGE_READWRITE, &old);
    void* was = *p;
    *p = with;
    VirtualProtect(p, sizeof(void*), old, &old);
    return was;
}

DWORD WINAPI SessionReport(void* cb) {  // what CEngineRendererConnection::OnSessionDisconnected does
    auto fn = reinterpret_cast<void(__fastcall*)(void*, HRESULT)>((*static_cast<void***>(cb))[2]);
    fn(cb, kDeviceInvalidated);
    return 0;
}

template <class T>
T Method(void* obj, int slot) {
    return reinterpret_cast<T>((*static_cast<void***>(obj))[slot]);
}
}  // namespace

int main(int argc, char** argv) {
    bool fix = argc > 1 && std::strcmp(argv[1], "fix") == 0;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    void* xa = nullptr;
    if (FAILED(CoCreateInstance(kClsidXAudio2_7, nullptr, CLSCTX_INPROC_SERVER, kIidXAudio2_7, &xa)) || !xa) {
        std::puts("SKIP: XAudio2 2.7 not installed");
        return 2;
    }
    if (FAILED(Method<HRESULT(__stdcall*)(void*, UINT32, UINT32)>(xa, 5)(xa, 0, 0xFFFFFFFF))) {  // Initialize
        std::puts("SKIP: XAudio2 Initialize failed");
        return 2;
    }
    auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"XAudio2_7.dll"));
    if (fix) {
        xaudiopatch::State s = xaudiopatch::Ensure();
        if (s != xaudiopatch::State::Patched) {
            std::printf("SKIP: patch not applied (%s)\n", xaudiopatch::UnknownReason());
            return 2;
        }
    }
    g_inQueued = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_go = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_queued = reinterpret_cast<QueuedFrames_t>(Swap(base, kQueuedFramesSlot, reinterpret_cast<void*>(&QueuedHook)));
    g_passStart = reinterpret_cast<PassStart_t>(Swap(base, kPassStartSlot, reinterpret_cast<void*>(&PassStartHook)));
    void* master = nullptr;  // CreateMasteringVoice(&voice, channels, rate, flags, device, effects): starts the graph
    if (FAILED(Method<HRESULT(__stdcall*)(void*, void**, UINT32, UINT32, UINT32, UINT32, void*)>(xa, 10)(
            xa, &master, 0, 0, 0, 0, nullptr))) {
        std::puts("SKIP: no playback device (CreateMasteringVoice failed)");
        return 2;
    }
    for (int i = 0; i < 200 && !g_callback; ++i) Sleep(10);
    if (!g_callback) {
        std::puts("SKIP: the mixing thread never ran a pass");
        return 2;
    }
    g_armed = true;
    if (WaitForSingleObject(g_inQueued, 3000) != WAIT_OBJECT_0) {
        std::puts("SKIP: the mixing thread didn't reach its renderer call");
        return 2;
    }
    HANDLE session = CreateThread(nullptr, 0, &SessionReport, g_callback.load(), 0, nullptr);
    Sleep(300);       // the session report holds the engine lock and waits for the mixing thread
    SetEvent(g_go);   // the mixing thread's pass fails: it reports on its way out
    DWORD w = WaitForSingleObject(session, 5000);
    xaudiopatch::Counts c = xaudiopatch::Now();
    if (w != WAIT_OBJECT_0) {
        std::printf("HANG: the session report never returned (XAudio2 deadlock)%s\n", fix ? " WITH the fix" : "");
        std::fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 1);  // the engine's threads are stuck: no clean shutdown
    }
    std::printf("OK: no hang%s (errors %u, mixing-thread reports skipped %u)\n", fix ? " with the fix" : "", c.errors,
                c.skipped);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 0);  // the engine is dead after the error: skip its teardown
    return 0;
}
