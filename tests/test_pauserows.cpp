#include <doctest/doctest.h>

#include "pauserowslogic.h"

using namespace pauserows;

TEST_CASE("pause rows: a new pause movie at the last one's address is a new opening") {
    CHECK(SameOpening(true, true));          // the movie that got the rows, drawn again
    CHECK_FALSE(SameOpening(true, false));   // new movie, reused address (PauseTest opening 7)
    CHECK_FALSE(SameOpening(false, true));
    CHECK_FALSE(SameOpening(false, false));
}

TEST_CASE("pause rows: the rows-at-draw fallback adds rows once per movie, only to the pause list") {
    CHECK(AddLate(false, 5, true));          // calls hidden, new movie (whatever its address)
    CHECK_FALSE(AddLate(true, 8, true));     // already has DS2Fix's rows
    CHECK_FALSE(AddLate(false, 3, false));   // another list dialog (no Quit row)
    CHECK_FALSE(AddLate(false, 0, true));
    CHECK_FALSE(AddLate(false, 64, true));
}
