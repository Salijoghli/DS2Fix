#include "input.h"

#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <cstdlib>
#include <format>
#include <string>
#include <cstring>
#include <vector>
#include <dinput.h>
#include <xinput.h>

#include "config.h"
#include "fixes/borderless.h"
#include "fixes/framelimiter.h"
#include "gamepromptslogic.h"
#include "inputlatchlogic.h"
#include "iat.h"
#include "log.h"
#include "memory.h"
#include "padcache.h"
#include "padglyphs.h"
#include "patches.h"
#include "testinput.h"

namespace input {
namespace {
std::atomic<bool> g_blocked{false};
void* g_mouseDevice = nullptr;  // the DirectInput device created with GUID_SysMouse
// GUID_SysMouse (normally from dxguid.lib)
constexpr GUID kSysMouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
std::atomic<long> g_dx{0}, g_dy{0}, g_wheel{0};
std::atomic<bool> g_btn[3];

using CreateDevice_t = HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, void*);
using GetDeviceState_t = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
using GetDeviceData_t = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, DIDEVICEOBJECTDATA*, DWORD*, DWORD);
using XInputGetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using XInputGetCapabilities_t = DWORD(WINAPI*)(DWORD, DWORD, XINPUT_CAPABILITIES*);
using XInputSetState_t = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);

CreateDevice_t g_CreateDevice;
GetDeviceState_t g_GetDeviceState;
GetDeviceData_t g_GetDeviceData;
XInputGetState_t g_XInputGetState;
XInputGetCapabilities_t g_XInputGetCapabilities;
XInputSetState_t g_XInputSetState;

// Last device used (PadUsedLast); mouse movement since the pad was last used (raw counts).
std::atomic<bool> g_padLast{false};
std::atomic<long> g_mouseSincePad{0};
std::atomic<bool> g_devicesChanged{true};  // look for a PlayStation pad again

void NotePad(const XINPUT_GAMEPAD& g) {
    if (!padglyphs::PadActive(g)) return;
    g_mouseSincePad.store(0, std::memory_order_relaxed);
    g_padLast.store(true, std::memory_order_relaxed);
}

// The game window's raw keyboard / mouse event (before any filter or blocking changes it).
void NoteKeyboardMouse(const RAWINPUT* in) {
    if (in->header.dwType == RIM_TYPEKEYBOARD) {
        const auto& k = in->data.keyboard;
        if (!(k.Flags & RI_KEY_BREAK) && k.VKey > 0 && k.VKey < 0xFF) g_padLast.store(false, std::memory_order_relaxed);
    } else if (in->header.dwType == RIM_TYPEMOUSE) {
        const auto& m = in->data.mouse;
        constexpr USHORT kDowns = RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_DOWN |
                                  RI_MOUSE_BUTTON_4_DOWN | RI_MOUSE_BUTTON_5_DOWN | RI_MOUSE_WHEEL;
        long moved = 0;
        if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) moved = std::labs(m.lLastX) + std::labs(m.lLastY);
        if ((m.usButtonFlags & kDowns) ||
            (moved && g_mouseSincePad.fetch_add(moved, std::memory_order_relaxed) + moved >= padglyphs::kMouseSwitch))
            g_padLast.store(false, std::memory_order_relaxed);
    }
}

// When the game was last seen not active (HotkeysAllowed): every GameActive check notes it; a gap of more than 0.25 s
// between checks counts as possibly away too (nothing checked while the game wasn't running its frames).
std::atomic<ULONGLONG> g_lastInactive{0}, g_lastCheck{0};

// True while one of the game's windows is the active (foreground) window for real: only then may real keyboard, mouse
// and pad input reach the game.
bool Foreground() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// The game takes input now: its window is the active window, or this is a test session (testinput.h: probes and the
// session tools drive it, also from the background).
bool GameActive() {
    bool active = Foreground() || testinput::Active();
    ULONGLONG now = GetTickCount64();
    if (!active || now - g_lastCheck.exchange(now) > 250) g_lastInactive = now;
    return active;
}

// vtable slots: IDirectInput8 CreateDevice = 3; IDirectInputDevice8 GetDeviceState = 9, GetDeviceData = 10
void* SwapVtable(void* object, int slot, void* replacement) {
    void** vtbl = *reinterpret_cast<void***>(object);
    void* original = vtbl[slot];
    if (original == replacement) return nullptr;
    DWORD old;
    VirtualProtect(&vtbl[slot], sizeof(void*), PAGE_READWRITE, &old);
    vtbl[slot] = replacement;
    VirtualProtect(&vtbl[slot], sizeof(void*), old, &old);
    return original;
}

HRESULT STDMETHODCALLTYPE HookGetDeviceState(void* dev, DWORD size, void* data) {
    HRESULT hr = g_GetDeviceState(dev, size, data);
    if (data && !Foreground()) {  // another window is active: nothing pressed (the game's pads are foreground-only anyway)
        std::memset(data, 0, size);
        return hr;
    }
    if (g_blocked && data) {
        if (SUCCEEDED(hr) && dev == g_mouseDevice && size >= sizeof(DIMOUSESTATE)) {
            auto* m = static_cast<DIMOUSESTATE*>(data);
            g_dx += m->lX;
            g_dy += m->lY;
            g_wheel += m->lZ;
            for (int i = 0; i < 3; ++i) g_btn[i] = (m->rgbButtons[i] & 0x80) != 0;
        }
        std::memset(data, 0, size);  // nothing pressed, no movement
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookGetDeviceData(void* dev, DWORD objSize, DIDEVICEOBJECTDATA* buf, DWORD* inOut, DWORD flags) {
    HRESULT hr = g_GetDeviceData(dev, objSize, buf, inOut, flags);  // still drain the buffer
    if (g_blocked && inOut) {
        if (SUCCEEDED(hr) && dev == g_mouseDevice && buf && !(flags & DIGDD_PEEK)) {
            for (DWORD i = 0; i < *inOut; ++i) {
                auto& e = *reinterpret_cast<DIDEVICEOBJECTDATA*>(reinterpret_cast<uint8_t*>(buf) + i * objSize);
                if (e.dwOfs == DIMOFS_X) g_dx += static_cast<LONG>(e.dwData);
                else if (e.dwOfs == DIMOFS_Y) g_dy += static_cast<LONG>(e.dwData);
                else if (e.dwOfs == DIMOFS_Z) g_wheel += static_cast<LONG>(e.dwData);
                else if (e.dwOfs >= DIMOFS_BUTTON0 && e.dwOfs <= DIMOFS_BUTTON2) g_btn[e.dwOfs - DIMOFS_BUTTON0] = (e.dwData & 0x80) != 0;
            }
        }
        *inOut = 0;
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDevice(void* di, REFGUID guid, void** out, void* outer) {
    HRESULT hr = g_CreateDevice(di, guid, out, outer);
    if (SUCCEEDED(hr) && out && *out && IsEqualGUID(guid, kSysMouse)) g_mouseDevice = *out;
    if (SUCCEEDED(hr) && out && *out) {
        // All DirectInput devices share one vtable, so hooking the first covers keyboard, mouse and pads.
        if (auto o = SwapVtable(*out, 9, reinterpret_cast<void*>(&HookGetDeviceState)))
            g_GetDeviceState = reinterpret_cast<GetDeviceState_t>(o);
        if (auto o = SwapVtable(*out, 10, reinterpret_cast<void*>(&HookGetDeviceData)))
            g_GetDeviceData = reinterpret_cast<GetDeviceData_t>(o);
    }
    return hr;
}

// The game reads mouse and keyboard through Raw Input (RegisterRawInputDevices + GetRawInputData on WM_INPUT).
// While blocked we take the mouse for the menu and blank the event for the game. Key-up / button-up events
// still pass, so a key held when the menu opened can't get stuck down in the game.
using GetRawInputData_t = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
GetRawInputData_t g_GetRawInputData;

std::atomic<long> g_totalX{0}, g_totalY{0}, g_totalWheel{0};
void (*g_keyFilters[32])(RAWKEYBOARD&) = {};
void (*g_padFilters[16])(DWORD, WORD&) = {};
void (*g_padStateFilters[4])(DWORD, XINPUT_GAMEPAD&) = {};
void (*g_mouseFilters[8])(RAWMOUSE&) = {};

using RegisterRawInputDevices_t = BOOL(WINAPI*)(PCRAWINPUTDEVICE, UINT, UINT);
RegisterRawInputDevices_t g_RegisterRawInputDevices;

// The game registers keyboard and mouse with RIDEV_NOHOTKEYS (Windows key disabled while it has focus) and
// RIDEV_INPUTSINK (input keeps arriving while another window has focus). DS2Fix clears NOHOTKEYS, so the Windows
// key works, and INPUTSINK, so no input reaches the game while another window is active. Nothing needs those
// background events: the game's WM_INPUT handler (0x1400A1CD7) skips them unless its window is the foreground
// window, and it clears its key state when it loses focus (WM_KILLFOCUS / WM_ACTIVATE -> 0x1407452B0), so no key
// stays held. A key still held when the game becomes active again arrives with the keyboard's auto-repeat.
BOOL WINAPI HookRegisterRawInputDevices(PCRAWINPUTDEVICE devices, UINT count, UINT size) {
    RAWINPUTDEVICE copy[8];
    if (!devices || count == 0 || count > 8 || size != sizeof(RAWINPUTDEVICE))
        return g_RegisterRawInputDevices(devices, count, size);
    for (UINT i = 0; i < count; ++i) {
        copy[i] = devices[i];
        logger::Info("Input: game registers raw input usage {:#x}/{:#x}, flags {:#x}", devices[i].usUsagePage,
                     devices[i].usUsage, devices[i].dwFlags);
        copy[i].dwFlags &= ~static_cast<DWORD>(RIDEV_NOHOTKEYS | RIDEV_INPUTSINK | RIDEV_EXINPUTSINK);
    }
    return g_RegisterRawInputDevices(copy, count, size);
}

// Removes presses, movement and the wheel from a raw input event, keeping releases (so nothing stays held).
void KeepReleasesOnly(RAWINPUT* in) {
    if (in->header.dwType == RIM_TYPEMOUSE) {
        auto& m = in->data.mouse;
        m.lLastX = m.lLastY = 0;
        m.usButtonFlags &= RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP |
                           RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP;
        m.usButtonData = 0;
    } else if (in->header.dwType == RIM_TYPEKEYBOARD) {
        auto& k = in->data.keyboard;
        if (!(k.Flags & RI_KEY_BREAK)) {
            k.VKey = 0xFF;
            k.MakeCode = 0;
        }
    }
}

// Test session: the first few real keyboard / mouse events the game window gets (the user's own input; none should
// come while the game is in the background), so a test log shows whether any did.
std::atomic<int> g_realInTest{0};
void NoteRealInTest(const RAWINPUT* in) {
    int n = g_realInTest.fetch_add(1);
    if (n >= 3) return;
    bool kb = in->header.dwType == RIM_TYPEKEYBOARD;
    logger::Info("Input: (test session) real {} event #{} reached the game window ({}; game window active: {}){}",
                 kb ? "keyboard" : "mouse", n + 1,
                 kb ? std::format("key {:#x}", in->data.keyboard.VKey)
                    : std::format("move {},{} buttons {:#x}", in->data.mouse.lLastX, in->data.mouse.lLastY,
                                  in->data.mouse.usButtonFlags),
                 Foreground() ? "yes" : "no", n == 2 ? "; no more of these lines" : "");
}

UINT FilterRawInput(HRAWINPUT h, UINT cmd, LPVOID data, PUINT size, UINT header) {
    bool test = testinput::IsFake(h);  // an event of the test input layer (test session): honoured in the background
    UINT r = test ? testinput::FakeRawData(h, cmd, data, size, header) : g_GetRawInputData(h, cmd, data, size, header);
    if (cmd != RID_INPUT || !data || r == static_cast<UINT>(-1)) return r;
    auto* in = static_cast<RAWINPUT*>(data);
    if (!test && testinput::Active()) NoteRealInTest(in);
    if (!test && !Foreground()) {  // input for another window (shouldn't arrive without INPUTSINK): only releases
        KeepReleasesOnly(in);
        if (in->header.dwType == RIM_TYPEKEYBOARD && (in->data.keyboard.Flags & RI_KEY_BREAK))
            for (auto fn : g_keyFilters)  // releases still pass the filters (a remapped key must be released too)
                if (fn) fn(in->data.keyboard);
        return r;
    }
    NoteKeyboardMouse(in);
    if (in->header.dwType == RIM_TYPEMOUSE && !(in->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
        g_totalX += in->data.mouse.lLastX;
        g_totalY += in->data.mouse.lLastY;
    }
    if (in->header.dwType == RIM_TYPEMOUSE && (in->data.mouse.usButtonFlags & RI_MOUSE_WHEEL))
        g_totalWheel += static_cast<SHORT>(in->data.mouse.usButtonData);
    // Releases go through the filters even while blocked, so a filter that remapped a key's press also remaps its
    // release (a press remapped before the DS2Fix menu opened can't stay held in the game).
    if (in->header.dwType == RIM_TYPEKEYBOARD && (!g_blocked || (in->data.keyboard.Flags & RI_KEY_BREAK)))
        for (auto fn : g_keyFilters)
            if (fn) fn(in->data.keyboard);
    if (in->header.dwType == RIM_TYPEMOUSE && !g_blocked)
        for (auto fn : g_mouseFilters)
            if (fn) fn(in->data.mouse);
    if (!g_blocked) return r;
    if (in->header.dwType == RIM_TYPEMOUSE) {
        auto& m = in->data.mouse;
        if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            g_dx += m.lLastX;
            g_dy += m.lLastY;
        }
        USHORT f = m.usButtonFlags;
        if (f & RI_MOUSE_LEFT_BUTTON_DOWN) g_btn[0] = true;
        if (f & RI_MOUSE_LEFT_BUTTON_UP) g_btn[0] = false;
        if (f & RI_MOUSE_RIGHT_BUTTON_DOWN) g_btn[1] = true;
        if (f & RI_MOUSE_RIGHT_BUTTON_UP) g_btn[1] = false;
        if (f & RI_MOUSE_MIDDLE_BUTTON_DOWN) g_btn[2] = true;
        if (f & RI_MOUSE_MIDDLE_BUTTON_UP) g_btn[2] = false;
        if (f & RI_MOUSE_WHEEL) g_wheel += static_cast<SHORT>(m.usButtonData);
        m.lLastX = m.lLastY = 0;
        m.usButtonFlags = f & (RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP |
                               RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP);  // keep releases only
        m.usButtonData = 0;
    } else if (in->header.dwType == RIM_TYPEKEYBOARD) {
        auto& k = in->data.keyboard;
        if (!(k.Flags & RI_KEY_BREAK)) {  // key down: hide it from the game
            k.VKey = 0xFF;
            k.MakeCode = 0;
        }
    }
    return r;
}

// ---- Short presses at low frame rates (inputlatchlogic.h): a release that arrives in the frame of its press is
// held back and posted to the game window at the start of the next frame, as a WM_INPUT with a made-up handle that
// GetRawInputData answers from this ring (the event as the game would have got it, filters already applied). The
// poll thread below posts it once the frame counter has moved on (or after 150 ms if frames stop, e.g. a load).
using DefWindowProcA_t = LRESULT(WINAPI*)(HWND, UINT, WPARAM, LPARAM);
DefWindowProcA_t g_DefWindowProcA;
std::atomic<bool> g_shortOn{true};
std::atomic<unsigned> g_keptRaw{0}, g_keptPad{0};
// Presses the game got and how many of them the latch kept, per VK (mouse buttons at their VK) and per pad button bit
// (16 = LT, 17 = RT), for the traversal log (KeyPresses / PadPresses).
std::atomic<uint32_t> g_keyPress[256], g_keyKept[256], g_padPress[18], g_padKept[18];
std::atomic<uint32_t> g_pressSerial{0};  // any of the counts above went up (PressSerial)
constexpr int kMouseVk[5] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
constexpr uint64_t kLatchTag = 0x1A7C000000000000ull, kLatchMask = 0xFFFF000000000000ull;
bool IsLatch(HRAWINPUT h) { return (reinterpret_cast<uint64_t>(h) & kLatchMask) == kLatchTag; }
struct Held {
    RAWINPUT raw;
    uint64_t frame, ms;
    uint32_t seq;
    bool posted;
};
std::mutex g_heldMx;
std::vector<Held> g_held;  // waiting (posted == false) and posted (answered by GetRawInputData until it read them)
uint32_t g_heldSeq = 0;
inputlatch::RawKey g_keys[256], g_buttons[5];  // game thread (the window procedure)

UINT LatchRawData(HRAWINPUT h, UINT cmd, void* data, UINT* size, UINT headerSize) {
    constexpr UINT kFail = static_cast<UINT>(-1);
    if (headerSize != sizeof(RAWINPUTHEADER) || !size || (cmd != RID_INPUT && cmd != RID_HEADER)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return kFail;
    }
    uint32_t seq = static_cast<uint32_t>(reinterpret_cast<uint64_t>(h) & 0xFFFFFFFF);
    RAWINPUT raw{};
    {
        std::lock_guard lock(g_heldMx);
        auto it = std::find_if(g_held.begin(), g_held.end(), [&](const Held& x) { return x.seq == seq; });
        if (it == g_held.end()) {
            SetLastError(ERROR_INVALID_HANDLE);
            return kFail;
        }
        raw = it->raw;
        if (cmd == RID_INPUT && data) g_held.erase(it);  // read: done
    }
    UINT need = cmd == RID_HEADER ? static_cast<UINT>(sizeof(RAWINPUTHEADER)) : raw.header.dwSize;
    if (!data) {
        *size = need;
        return 0;
    }
    if (*size < need) {
        *size = need;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return kFail;
    }
    std::memcpy(data, &raw, need);
    return need;
}

void Hold(const RAWINPUT& raw) {
    std::lock_guard lock(g_heldMx);
    if (g_held.size() >= 64) return;  // never: a few per frame at most
    uint32_t seq = ++g_heldSeq;
    if (seq == 0) seq = ++g_heldSeq;
    g_held.push_back({raw, fixes::framelimiter::Frame(), GetTickCount64(), seq, false});
    g_keptRaw.fetch_add(1, std::memory_order_relaxed);
}

// Poll thread: posts the releases whose frame is over.
void PostHeld() {
    HWND w = reinterpret_cast<HWND>(fixes::borderless::Window());
    uint64_t frame = fixes::framelimiter::Frame(), now = GetTickCount64();
    std::lock_guard lock(g_heldMx);
    for (auto it = g_held.begin(); it != g_held.end();) {
        if (!it->posted && (frame != it->frame || now - it->ms > 150)) {
            if (w && PostMessageW(w, WM_INPUT, RIM_INPUT, static_cast<LPARAM>(kLatchTag | it->seq))) {
                it->posted = true, it->ms = now;
            } else {
                it = g_held.erase(it);  // no window: the game clears its key state when it gets the focus back
                continue;
            }
        } else if (it->posted && now - it->ms > 2000) {  // posted but never read (the game ignored it)
            it = g_held.erase(it);
            continue;
        }
        ++it;
    }
}

// The event as the game gets it (after the filters): a release in its press's frame is taken out of it and held.
void LatchRaw(RAWINPUT* in) {
    uint64_t frame = fixes::framelimiter::Frame();
    bool on = g_shortOn.load(std::memory_order_relaxed) && !g_blocked && frame > 0 && g_DefWindowProcA;
    if (in->header.dwType == RIM_TYPEKEYBOARD) {
        auto& k = in->data.keyboard;
        bool down = k.Message == WM_KEYDOWN || k.Message == WM_SYSKEYDOWN;
        bool up = k.Message == WM_KEYUP || k.Message == WM_SYSKEYUP;
        if (k.VKey == 0 || k.VKey >= 0xFF || (!down && !up)) return;
        if (down && !g_keys[k.VKey].down) {
            g_keyPress[k.VKey].fetch_add(1, std::memory_order_relaxed);
            g_pressSerial.fetch_add(1, std::memory_order_relaxed);
        }
        if (inputlatch::OnRaw(g_keys[k.VKey], down, frame) == inputlatch::RawAct::Defer && on) {
            g_keyKept[k.VKey].fetch_add(1, std::memory_order_relaxed);
            Hold(*in);
            k.Message = 0;  // the game's key handler skips it (see below)
        }
    } else if (in->header.dwType == RIM_TYPEMOUSE) {
        auto& m = in->data.mouse;
        for (int b = 0; b < 5; ++b) {
            uint16_t upBit = inputlatch::kMouseUps[b], downBit = upBit >> 1;
            if (m.usButtonFlags & downBit) {
                if (!g_buttons[b].down) {
                    g_keyPress[kMouseVk[b]].fetch_add(1, std::memory_order_relaxed);
                    g_pressSerial.fetch_add(1, std::memory_order_relaxed);
                }
                inputlatch::OnRaw(g_buttons[b], true, frame);
            }
            if (!(m.usButtonFlags & upBit)) continue;
            if (inputlatch::OnRaw(g_buttons[b], false, frame) == inputlatch::RawAct::Defer && on) {  // the press stays
                g_keyKept[kMouseVk[b]].fetch_add(1, std::memory_order_relaxed);
                RAWINPUT rel = *in;
                rel.data.mouse.usFlags = MOUSE_MOVE_RELATIVE;
                rel.data.mouse.usButtonFlags = upBit;
                rel.data.mouse.usButtonData = 0;
                rel.data.mouse.lLastX = rel.data.mouse.lLastY = 0;
                Hold(rel);
                m.usButtonFlags = static_cast<USHORT>(m.usButtonFlags & ~upBit);
            }
        }
    }
}

// A key hidden by VKey 0xFF must not reach the game at all: its raw input handler (0x140751B38) records a press of
// whatever VKey the event has, 0xFF included, and the Key Bindings prompt takes the first press it gets, so a hidden
// key (a modifier held for a combo, any key while the DS2Fix menu is open) bound the action to key 0xFF
// ("Unknown_Key"). The handler acts only on Message WM_KEYDOWN / WM_KEYUP / WM_SYSKEYDOWN / WM_SYSKEYUP, so a
// hidden key gets Message 0 and is skipped.
std::atomic<uint64_t> g_riMDown{0}, g_riMUp{0};
UINT WINAPI HookGetRawInputData(HRAWINPUT h, UINT cmd, LPVOID data, PUINT size, UINT header) {
    if (IsLatch(h)) {  // a release held back from the last frame: as it was (the filters saw it then)
        UINT r = LatchRawData(h, cmd, data, size, header);
        if (cmd == RID_INPUT && data && r != static_cast<UINT>(-1)) {
            auto* in = static_cast<RAWINPUT*>(data);
            if (in->header.dwType == RIM_TYPEKEYBOARD) inputlatch::OnRaw(g_keys[in->data.keyboard.VKey & 0xFF], false, 0);
        }
        return r;
    }
    UINT r = FilterRawInput(h, cmd, data, size, header);
    if (cmd == RID_INPUT && data && r != static_cast<UINT>(-1)) {
        auto* in = static_cast<RAWINPUT*>(data);
        if (in->header.dwType == RIM_TYPEKEYBOARD && in->data.keyboard.VKey >= 0xFF) in->data.keyboard.Message = 0;
        if (testinput::IsFake(h) || Foreground()) LatchRaw(in);
        if (in->header.dwType == RIM_TYPEMOUSE) {  // local test tool fields ri.mdown / ri.mup (middle button)
            if (in->data.mouse.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN) g_riMDown.fetch_add(1);
            if (in->data.mouse.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP) g_riMUp.fetch_add(1);
        }
    }
    return r;
}

// The window procedure hands WM_INPUT to DefWindowProc for Windows' clean-up; a made-up handle must not get there.
LRESULT WINAPI HookDefWindowProcA(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT && IsLatch(reinterpret_cast<HRAWINPUT>(lp))) return 0;
    return g_DefWindowProcA(h, msg, wp, lp);
}

// XInput on an empty slot: XInputGetState / GetCapabilities / SetState look for a device on every call and can take
// milliseconds (Microsoft's docs warn against polling empty slots every frame); a connected pad answers fast. Empty
// slots are answered from EmptySlotCache (padcache.h), connected slots always pass straight through.
EmptySlotCache g_emptySlots;
constexpr unsigned kSlots = EmptySlotCache::kSlots;
constexpr uint64_t kSlotLogMs = 10000;   // at most one "slot connected / disconnected" line per slot per this time
std::atomic<uint8_t> g_slotState[kSlots] = {};  // last real answer: 0 = not asked yet, 1 = connected, 2 = empty
std::atomic<uint64_t> g_slotLogAt[kSlots] = {};  // when the next change of the slot may be logged
std::atomic<unsigned> g_slotUnlogged[kSlots] = {};  // changes held back by the rate limit
std::atomic<unsigned> g_slotsSeen{0};  // slots with a first real answer (bits), for the one-time startup line

void LogSlotChange(DWORD user, bool connected, uint64_t now) {
    uint64_t at = g_slotLogAt[user].load(std::memory_order_relaxed);
    if (now < at || !g_slotLogAt[user].compare_exchange_strong(at, now + kSlotLogMs)) {
        ++g_slotUnlogged[user];
        return;
    }
    unsigned held = g_slotUnlogged[user].exchange(0);
    logger::Info("Input: controller slot {} {}{}", user, connected ? "connected" : "disconnected",
                 held ? std::format(" ({} more changes in the last {} s not logged)", held, kSlotLogMs / 1000) : "");
}

// Called after every real XInput call: logs the first answer of all 4 slots once (the game probes them at startup)
// and later, rate limited, when a slot gets or loses its controller (for problem reports).
void NoteSlot(DWORD user, DWORD result) {
    if (user >= kSlots || (result != ERROR_SUCCESS && result != ERROR_DEVICE_NOT_CONNECTED)) return;
    bool connected = result == ERROR_SUCCESS;
    uint8_t state = connected ? 1 : 2;
    uint8_t before = g_slotState[user].exchange(state);
    uint64_t now = GetTickCount64();
    if (before == 0) {
        const unsigned all = (1u << kSlots) - 1;
        unsigned seen = g_slotsSeen.fetch_or(1u << user);
        if (seen == all || (seen | (1u << user)) != all) return;  // only the call that completes the set logs
        std::string slots;
        for (unsigned i = 0; i < kSlots; ++i)
            slots += std::format("{}{} {}", i ? ", " : "", i, g_slotState[i] == 1 ? "connected" : "empty");
        logger::Info("Input: controller slots at start: {} (empty slots re-checked every {} s)", slots,
                     EmptySlotCache::kRetryMs / 1000);
    } else if (before != state) {
        LogSlotChange(user, connected, now);
    } else if (g_slotUnlogged[user].load(std::memory_order_relaxed) &&
               now >= g_slotLogAt[user].load(std::memory_order_relaxed)) {
        LogSlotChange(user, connected, now);  // changes were held back: log where the slot ended up
    }
}

// Calls the real XInput function unless `user` is a slot known to be empty; then answers "not connected" itself.
// Every XInput import and ReadPad go through this, so nothing touches an empty slot more often than the cache allows.
template <class Fn>
DWORD Throttled(DWORD user, Fn&& call) {
    if (!g_emptySlots.ShouldCall(user, GetTickCount64())) return ERROR_DEVICE_NOT_CONNECTED;
    DWORD r = call();
    g_emptySlots.Record(user, r == ERROR_DEVICE_NOT_CONNECTED, GetTickCount64());
    NoteSlot(user, r);
    return r;
}

// SetFakePad (test probes): the virtual pad's state and whether it is plugged in (slot 0).
std::atomic<bool> g_fakeOn{false};
std::atomic<uint64_t> g_fakePacked{0};  // wButtons | LX << 16 | LY << 32 | LT << 48 | RT << 56
std::atomic<uint32_t> g_fakeRight{0};   // RX | RY << 16
std::atomic<DWORD> g_fakePacket{0};

bool FakePad(DWORD user, XINPUT_STATE* state) {
    if (user != 0 || !g_fakeOn.load(std::memory_order_relaxed)) return false;
    if (state) {
        uint64_t v = g_fakePacked.load(std::memory_order_relaxed);
        std::memset(state, 0, sizeof(*state));
        state->dwPacketNumber = ++g_fakePacket;
        state->Gamepad.wButtons = static_cast<WORD>(v);
        state->Gamepad.sThumbLX = static_cast<SHORT>(v >> 16);
        state->Gamepad.sThumbLY = static_cast<SHORT>(v >> 32);
        state->Gamepad.bLeftTrigger = static_cast<BYTE>(v >> 48);
        state->Gamepad.bRightTrigger = static_cast<BYTE>(v >> 56);
        uint32_t r = g_fakeRight.load(std::memory_order_relaxed);
        state->Gamepad.sThumbRX = static_cast<SHORT>(r & 0xFFFF);
        state->Gamepad.sThumbRY = static_cast<SHORT>(r >> 16);
    }
    return true;
}

DWORD WINAPI HookXInputGetCapabilities(DWORD user, DWORD flags, XINPUT_CAPABILITIES* caps) {
    if (user == 0 && g_fakeOn.load(std::memory_order_relaxed)) {
        if (caps) {
            std::memset(caps, 0, sizeof(*caps));
            caps->Type = XINPUT_DEVTYPE_GAMEPAD;
            caps->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
            caps->Gamepad.wButtons = 0xF3FF;
            caps->Gamepad.bLeftTrigger = caps->Gamepad.bRightTrigger = 0xFF;
            caps->Gamepad.sThumbLX = caps->Gamepad.sThumbLY = caps->Gamepad.sThumbRX = caps->Gamepad.sThumbRY = -64;
        }
        return ERROR_SUCCESS;
    }
    return Throttled(user, [&] { return g_XInputGetCapabilities(user, flags, caps); });
}

DWORD WINAPI HookXInputSetState(DWORD user, XINPUT_VIBRATION* vibration) {
    return Throttled(user, [&] { return g_XInputSetState(user, vibration); });
}

// Short presses (inputlatchlogic.h PadLatch): the poll thread reads the slots the game reads, every few ms, and the
// game's next read gets a press made and let go since its last read.
std::mutex g_padMx;
inputlatch::PadLatch g_padLatch[4];
inputlatch::PadState g_padGame[4];  // what the game's last read got (press counts)
std::atomic<uint64_t> g_padReadMs[4] = {};  // the game's last successful read of the slot (0 = never)

inputlatch::PadState Packed(const XINPUT_GAMEPAD& g) { return {g.wButtons, g.bLeftTrigger, g.bRightTrigger}; }

// Press counts (traversal log): buttons / triggers down in this read and not in the last; kept = down only by the latch.
void CountPad(DWORD user, const inputlatch::PadState& real, const inputlatch::PadState& seen) {
    inputlatch::PadState& prev = g_padGame[user];
    uint16_t fresh = static_cast<uint16_t>(seen.buttons & ~prev.buttons);
    for (int i = 0; fresh && i < 16; ++i, fresh >>= 1) {
        if (!(fresh & 1)) continue;
        g_padPress[i].fetch_add(1, std::memory_order_relaxed);
        g_pressSerial.fetch_add(1, std::memory_order_relaxed);
        if (!(real.buttons & (1u << i))) g_padKept[i].fetch_add(1, std::memory_order_relaxed);
    }
    constexpr uint8_t t = inputlatch::kTrigger;
    const uint8_t now[2] = {seen.lt, seen.rt}, was[2] = {prev.lt, prev.rt}, raw[2] = {real.lt, real.rt};
    for (int i = 0; i < 2; ++i) {
        if (now[i] <= t || was[i] > t) continue;
        g_padPress[16 + i].fetch_add(1, std::memory_order_relaxed);
        g_pressSerial.fetch_add(1, std::memory_order_relaxed);
        if (raw[i] <= t) g_padKept[16 + i].fetch_add(1, std::memory_order_relaxed);
    }
    prev = seen;
}

void LatchPadRead(DWORD user, XINPUT_GAMEPAD& g) {
    g_padReadMs[user].store(GetTickCount64(), std::memory_order_relaxed);
    std::lock_guard lock(g_padMx);
    const inputlatch::PadState real = Packed(g);
    inputlatch::PadState got = g_padLatch[user].OnGameRead(real);
    const bool on = g_shortOn.load(std::memory_order_relaxed);
    CountPad(user, real, on ? got : real);
    if (!on) return;
    if (got.buttons != g.wButtons || got.lt != g.bLeftTrigger || got.rt != g.bRightTrigger) {
        g_keptPad.fetch_add(1, std::memory_order_relaxed);
        g.wButtons = got.buttons, g.bLeftTrigger = got.lt, g.bRightTrigger = got.rt;
    }
}

void PollPads() {
    uint64_t now = GetTickCount64();
    for (DWORD u = 0; u < 4; ++u) {
        uint64_t read = g_padReadMs[u].load(std::memory_order_relaxed);
        if (!read || now - read > 1000) continue;  // a slot the game doesn't read (empty, or no game frames)
        XINPUT_STATE st{};
        bool fake = FakePad(u, &st);
        if (!fake && (!g_XInputGetState || g_XInputGetState(u, &st) != ERROR_SUCCESS)) continue;
        if (!fake && !Foreground()) continue;  // the game's reads see an idle pad then
        std::lock_guard lock(g_padMx);
        g_padLatch[u].OnPoll(Packed(st.Gamepad));
    }
}

DWORD WINAPI HookXInputGetState2(DWORD user, XINPUT_STATE* state);
std::atomic<uint64_t> g_xiCalls{0}, g_xiLast{0};
// What the game was given for slot 0 (local test tool fields xi.*).
DWORD WINAPI HookXInputGetState(DWORD user, XINPUT_STATE* state) {
    DWORD r = HookXInputGetState2(user, state);
    if (user == 0) {
        XINPUT_GAMEPAD g{};
        if (r == ERROR_SUCCESS && state) g = state->Gamepad;
        g_xiLast = g.wButtons | static_cast<uint64_t>(g.bRightTrigger) << 16 |
                   static_cast<uint64_t>(static_cast<uint16_t>(g.sThumbLX)) << 24 |
                   static_cast<uint64_t>(static_cast<uint16_t>(g.sThumbLY)) << 40;
        g_xiCalls.fetch_add(1, std::memory_order_relaxed);
    }
    return r;
}
DWORD WINAPI HookXInputGetState2(DWORD user, XINPUT_STATE* state) {
    bool fake = FakePad(user, state);  // the virtual pad (test probes) also drives the game in the background
    DWORD r = fake ? ERROR_SUCCESS : Throttled(user, [&] { return g_XInputGetState(user, state); });
    if (r == ERROR_DEVICE_NOT_CONNECTED && state) std::memset(state, 0, sizeof(*state));
    if (r == ERROR_SUCCESS && state && !fake && !Foreground()) {  // another window is active: a real pad looks idle
        std::memset(&state->Gamepad, 0, sizeof(state->Gamepad));
        return r;
    }
    if (r == ERROR_SUCCESS && state && user < 4) LatchPadRead(user, state->Gamepad);
    if (r == ERROR_SUCCESS && state) NotePad(state->Gamepad);
    if (!g_blocked && r == ERROR_SUCCESS && state)
        for (auto fn : g_padStateFilters)
            if (fn) fn(user, state->Gamepad);
    if (!g_blocked && r == ERROR_SUCCESS && state)
        for (auto fn : g_padFilters)
            if (fn) fn(user, state->Gamepad.wButtons);
    if (g_blocked && r == ERROR_SUCCESS && state) std::memset(&state->Gamepad, 0, sizeof(state->Gamepad));
    return r;
}
}  // namespace

bool IsGameActive() { return GameActive(); }

bool ShortPresses() { return g_shortOn.load(); }
void SetShortPresses(bool on) {
    if (g_shortOn.exchange(on) != on)
        logger::Info("Input: short presses at low frame rates {} (test switch)",
                     on ? "kept for one frame" : "as the game reads them (vanilla)");
}
ShortPressCounts ShortPressesKept() { return {g_keptRaw.load(), g_keptPad.load()}; }
uint32_t PressSerial() { return g_pressSerial.load(std::memory_order_relaxed); }
PressCount KeyPresses(int vk) {
    if (vk <= 0 || vk > 0xFF) return {};
    return {g_keyPress[vk].load(std::memory_order_relaxed), g_keyKept[vk].load(std::memory_order_relaxed)};
}
PressCount PadPresses(int index) {
    if (index < 0 || index >= 18) return {};
    return {g_padPress[index].load(std::memory_order_relaxed), g_padKept[index].load(std::memory_order_relaxed)};
}
uint64_t RawMiddleDowns() { return g_riMDown.load(); }
uint64_t RawMiddleUps() { return g_riMUp.load(); }
XiSeen LastXi() {
    uint64_t v = g_xiLast.load();
    return {g_xiCalls.load(), static_cast<uint16_t>(v), static_cast<uint8_t>(v >> 16), static_cast<int16_t>(v >> 24), static_cast<int16_t>(v >> 40)};
}
bool IsForeground() { return Foreground(); }

void SetFakePad(const XINPUT_GAMEPAD* pad) {
    if (!pad) {
        g_fakeOn = false;
        return;
    }
    uint64_t v = pad->wButtons | static_cast<uint64_t>(static_cast<uint16_t>(pad->sThumbLX)) << 16 |
                 static_cast<uint64_t>(static_cast<uint16_t>(pad->sThumbLY)) << 32 |
                 static_cast<uint64_t>(pad->bLeftTrigger) << 48 | static_cast<uint64_t>(pad->bRightTrigger) << 56;
    g_fakePacked = v;
    g_fakeRight = static_cast<uint16_t>(pad->sThumbRX) | static_cast<uint32_t>(static_cast<uint16_t>(pad->sThumbRY)) << 16;
    g_fakeOn = true;
}

std::atomic<bool> g_textEntry{false};
void SetTextEntry(bool on) { g_textEntry = on; }
bool TextEntry() { return g_textEntry; }

// A real key only while the game is in front; a key of the test input layer always (test session).
static bool Down(int vk) { return testinput::KeyDown(vk) || ((GetAsyncKeyState(vk) & 0x8000) && Foreground()); }

bool KeyDown(int vk) { return !g_textEntry && GameActive() && Down(vk); }

bool HotkeysAllowed() {
    if (!GameActive() || g_textEntry) return false;
    if (PhysicalKeyDown(VK_MENU) || PhysicalKeyDown(VK_LWIN) || PhysicalKeyDown(VK_RWIN)) return false;
    return GetTickCount64() - g_lastInactive.load() >= 300;
}

int PressedBindableKey() {
    if (!GameActive() || g_textEntry || PhysicalKeyDown(VK_MENU) || PhysicalKeyDown(VK_LWIN) || PhysicalKeyDown(VK_RWIN))
        return 0;
    for (int vk = 3; vk < 255; ++vk) {  // not the left / right mouse buttons (used to click the row)
        if (vk == VK_ESCAPE || !config::KeyBindable(vk)) continue;
        if (Down(vk)) return vk;
    }
    return 0;
}

bool PhysicalKeyDown(int vk) {
    if (testinput::Active()) return Down(vk);  // test session: the user's typing in another window doesn't count
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool Send(const INPUT& in) {
    if (testinput::Active()) return testinput::Send(in);  // test session: inside DS2Fix, never SendInput
    if (!Foreground()) return false;  // it would go to the other app
    INPUT copy = in;
    return SendInput(1, &copy, sizeof(INPUT)) == 1;
}

bool SendAltTab() {
    if (testinput::Active() && !Foreground()) {  // it would switch the user's windows
        logger::Write("Input: (test) Alt+Tab not sent: the game is in the background");
        return false;
    }
    INPUT in[4] = {};
    const WORD keys[4] = {VK_MENU, VK_TAB, VK_TAB, VK_MENU};
    for (int i = 0; i < 4; ++i) {
        in[i].type = INPUT_KEYBOARD;
        in[i].ki.wVk = keys[i];
        in[i].ki.wScan = static_cast<WORD>(MapVirtualKeyW(keys[i], MAPVK_VK_TO_VSC));
        in[i].ki.dwFlags = i >= 2 ? KEYEVENTF_KEYUP : 0;
    }
    return SendInput(4, in, sizeof(INPUT)) == 4;
}

DWORD ReadPad(DWORD user, XINPUT_STATE* state) {
    static XInputGetState_t getState = [] {  // the real one, also if the import hook failed
        if (g_XInputGetState) return g_XInputGetState;
        HMODULE m = LoadLibraryW(L"xinput1_3.dll");
        return m ? reinterpret_cast<XInputGetState_t>(GetProcAddress(m, MAKEINTRESOURCEA(2))) : nullptr;
    }();
    if (FakePad(user, state)) {  // the virtual pad of a test session is this session's physical pad
        if (state) NotePad(state->Gamepad);
        return ERROR_SUCCESS;
    }
    if (!getState) return ERROR_DEVICE_NOT_CONNECTED;
    DWORD r = Throttled(user, [&] { return getState(user, state); });
    if (r == ERROR_DEVICE_NOT_CONNECTED && state) std::memset(state, 0, sizeof(*state));
    if (r == ERROR_SUCCESS && state && !Foreground()) std::memset(&state->Gamepad, 0, sizeof(state->Gamepad));
    else if (r == ERROR_SUCCESS && state) NotePad(state->Gamepad);
    return r;
}

bool PadUsedLast() { return g_padLast.load(std::memory_order_relaxed); }

int GameButtonPlatform() {
    static void* const* ref = [] {
        uintptr_t at = memory::Resolve(patches::kPlatformHelperRef);
        if (!at) logger::Write("Input: the game's prompt mode (PlatformHelper) not found; prompts follow the device used last");
        return at ? reinterpret_cast<void* const*>(memory::RelTarget(at, 3, 7)) : nullptr;
    }();
    if (!ref) return -1;
    auto helper = static_cast<const uint8_t*>(*ref);
    if (!helper) return -1;
    return *reinterpret_cast<const int*>(helper + 0x38);
}

bool GamePromptsPad() { return gamepromptslogic::PadPrompts(GameButtonPlatform(), PadUsedLast()); }

bool PlayStationPad() {
    static std::mutex mx;  // photo mode (Present) and the button pictures (game tick) both ask
    std::lock_guard lock(mx);
    static bool found = false;
    static uint64_t checkedAt = 0;
    static DWORD foundPid = 0;
    uint64_t now = GetTickCount64();
    if (!g_devicesChanged.exchange(false) && checkedAt && now - checkedAt < 5000) return found;
    checkedAt = now;
    bool ps = false;
    DWORD pid = 0;
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) == 0 && n > 0) {
        std::vector<RAWINPUTDEVICELIST> list(n + 4);
        UINT got = n + 4;
        got = GetRawInputDeviceList(list.data(), &got, sizeof(RAWINPUTDEVICELIST));
        for (UINT i = 0; i < got && got != static_cast<UINT>(-1) && !ps; ++i) {
            if (list[i].dwType != RIM_TYPEHID) continue;
            RID_DEVICE_INFO info{};
            info.cbSize = sizeof info;
            UINT size = sizeof info;
            if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == static_cast<UINT>(-1)) continue;
            if (padglyphs::IsPlayStationPad(info.hid.dwVendorId, info.hid.usUsagePage, info.hid.usUsage)) {
                ps = true;
                pid = info.hid.dwProductId;
            }
        }
    }
    if (ps && (!found || pid != foundPid))
        logger::Info("Input: PlayStation controller found (id 054C:{:04X}): PlayStation button names", pid);
    else if (!ps && found)
        logger::Write("Input: PlayStation controller gone: Xbox button names");
    found = ps;
    foundPid = pid;
    return found;
}

void InstallEarly() {
    iat::Hook("USER32.dll", "GetRawInputData", reinterpret_cast<void*>(&HookGetRawInputData), g_GetRawInputData);
    if (!g_GetRawInputData) logger::Write("Input: import USER32.dll!GetRawInputData not found");
    iat::Hook("USER32.dll", "RegisterRawInputDevices", reinterpret_cast<void*>(&HookRegisterRawInputDevices), g_RegisterRawInputDevices);
    if (!g_RegisterRawInputDevices) logger::Write("Input: import USER32.dll!RegisterRawInputDevices not found");
    // The exe imports XInputGetState by ordinal (#2), not by name.
    iat::Hook("XINPUT1_3.dll", "XInputGetState", reinterpret_cast<void*>(&HookXInputGetState), g_XInputGetState, 2);
    if (!g_XInputGetState) logger::Write("Input: import XINPUT1_3.dll!XInputGetState not found");
    // Also by ordinal: XInputSetState (#3, rumble) and XInputGetCapabilities (#4) take the same empty-slot path.
    iat::Hook("XINPUT1_3.dll", "XInputSetState", reinterpret_cast<void*>(&HookXInputSetState), g_XInputSetState, 3);
    if (!g_XInputSetState) logger::Write("Input: import XINPUT1_3.dll!XInputSetState not found");
    iat::Hook("XINPUT1_3.dll", "XInputGetCapabilities", reinterpret_cast<void*>(&HookXInputGetCapabilities), g_XInputGetCapabilities, 4);
    if (!g_XInputGetCapabilities) logger::Write("Input: import XINPUT1_3.dll!XInputGetCapabilities not found");
    logger::Info("Input: empty controller slots answered from a cache (re-checked every {} s, at most one check per "
                 "{} ms); connected controllers read directly",
                 EmptySlotCache::kRetryMs / 1000, EmptySlotCache::kStaggerMs);
    iat::Hook("USER32.dll", "DefWindowProcA", reinterpret_cast<void*>(&HookDefWindowProcA), g_DefWindowProcA);
    if (!g_DefWindowProcA) logger::Write("Input: import USER32.dll!DefWindowProcA not found: short key presses not kept");
    // Short presses: pads the game reads are polled every 4 ms; releases held back are posted once their frame is over.
    std::thread([] {
        for (;;) {
            Sleep(4);
            PollPads();
            PostHeld();
        }
    }).detach();
    logger::Info("Input: short presses kept for one frame (a key, mouse button or pad press let go before the game's "
                 "next input read; F2 Dev > Testing)");
}

void WrapDirectInput(void* dinput) {
    if (!dinput) return;
    if (auto o = SwapVtable(dinput, 3, reinterpret_cast<void*>(&HookCreateDevice))) g_CreateDevice = reinterpret_cast<CreateDevice_t>(o);
}

void SetBlocked(bool blocked) { g_blocked = blocked; }
void DevicesChanged() {
    g_emptySlots.DevicesChanged();
    g_devicesChanged = true;
}

MouseInput TakeMouse() {
    MouseInput m;
    m.dx = g_dx.exchange(0);
    m.dy = g_dy.exchange(0);
    m.wheel = g_wheel.exchange(0);
    for (int i = 0; i < 3; ++i) m.buttons[i] = g_btn[i];
    return m;
}
bool Blocked() { return g_blocked; }

void MouseTotal(long& x, long& y) {
    x = g_totalX;
    y = g_totalY;
}
long WheelTotal() { return g_totalWheel; }
void AddPadFilter(void (*fn)(DWORD user, WORD& buttons)) {
    for (auto& slot : g_padFilters)
        if (!slot) {
            slot = fn;
            return;
        }
    logger::Write("Input: pad filter list full, a filter was NOT added");
}
void AddPadStateFilter(void (*fn)(DWORD user, XINPUT_GAMEPAD& pad)) {
    for (auto& slot : g_padStateFilters)
        if (!slot) {
            slot = fn;
            return;
        }
}
void AddMouseFilter(void (*fn)(RAWMOUSE& m)) {
    for (auto& slot : g_mouseFilters)
        if (!slot) {
            slot = fn;
            return;
        }
}
void AddKeyFilter(void (*fn)(RAWKEYBOARD& k)) {
    for (auto& slot : g_keyFilters)
        if (!slot) {
            slot = fn;
            return;
        }
    logger::Write("Input: key filter list full, a filter was NOT added");
}

bool CursorPos(POINT& p) { return testinput::CursorPos(p); }
void MoveCursor(int x, int y) { testinput::MoveCursor(x, y); }

void* HookCursorPosImport(void* replacement, void** original) {
    return iat::Hook("USER32.dll", "GetCursorPos", replacement, original);
}
}  // namespace input
