#include "fixes/renderer.h"

#include <windows.h>
#include <d3d9.h>
#include <format>
#include <mutex>

#include "config.h"
#include "d3d9hook.h"
#include "log.h"

namespace fixes::renderer {
namespace {
std::wstring g_dxvkDir;  // <game>\DS2Fix\dxvk\ (with the trailing backslash)
std::mutex g_mutex;
Status g_status;

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

void FallBack(const std::string& why) {
    {
        std::lock_guard lock(g_mutex);
        g_status.fellBack = true;
        g_status.reason = why;
    }
    logger::Warn("Renderer: Vulkan (DXVK) not used, {}; running on DirectX 9", why);
}

void SetEnvIfUnset(const wchar_t* name, const std::wstring& value) {
    if (GetEnvironmentVariableW(name, nullptr, 0) == 0) SetEnvironmentVariableW(name, value.c_str());
}

// d3d9hook asks this for the IDirect3D9 on the game's Direct3DCreate9 call (game thread, not under the loader lock).
IDirect3D9* CreateDxvk(unsigned sdk) {
    std::wstring dll = g_dxvkDir + L"d3d9.dll";
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        FallBack(std::format("{} is missing", Narrow(dll)));
        return nullptr;
    }
    // DXVK reads these when it starts (its config file, where it writes d3d9.log); a value the player set wins.
    SetEnvIfUnset(L"DXVK_CONFIG_FILE", g_dxvkDir + L"dxvk.conf");
    SetEnvIfUnset(L"DXVK_LOG_PATH", g_dxvkDir.substr(0, g_dxvkDir.size() - 1));
    // Full path: loads DXVK's d3d9.dll next to the system one the exe imported (a module of the same name, another
    // file); its own imports are searched from its folder first.
    HMODULE mod = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!mod) {
        FallBack(std::format("{} did not load (error {})", Narrow(dll), GetLastError()));
        return nullptr;
    }
    using Create_t = IDirect3D9*(WINAPI*)(UINT);
    auto create = reinterpret_cast<Create_t>(GetProcAddress(mod, "Direct3DCreate9"));
    if (!create) {
        FallBack("its d3d9.dll has no Direct3DCreate9");
        return nullptr;
    }
    IDirect3D9* d3d = create(sdk);
    if (!d3d) {
        FallBack("its Direct3DCreate9 failed (no Vulkan driver or GPU support?)");
        return nullptr;
    }
    {
        std::lock_guard lock(g_mutex);
        g_status.dxvkLoaded = true;
    }
    logger::Info("Renderer: Vulkan (DXVK) from {}", Narrow(dll));
    return d3d;
}

void OnDeviceFailed(long hr) {
    FallBack(std::format("CreateDevice on DXVK failed ({:#x})", static_cast<uint32_t>(hr)));
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    g_dxvkDir = gameDir + L"DS2Fix\\dxvk\\";
    std::wstring value = config::GetString(L"Graphics", L"Renderer");
    // Default (no value): Vulkan while DXVK is installed.
    bool vulkan = _wcsicmp(value.c_str(), L"Vulkan") == 0 || (value.empty() && DxvkAvailable());
    if (!value.empty() && !vulkan && _wcsicmp(value.c_str(), L"DirectX9") != 0)
        logger::Warn("Renderer: [Graphics] Renderer = {} is not DirectX9 or Vulkan; using DirectX9", Narrow(value));
    g_status.askedVulkan = vulkan;
    logger::Info("Renderer: {}{}", vulkan ? "Vulkan (DXVK)" : "DirectX 9",
                 DxvkAvailable() ? "" : " (DS2Fix\\dxvk\\d3d9.dll not installed)");
    if (vulkan) d3d9hook::SetCreateProvider(&CreateDxvk, &OnDeviceFailed);
}

bool DxvkAvailable() {
    if (g_dxvkDir.empty()) return false;
    return GetFileAttributesW((g_dxvkDir + L"d3d9.dll").c_str()) != INVALID_FILE_ATTRIBUTES;
}

Status GetStatus() {
    std::lock_guard lock(g_mutex);
    return g_status;
}
}  // namespace fixes::renderer
