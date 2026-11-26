#include <doctest/doctest.h>

#include "fixes/borderless_style.h"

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
