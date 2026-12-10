#include <doctest/doctest.h>

#include <windows.h>

#include "testinputlogic.h"

using namespace testinputlogic;

namespace {
// A US layout's MapVirtualKey for the keys used below.
unsigned ToVk(unsigned scan) {
    switch (scan) {
        case 0x2A: return VK_LSHIFT;
        case 0x36: return VK_RSHIFT;
        case 0x1D: return VK_LCONTROL;
        case 0xE01D: return VK_RCONTROL;
        case 0x38: return VK_LMENU;
        case 0xE038: return VK_RMENU;
        case 0x39: return VK_SPACE;
        case 0x11: return 'W';
        case 0x1E: return 'A';
        case 0xE048: return VK_UP;
        case 0x48: return VK_NUMPAD8;
        case 0x44: return VK_F10;
        case 0x01: return VK_ESCAPE;
        default: return 0;
    }
}
unsigned ToScan(unsigned vk) {
    switch (vk) {
        case VK_SHIFT: case VK_LSHIFT: return 0x2A;
        case VK_RSHIFT: return 0x36;
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return 0x1D;
        case VK_MENU: case VK_LMENU: case VK_RMENU: return 0x38;
        case VK_SPACE: return 0x39;
        case 'W': return 0x11;
        case VK_UP: return 0x48;
        case VK_F2: return 0x3C;
        default: return 0;
    }
}
Key FromKey(uint16_t vk, uint16_t scan, uint32_t flags) { return FromKeybd(vk, scan, flags, ToVk, ToScan); }
}  // namespace

TEST_CASE("testinput: the constants match Windows'") {
    CHECK(kKeyExtended == KEYEVENTF_EXTENDEDKEY);
    CHECK(kKeyUp == KEYEVENTF_KEYUP);
    CHECK(kKeyUnicode == KEYEVENTF_UNICODE);
    CHECK(kKeyScancode == KEYEVENTF_SCANCODE);
    CHECK(kRiBreak == RI_KEY_BREAK);
    CHECK(kRiE0 == RI_KEY_E0);
    CHECK(kWmKeyDown == WM_KEYDOWN);
    CHECK(kWmKeyUp == WM_KEYUP);
    CHECK(kWmChar == WM_CHAR);
    CHECK(kWmSysKeyDown == WM_SYSKEYDOWN);
    CHECK(kWmSysKeyUp == WM_SYSKEYUP);
    CHECK(kVkLShift == VK_LSHIFT);
    CHECK(kVkRMenu == VK_RMENU);
    CHECK(kMouseMove == MOUSEEVENTF_MOVE);
    CHECK(kMouseLeftDown == MOUSEEVENTF_LEFTDOWN);
    CHECK(kMouseXUp == MOUSEEVENTF_XUP);
    CHECK(kMouseWheel == MOUSEEVENTF_WHEEL);
    CHECK(kMouseHWheel == MOUSEEVENTF_HWHEEL);
    CHECK(kMouseVirtualDesk == MOUSEEVENTF_VIRTUALDESK);
    CHECK(kMouseAbsolute == MOUSEEVENTF_ABSOLUTE);
    CHECK(kRiLeftDown == RI_MOUSE_LEFT_BUTTON_DOWN);
    CHECK(kRiMiddleUp == RI_MOUSE_MIDDLE_BUTTON_UP);
    CHECK(kRiX2Up == RI_MOUSE_BUTTON_5_UP);
    CHECK(kRiWheel == RI_MOUSE_WHEEL);
    CHECK(kRiHWheel == RI_MOUSE_HWHEEL);
    CHECK(kXButton2 == XBUTTON2);
}

TEST_CASE("testinput: probe flag files make a test session") {
    CHECK(IsProbeFlag(L"DS2Fix_devtest"));
    CHECK(IsProbeFlag(L"DS2Fix_hudalwaystest"));
    CHECK(IsProbeFlag(L"ds2fix_SWINGTEST"));
    CHECK(IsProbeFlag(L"DS2Fix_x_1test"));
    CHECK_FALSE(IsProbeFlag(L"DS2Fix_test"));          // no name
    CHECK_FALSE(IsProbeFlag(L"DS2Fix_devtest.txt"));   // an extension
    CHECK_FALSE(IsProbeFlag(L"DS2Fix_devcmd"));        // the dev command file isn't a probe
    CHECK_FALSE(IsProbeFlag(L"DS2Fix.ini"));
    CHECK_FALSE(IsProbeFlag(L"DS2Fix_dev-test"));
    CHECK_FALSE(IsProbeFlag(L"DS2Fix_devtest_captures"));
}

TEST_CASE("testinput: the tools' message round-trips and has the documented layout") {
    Msg k;
    k.kind = kKey;
    k.flags = kKeyScancode | kKeyExtended | kKeyUp;
    k.scan = 0x48;
    k.vk = 0;
    uint64_t wp = 0, lp = 0;
    Encode(k, wp, lp);
    CHECK(wp == (1ull | (0xBull << 8) | (0x48ull << 32)));  // drv.py / play.ps1 build exactly this
    CHECK(lp == 0);
    Msg d = Decode(wp, lp);
    CHECK(d.kind == kKey);
    CHECK(d.flags == k.flags);
    CHECK(d.scan == 0x48);

    Msg m;
    m.kind = kMouse;
    m.flags = kMouseWheel;
    m.data = static_cast<uint32_t>(-120);
    m.x = -5;
    m.y = 7;
    Encode(m, wp, lp);
    CHECK(lp == (0xFFFFFFFBull | (7ull << 32)));
    d = Decode(wp, lp);
    CHECK(d.kind == kMouse);
    CHECK(static_cast<int32_t>(d.data) == -120);
    CHECK(d.x == -5);
    CHECK(d.y == 7);

    Msg s;
    s.kind = kShot;
    s.data = 123456789;
    Encode(s, wp, lp);
    CHECK(Decode(wp, lp).data == 123456789);

    Msg c;
    c.kind = kCursor;
    c.x = 2559;
    c.y = -10;  // a monitor left of / above the primary one
    Encode(c, wp, lp);
    d = Decode(wp, lp);
    CHECK(d.x == 2559);
    CHECK(d.y == -10);

    // The virtual pad, as drv.pad packs it by hand: A + LB, LT 255, RT 0, LX -32768, LY 32767, RX 0, RY -1.
    uint64_t pwp = 5ull | (uint64_t(0x1100) | uint64_t(255) << 16) << 32;
    uint64_t plp = uint64_t(0x8000) | uint64_t(0x7FFF) << 16 | uint64_t(0) << 32 | uint64_t(0xFFFF) << 48;
    d = Decode(pwp, plp);
    CHECK(d.kind == kPad);
    PadState p = PadOf(d);
    CHECK(p.buttons == 0x1100);
    CHECK(p.lt == 255);
    CHECK(p.rt == 0);
    CHECK(p.lx == -32768);
    CHECK(p.ly == 32767);
    CHECK(p.rx == 0);
    CHECK(p.ry == -1);

    CHECK(Decode(9, 0).kind == kNone);
    CHECK(Decode(0, 0).kind == kNone);
}

TEST_CASE("testinput: a SendInput key becomes the raw key the game reads") {
    SUBCASE("by scan code, as the session tools and most probes send it") {
        Key k = FromKey(0, 0x11, kKeyScancode);
        CHECK(k.vk == 'W');
        CHECK(k.rawVk == 'W');
        CHECK(k.make == 0x11);
        CHECK_FALSE(k.e0);
        CHECK(k.riFlags == 0);
        CHECK(KeyMessage(k, false) == WM_KEYDOWN);
        Key up = FromKey(0, 0x11, kKeyScancode | kKeyUp);
        CHECK(up.riFlags == RI_KEY_BREAK);
        CHECK(KeyMessage(up, false) == WM_KEYUP);
    }
    SUBCASE("an extended scan code: the arrow, not the numpad key") {
        Key k = FromKey(0, 0x48, kKeyScancode | kKeyExtended);
        CHECK(k.vk == VK_UP);
        CHECK(k.e0);
        CHECK(k.riFlags == RI_KEY_E0);
        CHECK(FromKey(0, 0x48, kKeyScancode).vk == VK_NUMPAD8);
        CHECK(FromKey(0, 0xE048, kKeyScancode).vk == VK_UP);  // MAPVK_VK_TO_VSC_EX's form
    }
    SUBCASE("by virtual key: the scan code filled in, arrows extended") {
        Key k = FromKey(VK_UP, 0, 0);
        CHECK(k.make == 0x48);
        CHECK(k.e0);
        Key f2 = FromKey(VK_F2, 0, 0);
        CHECK(f2.make == 0x3C);
        CHECK_FALSE(f2.e0);
    }
    SUBCASE("modifiers: the side for the key state, the generic key for the game") {
        Key ls = FromKey(VK_LSHIFT, 0, 0);
        CHECK(ls.vk == VK_LSHIFT);
        CHECK(ls.rawVk == VK_SHIFT);
        CHECK(ls.make == 0x2A);
        Key rs = FromKey(VK_RSHIFT, 0, 0);
        CHECK(rs.vk == VK_RSHIFT);
        CHECK(rs.rawVk == VK_SHIFT);
        CHECK(rs.make == 0x36);
        Key gs = FromKey(VK_SHIFT, 0, 0);
        CHECK(gs.vk == VK_LSHIFT);
        Key rc = FromKey(VK_RCONTROL, 0, 0);
        CHECK(rc.rawVk == VK_CONTROL);
        CHECK(rc.e0);
        Key ra = FromKey(0, 0x38, kKeyScancode | kKeyExtended);
        CHECK(ra.vk == VK_RMENU);
        CHECK(ra.rawVk == VK_MENU);
        Key la = FromKey(0, 0x38, kKeyScancode);
        CHECK(la.vk == VK_LMENU);
        CHECK(KeyMessage(la, false) == WM_SYSKEYDOWN);  // Alt itself
    }
    SUBCASE("Alt held, F10: system key messages") {
        Key w = FromKey(0, 0x11, kKeyScancode);
        CHECK(KeyMessage(w, true) == WM_SYSKEYDOWN);
        CHECK(KeyMessage(FromKey(0, 0x44, kKeyScancode), false) == WM_SYSKEYDOWN);
    }
    SUBCASE("a character (KEYEVENTF_UNICODE)") {
        Key k = FromKey(0, L'x', kKeyUnicode);
        CHECK(k.unicode);
        CHECK(k.ch == L'x');
        CHECK_FALSE(k.up);
    }
}

TEST_CASE("testinput: the key message's lParam") {
    Key w = FromKey(0, 0x11, kKeyScancode);
    uint32_t lp = KeyMessageLParam(w, false, false);
    CHECK((lp & 0xFFFF) == 1);
    CHECK(((lp >> 16) & 0xFF) == 0x11);
    CHECK((lp & kTestKeyMarker) != 0);
    CHECK((lp & (1u << 30)) == 0);
    CHECK((KeyMessageLParam(w, false, true) & (1u << 30)) != 0);  // auto-repeat: down before
    Key up = FromKey(0, 0x11, kKeyScancode | kKeyUp);
    CHECK((KeyMessageLParam(up, false, true) >> 30) == 3);
    CHECK((KeyMessageLParam(w, true, false) & (1u << 29)) != 0);  // Alt held
    Key arrow = FromKey(VK_UP, 0, 0);
    CHECK((KeyMessageLParam(arrow, false, false) & (1u << 24)) != 0);
}

TEST_CASE("testinput: mouse buttons and the wheel") {
    CHECK(RawButtons(MOUSEEVENTF_LEFTDOWN, 0) == RI_MOUSE_LEFT_BUTTON_DOWN);
    CHECK(RawButtons(MOUSEEVENTF_RIGHTUP, 0) == RI_MOUSE_RIGHT_BUTTON_UP);
    CHECK(RawButtons(MOUSEEVENTF_MIDDLEDOWN | MOUSEEVENTF_MIDDLEUP, 0) ==
          (RI_MOUSE_MIDDLE_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_UP));
    CHECK(RawButtons(MOUSEEVENTF_XDOWN, XBUTTON1) == RI_MOUSE_BUTTON_4_DOWN);
    CHECK(RawButtons(MOUSEEVENTF_XUP, XBUTTON2) == RI_MOUSE_BUTTON_5_UP);
    CHECK(RawButtons(MOUSEEVENTF_WHEEL, static_cast<uint32_t>(-120)) == RI_MOUSE_WHEEL);
    CHECK(RawButtons(MOUSEEVENTF_MOVE, 0) == 0);
    int states[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    ButtonChanges(RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_5_DOWN,
                  [&](int vk, bool down) { states[vk] = down ? 1 : 0; });
    CHECK(states[VK_LBUTTON] == 1);
    CHECK(states[VK_MBUTTON] == 0);
    CHECK(states[VK_XBUTTON2] == 1);
    CHECK(states[VK_RBUTTON] == -1);
}

TEST_CASE("testinput: the test cursor") {
    CHECK(FromNormalized(0, 0, 2560) == 0);
    CHECK(FromNormalized(32768, 0, 2560) == 1280);
    CHECK(FromNormalized(65535, 0, 2560) == 2559);
    CHECK(FromNormalized(32768, -1920, 4480) == 320);
    Rect r{100, 50, 2660, 1490};
    int x = 50, y = 2000;
    ClampToRect(x, y, r);
    CHECK(x == 100);
    CHECK(y == 1489);
    x = 500, y = 600;
    ClampToRect(x, y, r);
    CHECK(x == 500);
    CHECK(y == 600);
    x = -5, y = -5;
    ClampToRect(x, y, Rect{});  // no window yet: unchanged
    CHECK(x == -5);
}
