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

TEST_CASE("textscroll: movie URLs are matched decoded and in lower case") {
    CHECK(UrlKey("ui%5finventory/charactermenu%5fskills") == "ui_inventory/charactermenu_skills");
    CHECK(UrlKey("UI%5FInventory/CharacterMenu_Character.swf") == "ui_inventory/charactermenu_character.swf");
    CHECK(UrlKey("a%2") == "a%2");   // cut escape kept
    CHECK(UrlKey("a%zz") == "a%zz"); // not hex
    CHECK(UrlKey("") == "");
}

TEST_CASE("textscroll: dragging the scroll bar") {
    // a 200 px bar with a 20 px thumb: its centre travels from 10 to 190
    CHECK(DragFraction(10, 200, 20) == doctest::Approx(0));
    CHECK(DragFraction(100, 200, 20) == doctest::Approx(0.5));
    CHECK(DragFraction(190, 200, 20) == doctest::Approx(1));
    CHECK(DragFraction(-50, 200, 20) == 0);    // above the bar
    CHECK(DragFraction(500, 200, 20) == 1);    // below it
    CHECK(DragFraction(50, 200, 0) == doctest::Approx(0.25));  // thumb size unknown
    CHECK(DragFraction(50, 20, 20) == 0);      // no travel
    CHECK(DragFraction(50, 0, 0) == 0);
    CHECK(DraggedY(0, 400, 100) == 0);
    CHECK(DraggedY(1, 400, 100) == doctest::Approx(-300));
    CHECK(DraggedY(0.5, 400, 100) == doctest::Approx(-150));
    CHECK(DraggedY(2, 400, 100) == doctest::Approx(-300));
    CHECK(DraggedY(1, 80, 100) == 0);          // fits: nothing to scroll
    // the scroll bar position the component would show agrees with the text
    CHECK(ScrollbarPosition(DraggedY(1, 400, 100), 400, 100) == doctest::Approx(400));
}

TEST_CASE("textscroll: the last line is visible at the end only") {
    CHECK(EndVisible(-300, 400, 100));
    CHECK_FALSE(EndVisible(-200, 400, 100));
    CHECK(EndVisible(0, 80, 100));
    CHECK(EndVisible(ScrolledY(0, 400, 100, -1000), 400, 100));
}
