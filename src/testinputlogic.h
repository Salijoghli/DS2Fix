#pragma once
// Test input layer (src/testinput.cpp): the pure parts, unit tested (tests/test_testinput.cpp) without a game.
//
// In a test session (a probe flag file in the game folder) every key, mouse and pad event a probe or a session tool
// sends goes into the game inside DS2Fix instead of through Windows' SendInput, so the game can be driven while it
// runs in the background and the player keeps using the PC. What this header decides:
//   - which flag files make a test session (IsProbeFlag);
//   - the message the session tools post to the game window (Encode / Decode: the bit layout tools/session/drv.py
//     and tools/play.ps1 write by hand);
//   - how a SendInput key event becomes the raw keyboard event and the legacy key message the game would have got
//     (FromKeybd, KeyMessageLParam);
//   - how a SendInput mouse event becomes the raw mouse event's button flags (RawButtons) and the test cursor's move
//     (FromNormalized, ClampToRect).
// The Windows constants it needs are spelled out here (no windows.h); tests compare them with the real ones.

#include <cstdint>
#include <cwctype>
#include <string_view>

namespace testinputlogic {

// ---- test session -----------------------------------------------------------------------------------------------
// A probe flag file: "DS2Fix_<name>test" (letters, digits or '_' in <name>, at least one), any case, no extension.
// The same files tools/session/start.py lists (r'DS2Fix_\w+test$').
inline bool IsProbeFlag(std::wstring_view name) {
    constexpr std::wstring_view kPre = L"ds2fix_", kPost = L"test";
    if (name.size() < kPre.size() + kPost.size() + 1) return false;
    auto lower = [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); };
    for (size_t i = 0; i < kPre.size(); ++i)
        if (lower(name[i]) != kPre[i]) return false;
    for (size_t i = 0; i < kPost.size(); ++i)
        if (lower(name[name.size() - kPost.size() + i]) != kPost[i]) return false;
    for (size_t i = kPre.size(); i < name.size() - kPost.size(); ++i) {
        wchar_t c = name[i];
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_')) return false;
    }
    return true;
}

// ---- the message the session tools post (registered window message "DS2Fix.TestInput") ------------------------
// wParam (64 bits):  bits 0-7 kind | bits 8-31 SendInput dwFlags | bits 32-63 kind's data
//   kKey     data: wScan (bits 32-47) | wVk (bits 48-63)
//   kMouse   data: mouseData (wheel delta / X button), 32 bits
//   kShot    data: request id (the picture goes to %LOCALAPPDATA%\DS2Fix test shots\<id>.bmp)
//   kCursor  no data
//   kPad     data: XInput wButtons (bits 32-47) | left trigger (48-55) | right trigger (56-63): the virtual pad's state
//            (input::SetFakePad; plugged in at launch by a DS2Fix_padtest flag file)
// lParam (64 bits): kMouse: dx (low 32 bits, signed) | dy (high 32 bits, signed); kCursor: screen x | screen y the
// same way; kPad: thumb LX | LY | RX | RY, 16 bits each (signed), from the low bits up; otherwise 0.
enum Kind : uint8_t { kNone = 0, kKey = 1, kMouse = 2, kShot = 3, kCursor = 4, kPad = 5 };

struct Msg {
    Kind kind = kNone;
    uint32_t flags = 0;   // SendInput dwFlags (KEYEVENTF_* / MOUSEEVENTF_*)
    uint16_t scan = 0, vk = 0;
    uint32_t data = 0;    // mouseData or the shot id
    int32_t x = 0, y = 0;  // mouse dx, dy or the cursor position
};

inline uint64_t PackXY(int32_t x, int32_t y) {
    return static_cast<uint64_t>(static_cast<uint32_t>(x)) | static_cast<uint64_t>(static_cast<uint32_t>(y)) << 32;
}

inline void Encode(const Msg& m, uint64_t& wp, uint64_t& lp) {
    uint64_t data = m.kind == kKey ? (static_cast<uint64_t>(m.scan) | static_cast<uint64_t>(m.vk) << 16) : m.data;
    wp = static_cast<uint64_t>(m.kind) | static_cast<uint64_t>(m.flags & 0xFFFFFF) << 8 | data << 32;
    lp = (m.kind == kMouse || m.kind == kCursor || m.kind == kPad) ? PackXY(m.x, m.y) : 0;
}

// kPad: the pad state of a decoded message (x = LX | LY << 16, y = RX | RY << 16).
struct PadState {
    uint16_t buttons = 0;
    uint8_t lt = 0, rt = 0;
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};
inline PadState PadOf(const Msg& m) {
    PadState p;
    p.buttons = static_cast<uint16_t>(m.data & 0xFFFF);
    p.lt = static_cast<uint8_t>((m.data >> 16) & 0xFF);
    p.rt = static_cast<uint8_t>(m.data >> 24);
    p.lx = static_cast<int16_t>(static_cast<uint32_t>(m.x) & 0xFFFF);
    p.ly = static_cast<int16_t>(static_cast<uint32_t>(m.x) >> 16);
    p.rx = static_cast<int16_t>(static_cast<uint32_t>(m.y) & 0xFFFF);
    p.ry = static_cast<int16_t>(static_cast<uint32_t>(m.y) >> 16);
    return p;
}

inline Msg Decode(uint64_t wp, uint64_t lp) {
    Msg m;
    m.kind = static_cast<Kind>(wp & 0xFF);
    m.flags = static_cast<uint32_t>((wp >> 8) & 0xFFFFFF);
    uint32_t data = static_cast<uint32_t>(wp >> 32);
    if (m.kind == kKey) {
        m.scan = static_cast<uint16_t>(data & 0xFFFF);
        m.vk = static_cast<uint16_t>(data >> 16);
    } else {
        m.data = data;
    }
    if (m.kind == kMouse || m.kind == kCursor || m.kind == kPad) {
        m.x = static_cast<int32_t>(static_cast<uint32_t>(lp & 0xFFFFFFFF));
        m.y = static_cast<int32_t>(static_cast<uint32_t>(lp >> 32));
    }
    if (m.kind < kKey || m.kind > kPad) m.kind = kNone;
    return m;
}

// ---- keys ---------------------------------------------------------------------------------------------------------
constexpr uint32_t kKeyExtended = 0x1, kKeyUp = 0x2, kKeyUnicode = 0x4, kKeyScancode = 0x8;  // KEYEVENTF_*
constexpr uint16_t kRiBreak = 0x1, kRiE0 = 0x2;                                                // RI_KEY_*
constexpr uint32_t kWmKeyDown = 0x100, kWmKeyUp = 0x101, kWmChar = 0x102, kWmSysKeyDown = 0x104, kWmSysKeyUp = 0x105;
constexpr uint8_t kVkShift = 0x10, kVkControl = 0x11, kVkMenu = 0x12, kVkF10 = 0x79;
constexpr uint8_t kVkLShift = 0xA0, kVkRShift = 0xA1, kVkLControl = 0xA2, kVkRControl = 0xA3, kVkLMenu = 0xA4,
                  kVkRMenu = 0xA5;
// Bit 25 of a key message's lParam is reserved by Windows: set on the key messages the test layer posts, so its
// TranslateMessage hook leaves them alone (the layer posts the WM_CHAR itself, from the test key state).
constexpr uint32_t kTestKeyMarker = 1u << 25;

// Keys whose scan code has the E0 prefix when sent by virtual key (arrows, the navigation block, right Ctrl / Alt,
// the Windows keys, numpad divide, Num Lock).
inline bool ExtendedVk(unsigned vk) {
    switch (vk) {
        case 0x21: case 0x22: case 0x23: case 0x24:  // Page Up, Page Down, End, Home
        case 0x25: case 0x26: case 0x27: case 0x28:  // arrows
        case 0x2D: case 0x2E:                        // Insert, Delete
        case 0x5B: case 0x5C: case 0x5D:             // Windows keys, Apps
        case 0x6F: case 0x90:                        // numpad /, Num Lock
        case kVkRControl: case kVkRMenu:
            return true;
        default:
            return false;
    }
}

struct Key {
    bool unicode = false;  // KEYEVENTF_UNICODE: only a character (ch), no key
    wchar_t ch = 0;
    bool up = false;
    uint8_t vk = 0;        // the key itself (left / right modifiers apart): the test key state
    uint8_t rawVk = 0;     // what the raw keyboard event and the key message carry (VK_SHIFT for either Shift, ...)
    uint8_t make = 0;      // scan code without the E0 prefix
    bool e0 = false;
    uint16_t riFlags = 0;  // RAWKEYBOARD.Flags
};

// `toVk(scan)` is MapVirtualKey(scan | 0xE000 if E0, MAPVK_VSC_TO_VK_EX); `toScan(vk)` is MapVirtualKey(vk,
// MAPVK_VK_TO_VSC). Both are Windows' (the keyboard layout's) and passed in.
template <class ToVk, class ToScan>
Key FromKeybd(uint16_t wVk, uint16_t wScan, uint32_t flags, ToVk&& toVk, ToScan&& toScan) {
    Key k;
    k.up = (flags & kKeyUp) != 0;
    if (flags & kKeyUnicode) {
        k.unicode = true;
        k.ch = static_cast<wchar_t>(wScan);
        return k;
    }
    unsigned vk = 0;
    if (flags & kKeyScancode) {
        k.make = static_cast<uint8_t>(wScan & 0xFF);
        k.e0 = (flags & kKeyExtended) || (wScan >> 8) == 0xE0;
        vk = toVk(k.e0 ? (0xE000u | k.make) : k.make);
    } else {
        vk = wVk;
        k.make = static_cast<uint8_t>((wScan ? wScan : toScan(vk)) & 0xFF);
        k.e0 = (flags & kKeyExtended) || ExtendedVk(vk);
    }
    vk &= 0xFF;
    // The side of a modifier: from its scan code (right Shift 0x36) or the E0 prefix (right Ctrl / Alt).
    if (vk == kVkShift) vk = k.make == 0x36 ? kVkRShift : kVkLShift;
    else if (vk == kVkControl) vk = k.e0 ? kVkRControl : kVkLControl;
    else if (vk == kVkMenu) vk = k.e0 ? kVkRMenu : kVkLMenu;
    if (vk == kVkRControl || vk == kVkRMenu) k.e0 = true;
    k.vk = static_cast<uint8_t>(vk);
    if (vk == kVkLShift || vk == kVkRShift) k.rawVk = kVkShift;
    else if (vk == kVkLControl || vk == kVkRControl) k.rawVk = kVkControl;
    else if (vk == kVkLMenu || vk == kVkRMenu) k.rawVk = kVkMenu;
    else k.rawVk = static_cast<uint8_t>(vk);
    k.riFlags = static_cast<uint16_t>((k.up ? kRiBreak : 0) | (k.e0 ? kRiE0 : 0));
    return k;
}

// The legacy message Windows would post for the key: WM_SYSKEY* for Alt itself, F10, and any key while Alt is held.
inline uint32_t KeyMessage(const Key& k, bool altHeld) {
    bool sys = altHeld || k.rawVk == kVkMenu || k.vk == kVkF10;
    return k.up ? (sys ? kWmSysKeyUp : kWmKeyUp) : (sys ? kWmSysKeyDown : kWmKeyDown);
}

// lParam of that message: repeat count 1, scan code, extended bit, context (Alt held), previous state (down before),
// transition (up), and the test marker.
inline uint32_t KeyMessageLParam(const Key& k, bool altHeld, bool wasDown) {
    uint32_t lp = 1u | static_cast<uint32_t>(k.make) << 16 | (k.e0 ? 1u << 24 : 0u) | kTestKeyMarker;
    if (altHeld && k.rawVk != kVkMenu) lp |= 1u << 29;
    if (k.up) lp |= 3u << 30;
    else if (wasDown) lp |= 1u << 30;
    return lp;
}

// ---- mouse --------------------------------------------------------------------------------------------------------
constexpr uint32_t kMouseMove = 0x1, kMouseLeftDown = 0x2, kMouseLeftUp = 0x4, kMouseRightDown = 0x8,
                   kMouseRightUp = 0x10, kMouseMiddleDown = 0x20, kMouseMiddleUp = 0x40, kMouseXDown = 0x80,
                   kMouseXUp = 0x100, kMouseWheel = 0x800, kMouseHWheel = 0x1000, kMouseVirtualDesk = 0x4000,
                   kMouseAbsolute = 0x8000;  // MOUSEEVENTF_*
constexpr uint16_t kRiLeftDown = 0x1, kRiLeftUp = 0x2, kRiRightDown = 0x4, kRiRightUp = 0x8, kRiMiddleDown = 0x10,
                   kRiMiddleUp = 0x20, kRiX1Down = 0x40, kRiX1Up = 0x80, kRiX2Down = 0x100, kRiX2Up = 0x200,
                   kRiWheel = 0x400, kRiHWheel = 0x800;  // RI_MOUSE_*
constexpr uint32_t kXButton1 = 1, kXButton2 = 2;

// RAWMOUSE.usButtonFlags for a SendInput mouse event.
inline uint16_t RawButtons(uint32_t flags, uint32_t mouseData) {
    uint16_t f = 0;
    if (flags & kMouseLeftDown) f |= kRiLeftDown;
    if (flags & kMouseLeftUp) f |= kRiLeftUp;
    if (flags & kMouseRightDown) f |= kRiRightDown;
    if (flags & kMouseRightUp) f |= kRiRightUp;
    if (flags & kMouseMiddleDown) f |= kRiMiddleDown;
    if (flags & kMouseMiddleUp) f |= kRiMiddleUp;
    if (flags & kMouseXDown) f |= (mouseData & kXButton2) ? kRiX2Down : (mouseData & kXButton1) ? kRiX1Down : 0;
    if (flags & kMouseXUp) f |= (mouseData & kXButton2) ? kRiX2Up : (mouseData & kXButton1) ? kRiX1Up : 0;
    if (flags & kMouseWheel) f |= kRiWheel;
    else if (flags & kMouseHWheel) f |= kRiHWheel;
    return f;
}

// The test key state's mouse buttons (VK_LBUTTON 1, VK_RBUTTON 2, VK_MBUTTON 4, VK_XBUTTON1 5, VK_XBUTTON2 6):
// calls set(vk, down) for each button the raw flags press or release.
template <class Set>
void ButtonChanges(uint16_t raw, Set&& set) {
    if (raw & kRiLeftDown) set(0x01, true);
    if (raw & kRiLeftUp) set(0x01, false);
    if (raw & kRiRightDown) set(0x02, true);
    if (raw & kRiRightUp) set(0x02, false);
    if (raw & kRiMiddleDown) set(0x04, true);
    if (raw & kRiMiddleUp) set(0x04, false);
    if (raw & kRiX1Down) set(0x05, true);
    if (raw & kRiX1Up) set(0x05, false);
    if (raw & kRiX2Down) set(0x06, true);
    if (raw & kRiX2Up) set(0x06, false);
}

// An absolute SendInput coordinate (0..65535 over the primary monitor, or the virtual desktop with VIRTUALDESK) as a
// screen pixel, as Windows maps it.
inline int FromNormalized(int32_t v, int origin, int size) {
    return origin + static_cast<int>((static_cast<int64_t>(v) * size) >> 16);
}

struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;  // right / bottom exclusive
    bool Empty() const { return right <= left || bottom <= top; }
};

// The test cursor stays inside the game window's client area (the real one could leave it for another window).
inline void ClampToRect(int& x, int& y, const Rect& r) {
    if (r.Empty()) return;
    if (x < r.left) x = r.left;
    if (x > r.right - 1) x = r.right - 1;
    if (y < r.top) y = r.top;
    if (y > r.bottom - 1) y = r.bottom - 1;
}

}  // namespace testinputlogic
