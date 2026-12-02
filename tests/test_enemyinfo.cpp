#include <doctest/doctest.h>

#include <string>

#include "enemyinfologic.h"

using namespace enemyinfo;

TEST_CASE("Boss name: settings text") {
    CHECK(ParseName(L"Top") == NameMode::Top);
    CHECK(ParseName(L"top") == NameMode::Top);
    CHECK(ParseName(L"Game") == NameMode::Game);
    CHECK(ParseName(L"") == NameMode::Game);
    CHECK(ParseName(L"Always") == NameMode::Game);  // unknown: the game's own behaviour
    CHECK(ParseName(nullptr) == NameMode::Game);
    for (auto c : kNameChoices) CHECK(std::wcscmp(c, kNameChoices[static_cast<int>(ParseName(c))]) == 0);
}

TEST_CASE("Boss name: only for a boss with its bar on screen") {
    CHECK(ShowLabel(NameMode::Top, true, false, true, true));
    CHECK_FALSE(ShowLabel(NameMode::Game, true, false, true, true));
    CHECK_FALSE(ShowLabel(NameMode::Top, false, false, true, true));  // menu, dialogue, cutscene, loading
    CHECK_FALSE(ShowLabel(NameMode::Top, true, true, true, true));    // HUD hidden
    CHECK_FALSE(ShowLabel(NameMode::Top, true, false, false, true));  // no boss (regular enemies: never)
    CHECK_FALSE(ShowLabel(NameMode::Top, true, false, true, false));  // boss bar not shown / hidden
}

TEST_CASE("Boss name: at the top, under the boss bar when the bar is up there") {
    CHECK(LabelY(false, -1, -1) == kLabelTop);
    CHECK(LabelY(true, 610, 640) == kLabelTop);     // the game's bar: bottom centre
    CHECK(LabelY(true, 20, 44) == 44 + kLabelGap);  // bars at the top (bottom HUD corners)
    CHECK(LabelY(true, kLabelTop + kLabelHeight + kLabelGap, 120) == kLabelTop);  // just clear of it
    double y = LabelY(true, 12, 40);
    CHECK((y >= 40 || y + kLabelHeight <= 12));  // never overlapping
}

TEST_CASE("Boss name: the reticle name's style") {
    CHECK(std::string(kReticleFont) == "$MenuFontMedium");  // reticule_focus txtName's font
    CHECK(kReticleNameColor == 0xFF0000);                    // its colour
    CHECK(kNameSize > 10);
    CHECK(kLabelHeight >= kNameSize);
}

TEST_CASE("Lock-on target only while the reticle is on screen") {
    CHECK(ReticleOn(true, 1.f));
    CHECK_FALSE(ReticleOn(false, 1.f));  // kept a target while hidden
    CHECK_FALSE(ReticleOn(true, 0.f));   // faded out
}

TEST_CASE("Boss name: glyph check tells letters from boxes") {
    CHECK(GlyphsDrawn(96, 30));        // a real font: M much wider than i
    CHECK_FALSE(GlyphsDrawn(54, 54));  // the same box for every letter
    CHECK_FALSE(GlyphsDrawn(60, 50));
    CHECK_FALSE(GlyphsDrawn(0, 0));
}
