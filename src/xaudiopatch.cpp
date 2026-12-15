#include "xaudiopatch.h"

#include <windows.h>
#include <atomic>
#include <cstring>

#include "xaudiogatelogic.h"

// XAudio2_7.dll (DirectX SDK June 2010, file version 9.29.1962.0, the only one there is), names from Microsoft's
// public symbols:
//   CLeapSystem's engine callback vtable at RVA 0x224D8: OnProcessingPassStart 0x2EB30, OnProcessingPassEnd 0x2EB58,
//   OnCriticalError 0x2EB80 (slot 0x224E8). OnCriticalError(this, hr): takes the engine lock (this+0x80, vtbl +0x10),
//   stores hr once (this+0xB8), and when the graph runs (this+0x78) and the caller isn't the mixing thread (thread id
//   at [this+0xC8]+0x18, CGraphManager) calls StopGraph, which takes the graph lock, sets the stop event and waits
//   (INFINITE) for the mixing thread to exit; then it calls the engine callbacks (Wwise) and unlocks.
//   Callers: CEngineRendererConnection::OnSessionDisconnected (0x335D0, Windows' audio session thread pool) and
//   CGraphManager::ThreadProc (0x321F8) on its way out after a failed pass (0x32908).
namespace xaudiopatch {
namespace {
constexpr DWORD kTimeStamp = 0x4C0643CC, kImageSize = 0x8B000;
constexpr uintptr_t kSlot = 0x224E8, kTarget = 0x2EB80, kPassStartSlot = 0x224D8, kPassStart = 0x2EB30;
constexpr size_t kMixerOfs = 0xC8, kMixerTid = 0x18, kRunningOfs = 0x78;
// OnCriticalError up to its thread id compare (no relocations in it).
constexpr uint8_t kBody[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24,
                             0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0x80, 0x00, 0x00, 0x00, 0x48,
                             0x8B, 0xF9, 0x48, 0x83, 0xE9, 0x80, 0x8B, 0xEA, 0xFF, 0x50, 0x10, 0x33, 0xC0, 0xF0,
                             0x0F, 0xB1, 0xAF, 0xB8, 0x00, 0x00, 0x00, 0x85, 0xC0, 0x78, 0x4C, 0x83, 0x7F, 0x78,
                             0x00, 0x74, 0x2D, 0x48, 0x8B, 0x87, 0xC8, 0x00, 0x00, 0x00, 0x8B, 0x58, 0x18};

using OnCriticalError_t = void(__fastcall*)(void*, HRESULT);
std::atomic<OnCriticalError_t> g_orig{nullptr};
std::atomic<HMODULE> g_patched{nullptr};
std::atomic<uint32_t> g_errors{0}, g_skipped{0}, g_lastError{0};
const char* g_unknown = "";
xaudiogate::Gate g_gate;

DWORD MixerThread(void* self) {
    auto* p = static_cast<uint8_t*>(self);
    if (*reinterpret_cast<const uint32_t*>(p + kRunningOfs) == 0) return 0;  // no graph: the original won't wait
    auto* mixer = *reinterpret_cast<uint8_t* const*>(p + kMixerOfs);
    return mixer ? *reinterpret_cast<const DWORD*>(mixer + kMixerTid) : 0;
}

void __fastcall OnCriticalErrorHook(void* self, HRESULT hr) {
    OnCriticalError_t orig = g_orig.load();
    g_errors.fetch_add(1);
    g_lastError = static_cast<uint32_t>(hr);
    DWORD mixer = MixerThread(self);
    if (!mixer) return orig(self, hr);
    // Skipped: the other report stops the graph and waits for this (the mixing) thread to exit.
    if (!xaudiogate::Report(g_gate, self, GetCurrentThreadId() == mixer, [&] { orig(self, hr); }, [] { Sleep(1); }))
        g_skipped.fetch_add(1);
}
}  // namespace

State Ensure() {
    HMODULE m = GetModuleHandleW(L"XAudio2_7.dll");
    if (!m) return State::NotLoaded;
    auto* base = reinterpret_cast<uint8_t*>(m);
    // Checked on every call (cheap): a DLL unloaded and loaded again, at the same base or not, has its own vtable.
    if (g_patched.load() == m && *reinterpret_cast<void**>(base + kSlot) == reinterpret_cast<void*>(&OnCriticalErrorHook))
        return State::Patched;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != kTimeStamp || nt->OptionalHeader.SizeOfImage != kImageSize) {
        g_unknown = "another build of XAudio2_7.dll";
        return State::Unknown;
    }
    auto** slot = reinterpret_cast<void**>(base + kSlot);
    void* target = base + kTarget;
    if (*reinterpret_cast<void**>(base + kPassStartSlot) != base + kPassStart ||
        std::memcmp(target, kBody, sizeof kBody) != 0) {
        g_unknown = "XAudio2_7.dll code not as expected";
        return State::Unknown;
    }
    if (*slot == reinterpret_cast<void*>(&OnCriticalErrorHook)) {
        g_patched = m;
        return State::Patched;
    }
    if (*slot != target) {
        g_unknown = "OnCriticalError already replaced by another module";
        return State::Unknown;
    }
    g_orig = reinterpret_cast<OnCriticalError_t>(target);
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return State::Failed;
    *slot = reinterpret_cast<void*>(&OnCriticalErrorHook);
    VirtualProtect(slot, sizeof(void*), old, &old);
    g_patched = m;
    return State::Patched;
}

Counts Now() { return {g_errors.load(), g_skipped.load(), g_lastError.load()}; }
const char* UnknownReason() { return g_unknown; }
}  // namespace xaudiopatch
