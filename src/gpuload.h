#pragma once
// GPU busy % for test probes (cputest, stilltest): NVIDIA's management library (nvml.dll, installed with the driver),
// loaded on first use; -1 when there is none (other GPUs, no driver). The figure is the driver's: the share of its
// last sample period (1/6 s to 1 s) in which a kernel ran on the GPU.

#include <windows.h>

namespace gpuload {
namespace detail {
struct Util {
    unsigned int gpu, memory;
};
using Init = int(__cdecl*)();
using Handle = int(__cdecl*)(unsigned int, void**);
using UtilFn = int(__cdecl*)(void*, Util*);
inline UtilFn g_util = nullptr;
inline void* g_dev = nullptr;
inline bool g_tried = false;
}  // namespace detail

inline bool Available() {
    using namespace detail;
    if (!g_tried) {
        g_tried = true;
        if (HMODULE m = LoadLibraryW(L"nvml.dll")) {
            auto init = reinterpret_cast<Init>(GetProcAddress(m, "nvmlInit_v2"));
            auto handle = reinterpret_cast<Handle>(GetProcAddress(m, "nvmlDeviceGetHandleByIndex_v2"));
            auto util = reinterpret_cast<UtilFn>(GetProcAddress(m, "nvmlDeviceGetUtilizationRates"));
            if (init && handle && util && init() == 0 && handle(0, &g_dev) == 0) g_util = util;
        }
    }
    return g_util != nullptr;
}
// One thread only (the probe's own).
inline int Load() {
    using namespace detail;
    Util u{};
    return Available() && g_util(g_dev, &u) == 0 ? static_cast<int>(u.gpu) : -1;
}
}  // namespace gpuload
