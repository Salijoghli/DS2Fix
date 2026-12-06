#include <doctest/doctest.h>

#include "blackbarslogic.h"

using namespace blackbarslogic;

TEST_CASE("Black bars: each setting hides only its own set") {
    CHECK_FALSE(Hide(Kind::Cinematic, false, false));
    CHECK_FALSE(Hide(Kind::Focus, false, false));
    CHECK(Hide(Kind::Cinematic, true, false));
    CHECK_FALSE(Hide(Kind::Focus, true, false));
    CHECK_FALSE(Hide(Kind::Cinematic, false, true));
    CHECK(Hide(Kind::Focus, false, true));
    CHECK(Hide(Kind::Cinematic, true, true));
    CHECK(Hide(Kind::Focus, true, true));
}

TEST_CASE("Black bars: 16:9 cuts to 2.35:1, the lock-on set at 0.4 of that") {
    CHECK(BarHeight(1920, 1080, 1, 1.0f) == doctest::Approx(132.0f).epsilon(0.002));
    CHECK(BarHeight(1920, 1080, 1, 0.4f) == doctest::Approx(52.8f).epsilon(0.002));
    CHECK(BarHeight(2560, 1440, 1, 1.0f) == doctest::Approx(176.0f).epsilon(0.002));
    CHECK(BarHeight(3840, 2160, 1, 0.4f) == doctest::Approx(105.6f).epsilon(0.002));
}

TEST_CASE("Black bars: screens narrower than 1.7:1 are cut to 16:9") {
    CHECK(BarHeight(1920, 1200, 1, 1.0f) == doctest::Approx(60.0f).epsilon(0.002));    // 16:10
    CHECK(BarHeight(1920, 1200, 1, 0.4f) == doctest::Approx(24.0f).epsilon(0.002));
    CHECK(BarHeight(1024, 768, 1, 1.0f) == doctest::Approx(96.0f).epsilon(0.002));     // 4:3
}

TEST_CASE("Black bars: ultrawide screens get none") {
    CHECK(BarHeight(2560, 1080, 1, 1.0f) == 0.0f);  // 64:27 = 2.37:1
    CHECK(BarHeight(3440, 1440, 1, 1.0f) == 0.0f);  // 21.5:9
    CHECK(BarHeight(5120, 1440, 1, 0.4f) == 0.0f);  // 32:9
}

TEST_CASE("Black bars: slide in with the amount, nothing at rest") {
    CHECK(BarHeight(1920, 1080, 0, 1.0f) == 0.0f);
    CHECK(BarHeight(1920, 1080, 0.0001f, 1.0f) == 0.0f);
    CHECK(BarHeight(1920, 1080, 0.5f, 1.0f) == doctest::Approx(66.0f).epsilon(0.002));
    CHECK(BarHeight(0, 0, 1, 1.0f) == 0.0f);
}
