// The game's confirmation box sized to its text (popuplogic.h).
#include <doctest/doctest.h>

#include "popuplogic.h"

using namespace popuplogic;

TEST_CASE("popup: recognised by the text fields' places as the game reads them") {
    CHECK(IsPopup(175, 247));              // read in the game, Quit and Restart from checkpoint
    CHECK_FALSE(IsPopup(177, 249));        // the SWF's tags: never what `_y` reads
    CHECK_FALSE(IsPopup(175, 120));
    CHECK_FALSE(IsPopup(0, 0));
}

TEST_CASE("popup: rows by the movie's selection mode") {
    CHECK(Rows(0) == 2);
    CHECK(Rows(1) == 2);
    CHECK(Rows(2) == 1);
    CHECK(Rows(-2) == 0);  // the movie's start
}

TEST_CASE("popup: rows a normal gap under the question, the frame closer") {
    const Fitted two = Fit(46.3, 2);  // the Quit question: two lines
    CHECK(two.textEnd == doctest::Approx(297.3));
    CHECK(two.yes == 323);
    CHECK(two.no == 359);
    CHECK(two.bottom == 426);
    const Fitted one = Fit(23.15, 2);
    CHECK(one.yes < two.yes);
    CHECK(one.bottom < two.bottom);
    CHECK(Fit(46.3, 1).bottom == two.bottom - kButtonStep);  // Accept alone
    // A question that fills its field: the movie's own layout at most.
    const Fitted full = Fit(121, 2);
    CHECK(full.yes == kYesY);
    CHECK(full.no == kNoY);
    CHECK(full.bottom <= kFrameBottom);
}
