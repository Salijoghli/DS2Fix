#pragma once
// IntroTest (src/introtest.cpp): the logo phase rule, unit tested (tests/test_introlo.cpp).
//
// The logo phase is when a lit picture must not show: from the first logo until 0.3 s after the last one finished.
// It ends as soon as the loading screen starts (the title's fade-in that follows is the game's own picture). On a quick
// start a logo can still be opened (and skipped at once) after the loading screen has begun (2026-12-10, regression
// runs: the Gunfire logo opened at t 1.878, loading at 1.812): that must not reopen the phase, else the fade-in counts
// as a lit logo frame.
namespace introlologic {
inline constexpr double kAfterLastLogo = 0.3;

// t: seconds since start; firstLogo / lastLogoDone / loadingAt: -1 = not yet; logos opened / finished so far.
inline bool LogoPhase(double t, double firstLogo, int logos, int finished, double lastLogoDone, double loadingAt) {
    if (firstLogo < 0 || t < firstLogo) return false;
    if (loadingAt >= 0 && t >= loadingAt) return false;  // the loading screen ends it, whatever logo comes after
    if (finished < logos) return true;
    return lastLogoDone >= 0 && t < lastLogoDone + kAfterLastLogo;
}
}  // namespace introlologic
