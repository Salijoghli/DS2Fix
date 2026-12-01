#include <doctest/doctest.h>

#include "enemyinfologic.h"

using namespace enemyinfo;

TEST_CASE("Boss info: settings text") {
    CHECK(ParseName(L"Top") == NameMode::Top);
    CHECK(ParseName(L"top") == NameMode::Top);
    CHECK(ParseName(L"Game") == NameMode::Game);
    CHECK(ParseName(L"") == NameMode::Game);
    CHECK(ParseName(L"Always") == NameMode::Game);  // unknown: the game's own behaviour
    CHECK(ParseName(nullptr) == NameMode::Game);
    CHECK(ParseLevel(L"Looking") == LevelMode::Looking);
    CHECK(ParseLevel(L"NEVER") == LevelMode::Never);
    CHECK(ParseLevel(L"Game") == LevelMode::Game);
    CHECK(ParseLevel(L"x") == LevelMode::Game);
    for (auto c : kNameChoices) CHECK(std::wcscmp(c, kNameChoices[static_cast<int>(ParseName(c))]) == 0);
    for (auto c : kLevelChoices) CHECK(std::wcscmp(c, kLevelChoices[static_cast<int>(ParseLevel(c))]) == 0);
}

TEST_CASE("Boss info: level shown by mode") {
    for (bool locked : {false, true})
        for (bool looking : {false, true}) {
            CHECK(ShowLevel(LevelMode::Game, locked, looking) == locked);
            CHECK(ShowLevel(LevelMode::Looking, locked, looking) == (locked || looking));
            CHECK_FALSE(ShowLevel(LevelMode::Never, locked, looking));
        }
}

TEST_CASE("Boss info: label only for a boss with its bar on screen") {
    CHECK(ShowLabel(NameMode::Top, true, false, true, true));
    CHECK_FALSE(ShowLabel(NameMode::Game, true, false, true, true));
    CHECK_FALSE(ShowLabel(NameMode::Top, false, false, true, true));   // menu, dialogue, cutscene, loading
    CHECK_FALSE(ShowLabel(NameMode::Top, true, true, true, true));     // HUD hidden
    CHECK_FALSE(ShowLabel(NameMode::Top, true, false, false, true));   // no boss (regular enemies: never)
    CHECK_FALSE(ShowLabel(NameMode::Top, true, false, true, false));   // boss bar not shown / hidden
}

TEST_CASE("Boss info: at the top, under the boss bar when the bar is up there") {
    CHECK(LabelY(false, -1, -1) == kLabelTop);
    CHECK(LabelY(true, 610, 640) == kLabelTop);            // the game's bar: bottom centre
    CHECK(LabelY(true, 20, 44) == 44 + kLabelGap);         // bars at the top (bottom HUD corners)
    CHECK(LabelY(true, kLabelTop + kLabelHeight + kLabelGap, 120) == kLabelTop);  // just clear of it
    double y = LabelY(true, 12, 40);
    CHECK((y >= 40 || y + kLabelHeight <= 12));            // never overlapping
}

TEST_CASE("Boss info: looking = near the camera's axis") {
    float cam[3] = {0, 0, 0}, fwd[3] = {1, 0, 0};
    float ahead[3] = {1000, 0, 0}, side[3] = {1000, 1000, 0}, behind[3] = {-1000, 0, 0}, up[3] = {1000, 0, 100};
    CHECK(AngleFromView(cam, fwd, ahead) == doctest::Approx(0).epsilon(0.01));
    CHECK(AngleFromView(cam, fwd, side) == doctest::Approx(45).epsilon(0.01));
    CHECK(AngleFromView(cam, fwd, behind) == doctest::Approx(180).epsilon(0.01));
    CHECK(AngleFromView(cam, fwd, up) == doctest::Approx(5.71).epsilon(0.01));
    CHECK(AngleFromView(cam, fwd, cam) == 180.f);  // degenerate
    float zero[3] = {0, 0, 0};
    CHECK(AngleFromView(cam, zero, ahead) == 180.f);
    CHECK(Looking(5.7f, kDefaultLookDegrees));
    CHECK_FALSE(Looking(45, kDefaultLookDegrees));
}

TEST_CASE("Boss info: camera axes from the game's matrix") {
    // Rows right, up, back, position; looking along +X from (100, 200, 300): back = -X.
    float m[16] = {0, 1, 0, 0, 0, 0, 1, 0, -1, 0, 0, 0, 100, 200, 300, 1};
    float pos[3], fwd[3];
    REQUIRE(CameraFromMatrix(m, pos, fwd));
    CHECK(pos[0] == 100);
    CHECK(pos[2] == 300);
    CHECK(fwd[0] == doctest::Approx(1));
    float ahead[3] = {1100, 200, 300};
    CHECK(AngleFromView(pos, fwd, ahead) == doctest::Approx(0).epsilon(0.01));
    // Transposed (columns), translation in the last column.
    float t[16] = {0, 0, -1, 100, 1, 0, 0, 200, 0, 1, 0, 300, 0, 0, 0, 1};
    REQUIRE(CameraFromMatrix(t, pos, fwd));
    CHECK(pos[1] == 200);
    CHECK(fwd[0] == doctest::Approx(1));
    float zero[16] = {};
    CHECK_FALSE(CameraFromMatrix(zero, pos, fwd));  // run28: a zero matrix gave angle 180 every frame
}

TEST_CASE("Boss info: locked on only while the reticle is on screen") {
    CHECK(ReticleOn(true, 1.f));
    CHECK_FALSE(ReticleOn(false, 1.f));
    CHECK_FALSE(ReticleOn(true, 0.f));
}

TEST_CASE("Boss info: label text and glyph check") {
    CHECK(LabelText("Gharn", 9, true) == "Gharn  Lv 9");
    CHECK(LabelText("Gharn", 9, false) == "Gharn");
    CHECK(LabelText("Gharn", 0, true) == "Gharn");  // level not known
    CHECK(GlyphsDrawn(96, 30));        // a real font: M much wider than i
    CHECK_FALSE(GlyphsDrawn(54, 54));  // the same box for every letter
    CHECK_FALSE(GlyphsDrawn(60, 50));
    CHECK_FALSE(GlyphsDrawn(0, 0));
}
