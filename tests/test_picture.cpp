#include <doctest/doctest.h>

#include "picturelogic.h"

using namespace picturelogic;

TEST_CASE("picture adjust: defaults skip the pass") {
    CHECK_FALSE(Changes(Adjust{}));
    CHECK(Changes(Adjust{1.1f, 1, 1}));
    CHECK(Changes(Adjust{1, 0.9f, 1}));
    CHECK(Changes(Adjust{1, 1, 1.5f}));
}

TEST_CASE("picture adjust: range") {
    Adjust a = Clamped({0.1f, 3.0f, 1.2f});
    CHECK(a.brightness == doctest::Approx(0.5f));
    CHECK(a.contrast == doctest::Approx(1.5f));
    CHECK(a.saturation == doctest::Approx(1.2f));
}

TEST_CASE("photo mode: photo values multiply the gameplay ones") {
    Adjust c = Combine({1.2f, 0.8f, 1.0f}, {1.0f, 1.5f, 0.0f});
    CHECK(c.brightness == doctest::Approx(1.2f));
    CHECK(c.contrast == doctest::Approx(1.2f));
    CHECK(c.saturation == doctest::Approx(0.0f));  // black and white photo stays black and white
    Adjust same = Combine({}, {0.7f, 1.3f, 1.1f});  // gameplay at the defaults: the photo look as before
    CHECK(same.brightness == doctest::Approx(0.7f));
    CHECK(same.contrast == doctest::Approx(1.3f));
    CHECK(same.saturation == doctest::Approx(1.1f));
}

TEST_CASE("antialiasing setting") {
    CHECK(ParseAa(L"SMAA") == Aa::Smaa);
    CHECK(ParseAa(L"smaa") == Aa::Smaa);
    CHECK(ParseAa(L"Off") == Aa::Off);
    CHECK(ParseAa(L"FXAA") == Aa::Off);
    CHECK(ParseAa(nullptr) == Aa::Off);
}
