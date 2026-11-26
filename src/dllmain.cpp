#include <windows.h>
#include <string>

#include "config.h"
#include "crashlog.h"
#include "fixes/damagenumbers.h"
#include "fixes/framelimiter.h"
#include "fixes/worldmap.h"
#include "log.h"

static std::wstring GameDir(HMODULE self) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring s(path);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}

static DWORD WINAPI Init(LPVOID self) {
    auto dir = GameDir(static_cast<HMODULE>(self));
    logger::Init(dir + L"DS2Fix.log");
    config::Init(dir + L"DS2Fix.ini");
    logger::Info("DS2Fix loaded");

    crashlog::Install(dir);
    fixes::worldmap::Install();
    fixes::damagenumbers::Install();
    fixes::framelimiter::Install();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        // The exe isn't packed and code is static, so installing hooks on a worker thread is safe.
        if (HANDLE t = CreateThread(nullptr, 0, Init, module, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
