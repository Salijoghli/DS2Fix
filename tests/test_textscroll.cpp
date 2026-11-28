#include <doctest/doctest.h>

#include "textscroll.h"

using namespace textscroll;

TEST_CASE("textscroll: wheel moves the text a quarter box per notch, clamped") {
    // 400 px of text in a 100 px box: range 300, step 25.
    CHECK(ScrolledY(0, 400, 100, -1) == doctest::Approx(-25));
    CHECK(ScrolledY(-25, 400, 100, 1) == doctest::Approx(0));
    CHECK(ScrolledY(0, 400, 100, 1) == doctest::Approx(0));        // already at the top
    CHECK(ScrolledY(-290, 400, 100, -1) == doctest::Approx(-300));  // stops at the end
    CHECK(ScrolledY(0, 400, 100, -100) == doctest::Approx(-300));
    CHECK(ScrolledY(0, 400, 20, -1) == doctest::Approx(-12));       // small box: at least 12 px
}

TEST_CASE("textscroll: text that fits does not scroll") {
    CHECK(ScrolledY(0, 80, 100, -3) == 0);
    CHECK(ScrolledY(-5, 100, 100, 1) == 0);
    CHECK(ScrollbarPosition(0, 80, 100) == 0);
}

TEST_CASE("textscroll: scroll bar position matches the component's formula") {
    CHECK(ScrollbarPosition(0, 400, 100) == doctest::Approx(0));
    CHECK(ScrollbarPosition(-150, 400, 100) == doctest::Approx(200));
    CHECK(ScrollbarPosition(-300, 400, 100) == doctest::Approx(400));
}

TEST_CASE("textscroll: pointer inside a rectangle with margin") {
    CHECK(Inside(10, 10, 0, 0, 100, 50, 0));
    CHECK(Inside(-3, 52, 0, 0, 100, 50, 4));
    CHECK_FALSE(Inside(-5, 10, 0, 0, 100, 50, 4));
    CHECK_FALSE(Inside(50, 60, 0, 0, 100, 50, 4));
    CHECK_FALSE(Inside(0, 0, 0, 0, 0, 50, 4));  // no size: never inside
}

TEST_CASE("textscroll: _target to dotted path") {
    CHECK(TargetToPath("/m_PageMC/m_Info/m_DescriptionText") == "_root.m_PageMC.m_Info.m_DescriptionText");
    CHECK(TargetToPath("/") == "_root");
    CHECK(TargetToPath("") == "");
    CHECK(TargetToPath("_level0.a") == "");
    CHECK(TargetToPath("/a//b") == "");
    CHECK(TargetToPath("/a/") == "");
}
