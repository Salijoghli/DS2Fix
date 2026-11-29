#include <doctest/doctest.h>

#include "cursorlogic.h"

using namespace cursorlogic;

TEST_CASE("cursor: the game's hide is skipped only while another window is active") {
    CHECK(KeepVisible(false, false));
    CHECK_FALSE(KeepVisible(false, true));  // gameplay with the game in front: the game hides it
    CHECK_FALSE(KeepVisible(true, false));  // a show always goes through
    CHECK_FALSE(KeepVisible(true, true));
    CHECK(kSkippedHideResult < 0);  // ends the game's `while (ShowCursor(FALSE) >= 0)` loop
}

TEST_CASE("cursor: problems per sample") {
    Sample menu{true, false, true, true, true};
    CHECK(Problem(menu) == nullptr);

    Sample hidden = menu;
    hidden.showing = false;
    CHECK(Problem(hidden) != nullptr);

    Sample noShape = menu;  // what the F2 menu left behind before the fix
    noShape.shapeSet = false;
    CHECK(Problem(noShape) != nullptr);

    Sample gameplay{true, false, false, false, true};
    CHECK(Problem(gameplay) == nullptr);

    Sample away = hidden;  // another window is active: GetCursorInfo is about that window
    away.gameActive = false;
    CHECK(Problem(away) == nullptr);

    Sample f2{true, true, true, false, false};  // F2 draws its own cursor
    CHECK(Problem(f2) == nullptr);
    f2.showing = f2.shapeSet = true;
    CHECK(Problem(f2) != nullptr);
}
