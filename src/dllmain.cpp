#include <windows.h>
#include <string>

#include "config.h"
#include "crashlog.h"
#include "fixes/borderless.h"
#include "fixes/damagenumbers.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/introvideos.h"
#include "fixes/worldmap.h"
#include "log.h"

static std::wstring GameDir(HMODULE self) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring s(path);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}

static std::wstring g_dir;

// Code hooks (safetyhook allocates trampolines and suspends threads) run off the loader lock.
static DWORD WINAPI InitHooks(LPVOID) {
    crashlog::Install(g_dir);
    fixes::worldmap::Install();
    fixes::damagenumbers::Install();
    fixes::framelimiter::Install();
    fixes::introvideos::InstallHooks();
    fixes::fov::Install();
    fixes::hud::Install();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        g_dir = GameDir(module);
        logger::Init(g_dir + L"DS2Fix.log");
        config::Init(g_dir + L"DS2Fix.ini");
        logger::Info("DS2Fix loaded");

        // Import-table hooks must be in place before the game creates its window, D3D9 device and first video, so they're
        // installed here, synchronously. They only rewrite pointers, which is safe under the loader lock.
        fixes::borderless::Install();
        fixes::introvideos::InstallEarly();

        if (HANDLE t = CreateThread(nullptr, 0, InitHooks, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
