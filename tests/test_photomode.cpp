#include <doctest/doctest.h>

#include "photomodelogic.h"

using namespace photomodelogic;

TEST_CASE("photomode: the pause menu row while leaving (photomodelogic.h)") {
    // Offered while idle and while the pause menu photo mode left for is opening again (built before the wait ends).
    CHECK(RowOffered(St::Idle));
    CHECK(RowOffered(St::Reopen));
    CHECK_FALSE(RowOffered(St::Entering));
    CHECK_FALSE(RowOffered(St::Active));
    CHECK_FALSE(RowOffered(St::Releasing));
    // The reopen wait ends once the game is paused after DS2Fix's Esc, or at once when the row was chosen meanwhile.
    CHECK(EndReopen(true, true, false));
    CHECK_FALSE(EndReopen(true, false, false));  // paused, but not by the reopening press yet
    CHECK_FALSE(EndReopen(false, true, false));  // pressed, the menu not open yet
    CHECK(EndReopen(false, false, true));
    CHECK(EndReopen(true, true, true));
}
