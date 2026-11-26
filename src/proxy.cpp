// Forwards DirectInput8Create to the real system dinput8.dll.
#include <windows.h>
#include <unknwn.h>
#include <string>

#include "input.h"

using DirectInput8Create_t = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);

static DirectInput8Create_t LoadReal() {
    static DirectInput8Create_t real = [] {
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        std::wstring path = std::wstring(sys) + L"\\dinput8.dll";
        HMODULE mod = LoadLibraryW(path.c_str());
        return mod ? reinterpret_cast<DirectInput8Create_t>(GetProcAddress(mod, "DirectInput8Create")) : nullptr;
    }();
    return real;
}

extern "C" HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID riid, LPVOID* out, LPUNKNOWN outer) {
    auto real = LoadReal();
    if (!real) return E_FAIL;
    HRESULT hr = real(inst, ver, riid, out, outer);
    if (SUCCEEDED(hr) && out) input::WrapDirectInput(*out);  // lets the menu block game input
    return hr;
}
