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

namespace {
// A fake Windows display counter, driven like the game drives it: do-while loops, one call a frame at least.
struct Counter {
    int count = 0;
    int calls = 0;
    int operator()(bool show) {
        ++calls;
        return count += show ? 1 : -1;
    }
};

// One frame of the game: `do c = ShowCursor(show); while (show ? c < 0 : c >= 0);` through the hook.
int Frame(Counter& w, bool show) {
    int corrections = 0, c;
    do c = Bounded(show, w, corrections);
    while (show ? c < 0 : c >= 0);
    return c;
}
}  // namespace

TEST_CASE("cursor: the count stays in [-1, 0] under the game's do-while loops") {
    Counter w;
    for (int i = 0; i < 1000; ++i) Frame(w, false);  // gameplay: drifted to -1000 before
    CHECK(w.count == kHiddenCount);
    CHECK(Frame(w, true) == kShownCount);  // a menu: one show is enough
    for (int i = 0; i < 1000; ++i) Frame(w, true);
    CHECK(w.count == kShownCount);
    CHECK(Frame(w, false) == kHiddenCount);
}

TEST_CASE("cursor: a count left off by someone else is brought back") {
    Counter w;
    w.count = -500;
    int corrections = 0;
    CHECK(Bounded(false, w, corrections) == kHiddenCount);
    CHECK(corrections == 500);
    w.count = 300;
    CHECK(Bounded(true, w, corrections) == kShownCount);
    CHECK(corrections == 301);
    w.count = 2;  // a hide that leaves it >= 0: the game's loop calls again
    CHECK(Bounded(false, w, corrections) == 1);
    CHECK(corrections == 0);
}

TEST_CASE("cursor: skipped hide in the background shows from either side") {
    Counter w;
    int corrections = 0;
    w.count = -3869;  // the log's case: 64 shows weren't enough
    CHECK(Shown(w, corrections) == kShownCount);
    w.count = 40;
    CHECK(Shown(w, corrections) == kShownCount);
    w.count = -1;
    CHECK(Shown(w, corrections) == kShownCount);
    CHECK(corrections == 0);
}

TEST_CASE("cursor: corrections per call are capped") {
    Counter w;
    w.count = -100000;
    int corrections = 0;
    Bounded(false, w, corrections);
    CHECK(corrections == kMaxCorrections);
    CHECK(CountInBounds(-1, 0));
    CHECK(CountInBounds(kProbeMin, kProbeMax));
    CHECK_FALSE(CountInBounds(-3, 0));
    CHECK_FALSE(CountInBounds(-1, 2));
}
