#include <doctest/doctest.h>

#include "introlologic.h"

using introlologic::LogoPhase;

TEST_CASE("intro probe: logo phase") {
    // before the first logo: not yet
    CHECK_FALSE(LogoPhase(1.0, -1, 0, 0, -1, -1));
    CHECK_FALSE(LogoPhase(1.0, 1.5, 1, 0, -1, -1));
    // a logo playing
    CHECK(LogoPhase(1.6, 1.5, 1, 0, -1, -1));
    // 0.3 s after the last one finished
    CHECK(LogoPhase(1.9, 1.5, 1, 1, 1.7, -1));
    CHECK_FALSE(LogoPhase(2.01, 1.5, 1, 1, 1.7, -1));
    // the loading screen ends it at once
    CHECK_FALSE(LogoPhase(1.85, 1.5, 1, 1, 1.7, 1.8));
    // 2026-12-10: a logo opened after the loading screen began (still unfinished, then finished later) stays outside
    CHECK_FALSE(LogoPhase(1.88, 1.72, 3, 2, 1.81, 1.812));
    CHECK_FALSE(LogoPhase(2.15, 1.72, 3, 3, 1.896, 1.812));
    // the loading screen before the first logo (loadingAt is only set after a logo) - the phase is the logos' own
    CHECK(LogoPhase(1.75, 1.72, 2, 1, 1.727, -1));
}
