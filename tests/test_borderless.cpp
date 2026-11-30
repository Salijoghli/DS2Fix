#include <doctest/doctest.h>

#include <cstring>

#include "fixes/borderless_style.h"
#include "fixes/resolution_file.h"

using namespace fixes::borderless;

TEST_CASE("BorderlessStyle removes the frame and keeps other flags") {
    DWORD windowed = WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN;
    DWORD s = BorderlessStyle(windowed);
    CHECK((s & WS_POPUP));
    CHECK((s & WS_VISIBLE));
    CHECK((s & WS_CLIPCHILDREN));
    CHECK_FALSE((s & WS_CAPTION));
    CHECK_FALSE((s & WS_THICKFRAME));
    CHECK_FALSE((s & WS_SYSMENU));
    CHECK_FALSE((s & WS_BORDER));
    CHECK(BorderlessStyle(s) == s);  // idempotent
}

TEST_CASE("BorderlessExStyle drops edges and topmost") {
    DWORD ex = WS_EX_APPWINDOW | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_TOPMOST;
    DWORD e = BorderlessExStyle(ex);
    CHECK((e & WS_EX_APPWINDOW));
    CHECK_FALSE((e & WS_EX_WINDOWEDGE));
    CHECK_FALSE((e & WS_EX_CLIENTEDGE));
    CHECK_FALSE((e & WS_EX_TOPMOST));
}

TEST_CASE("GameWantsFrame reads the game's window style") {
    CHECK_FALSE(GameWantsFrame(0x90000000));  // the game's fullscreen style (WS_POPUP | WS_VISIBLE)
    CHECK(GameWantsFrame(0x10CA0000));        // its windowed style (caption, system menu, minimize box)
    CHECK_FALSE(GameWantsFrame(BorderlessStyle(0x10CA0000)));
}

TEST_CASE("CentredIn centres a framed window in the work area and keeps it inside") {
    // 1920x1080 client + frame in a 2560x1400 work area (taskbar at the bottom)
    Placement p = CentredIn(0, 0, 2560, 1400, 1936, 1119);
    CHECK(p.w == 1936);
    CHECK(p.h == 1119);
    CHECK(p.x == (2560 - 1936) / 2);
    CHECK(p.y == (1400 - 1119) / 2);
    // larger than the work area: clamped to it
    p = CentredIn(0, 0, 2560, 1400, 2576, 1479);
    CHECK(p.x == 0);
    CHECK(p.y == 0);
    CHECK(p.w == 2560);
    CHECK(p.h == 1400);
    // a second monitor to the left
    p = CentredIn(-1920, 0, 0, 1040, 1296, 759);
    CHECK(p.x == -1920 + (1920 - 1296) / 2);
    CHECK(p.y == (1040 - 759) / 2);
}

TEST_CASE("FitRect keeps the aspect and centres") {
    Fit same = FitRect(2560, 1440, 2560, 1440);
    CHECK(same.x == 0);
    CHECK(same.y == 0);
    CHECK(same.w == 2560);
    CHECK(same.h == 1440);
    Fit f169 = FitRect(2560, 1440, 1920, 1080);  // same aspect: fills
    CHECK(f169.x == 0);
    CHECK(f169.y == 0);
    CHECK(f169.w == 2560);
    CHECK(f169.h == 1440);
    Fit f1610 = FitRect(2560, 1440, 1920, 1200);  // 16:10 on 16:9: pillarbox
    CHECK(f1610.h == 1440);
    CHECK(f1610.w == 2304);
    CHECK(f1610.x == 128);
    CHECK(f1610.y == 0);
    Fit f219 = FitRect(2560, 1440, 3440, 1440);  // 21:9 on 16:9: letterbox
    CHECK(f219.w == 2560);
    CHECK(f219.h == 1072);
    CHECK(f219.x == 0);
    CHECK(f219.y == 184);
    Fit f43 = FitRect(1920, 1080, 1024, 768);
    CHECK(f43.w == 1440);
    CHECK(f43.x == 240);
}

TEST_CASE("Client and back buffer coordinates map both ways") {
    Fit f = FitRect(2560, 1440, 1920, 1200);  // x 128..2432
    CHECK(ClientToBuffer(128, f.x, f.w, 1920) == 0);
    CHECK(ClientToBuffer(0, f.x, f.w, 1920) == 0);          // on the bar: clamped
    CHECK(ClientToBuffer(2559, f.x, f.w, 1920) == 1919);    // on the bar: clamped
    CHECK(ClientToBuffer(1280, f.x, f.w, 1920) == 960);     // centre
    CHECK(ClientToBuffer(720, f.y, f.h, 1200) == 600);
    CHECK(BufferToClient(960, f.x, f.w, 1920) == 1280);
    for (int b = 0; b < 1920; b += 37) CHECK(ClientToBuffer(BufferToClient(b, f.x, f.w, 1920), f.x, f.w, 1920) == b);
    for (int b = 0; b < 1200; b += 29) CHECK(ClientToBuffer(BufferToClient(b, f.y, f.h, 1200), f.y, f.h, 1200) == b);
    // identity at native size
    for (int c = 0; c < 2560; c += 101) CHECK(ClientToBuffer(c, 0, 2560, 2560) == c);
    for (int c = 0; c < 2560; c += 101) CHECK(BufferToClient(c, 0, 2560, 2560) == c);
}

#include "fixes/resolution_file.h"

TEST_CASE("ParseOptions reads the Video Resolution from options.dopt") {
    // the file from the test PC (2560x1440, fullscreen, version 13)
    const uint8_t file[] = {0x44, 0x4f, 0x50, 0x54, 0x00, 0x0d, 0x00, 0x00, 0x00, 0x64, 0x64, 0x64, 0x64, 0x04,
                            0x03, 0x21, 0x21, 0x01, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00,
                            0x01, 0x00, 0x01, 0x00, 0x01, 0x37, 0x00, 0x00, 0x00, 0xa0, 0x05, 0x00, 0x00, 0x00,
                            0x0a, 0x00, 0x00, 0xc7, 0x4b, 0x87, 0x3f, 0x03, 0x01, 0x03, 0x00};
    static_assert(sizeof file == 53);
    auto r = fixes::resolution::ParseOptions(file, sizeof file);
    CHECK(r.ok);
    CHECK(r.width == 2560);
    CHECK(r.height == 1440);
    CHECK(r.fullscreen);
    CHECK(r.vsync);
    CHECK(r.version == 13);
    uint8_t edited[sizeof file];
    std::memcpy(edited, file, sizeof file);
    edited[0x25] = 0xb0, edited[0x26] = 0x04;  // 1200
    edited[0x29] = 0x80, edited[0x2a] = 0x07;  // 1920
    edited[0x17] = 0, edited[0x18] = 0;  // Fullscreen, VSync off
    r = fixes::resolution::ParseOptions(edited, sizeof edited);
    CHECK(r.ok);
    CHECK_FALSE(r.fullscreen);
    CHECK_FALSE(r.vsync);
    CHECK(r.width == 1920);
    CHECK(r.height == 1200);
    edited[0] = 'X';
    CHECK_FALSE(fixes::resolution::ParseOptions(edited, sizeof edited).ok);
    CHECK_FALSE(fixes::resolution::ParseOptions(file, 40).ok);
}
