#include "dxvktest.h"

#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "config.h"
#include "d3d9hook.h"
#include "fixes/renderer.h"
#include "log.h"

namespace dxvktest {
namespace {
std::wstring g_dxvkDll;
unsigned long long g_frames = 300;
std::atomic<unsigned long long> g_seen{0};
std::atomic<bool> g_done{false};
bool g_dieAtCreate = false, g_dieKill = false, g_expectDx9 = false;
unsigned long long g_dieAtFrame = 0;

void Die(const char* where) {
    logger::Info("DxvkTest: dying on purpose {} ({})", where, g_dieKill ? "TerminateProcess" : "access violation");
    logger::Commit();
    if (g_dieKill) TerminateProcess(GetCurrentProcess(), 1);
    *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(8)) = 1;
}

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// The version resource's ProductName ("DXVK" for DXVK; "Microsoft Windows Operating System" for the system dll).
std::string ProductName(const std::wstring& path) {
    DWORD handle = 0;
    DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (!size) return "no version info";
    std::vector<char> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return "no version info";
    struct Lang { WORD lang, cp; }* langs = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&langs), &len) || len < sizeof(Lang))
        return "no version info";
    wchar_t key[64];
    swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\ProductName", langs[0].lang, langs[0].cp);
    wchar_t* name = nullptr;
    if (!VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&name), &len) || !name) return "no product name";
    return Narrow(name);
}

std::vector<std::wstring> LoadedD3D9() {
    std::vector<std::wstring> out;
    HMODULE mods[1024];
    DWORD bytes = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &bytes)) return out;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < 1024; ++i) {
        wchar_t path[MAX_PATH] = {};
        if (!GetModuleFileNameW(mods[i], path, MAX_PATH)) continue;
        const wchar_t* base = wcsrchr(path, L'\\');
        if (_wcsicmp(base ? base + 1 : path, L"d3d9.dll") == 0) out.push_back(path);
    }
    return out;
}

void Report() {
    auto st = fixes::renderer::GetStatus();
    bool installed = fixes::renderer::DxvkAvailable();
    logger::Info("DxvkTest: renderer asked for {}, DXVK {} ({})", st.askedVulkan ? "Vulkan" : "DirectX9",
                 installed ? "installed" : "not installed", Narrow(g_dxvkDll));
    for (auto& p : LoadedD3D9()) logger::Info("DxvkTest: loaded {} ({})", Narrow(p), ProductName(p));
    std::wstring dev = d3d9hook::DeviceModule();
    long hr = d3d9hook::CreateDeviceResult();
    logger::Info("DxvkTest: device from {} ({}), CreateDevice -> {:#x}", Narrow(dev), dev.empty() ? "" : ProductName(dev),
                 static_cast<uint32_t>(hr));
    logger::Info("DxvkTest: DXVK loaded {}, fell back {}{}", st.dxvkLoaded ? "yes" : "no", st.fellBack ? "yes" : "no",
                 st.reason.empty() ? std::string() : ": " + st.reason);
    auto ps = d3d9hook::GetPresentState();
    unsigned w = 0, h = 0;
    d3d9hook::BackBufferSize(w, h);
    logger::Info("DxvkTest: back buffer {}x{}, {}, swap effect {}, {} back buffer(s), interval {:#x}, presents {}", w, h,
                 ps.windowed ? "windowed" : "fullscreen", ps.swapEffect, ps.backBufferCount, ps.interval, ps.presents);
    // An overlay that copies the device's vtable (RivaTuner) leaves no module to name: then the renderer's own status
    // says which d3d9.dll made the device (DXVK loaded and no fallback = DXVK's).
    bool unknown = dev.empty();
    if (unknown) logger::Info("DxvkTest: the device's vtable is in no module (an overlay's copy?), judged by the renderer's status");
    bool onDxvk = unknown ? st.dxvkLoaded && !st.fellBack : _wcsicmp(dev.c_str(), g_dxvkDll.c_str()) == 0;
    bool wantDxvk = st.askedVulkan && installed && !g_expectDx9;
    bool pass = SUCCEEDED(hr) && (wantDxvk ? onDxvk && !st.fellBack : !onDxvk);
    // DXVK installed and asked for but its device failed: the fallback worked, but the Vulkan path did not.
    logger::Info("DxvkTest: RESULT {} (expected the device from {})", pass ? "PASS" : "FAIL",
                 wantDxvk ? "DXVK" : "the system d3d9.dll");
}

void OnPresent(IDirect3DDevice9*) {
    unsigned long long n = g_seen.fetch_add(1) + 1;
    if (g_dieAtFrame && n == g_dieAtFrame) Die("at a Present");
    if (n < g_frames || g_done.load(std::memory_order_relaxed)) return;
    if (g_done.exchange(true)) return;
    Report();
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_dxvktest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_dxvkDll = gameDir + L"DS2Fix\\dxvk\\d3d9.dll";
    if (const char* s = std::strstr(buf, "frames=")) {
        long long n = std::atoll(s + 7);
        if (n >= 1 && n <= 100000) g_frames = static_cast<unsigned long long>(n);
    }
    if (const char* s = std::strstr(buf, "die=")) {
        g_dieAtCreate = std::strncmp(s + 4, "create", 6) == 0;
        if (!g_dieAtCreate) g_dieAtFrame = static_cast<unsigned long long>(std::max(0ll, std::atoll(s + 4)));
    }
    g_dieKill = std::strstr(buf, "how=kill") != nullptr;
    g_expectDx9 = std::strstr(buf, "expect=DirectX9") != nullptr;
    if (std::strstr(buf, "nogpu=1")) SetEnvironmentVariableW(L"DXVK_FILTER_DEVICE_NAME", L"DS2Fix test: no such card");
    const char* r = std::strstr(buf, "renderer=");
    std::string asked;
    if (r) {
        r += 9;
        if (_strnicmp(r, "Vulkan", 6) == 0) asked = "Vulkan";
        else if (_strnicmp(r, "DirectX9", 8) == 0) asked = "DirectX9";
        if (!asked.empty()) config::SetOverride(L"Graphics", L"Renderer", std::wstring(asked.begin(), asked.end()));
    }
    logger::Info("DxvkTest: active, report after {} frames{}", g_frames,
                 asked.empty() ? std::string() : ", renderer " + asked + " for this session");
    d3d9hook::AddListener(&OnPresent, nullptr);
}

void AtCreate() {
    if (g_dieAtCreate) Die("before DXVK is loaded");
}
}  // namespace dxvktest
