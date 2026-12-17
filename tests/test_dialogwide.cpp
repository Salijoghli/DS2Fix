// The pause menu's list and the Yes / No popup on screens wider than 16:9 (dialogwidelogic.h). The boxes are the ones the
// game gave in a test session at each size.
#include <doctest/doctest.h>

#include "dialogwidelogic.h"

using namespace dialogwide;

TEST_CASE("list dialog: 16:9 and narrower keep the game's own viewport") {
    Box out{1, 2, 3, 4};
    CHECK_FALSE(Fix({0, 0, 2560, 1440}, 2560, 1440, out));
    CHECK_FALSE(Fix({0, 0, 1920, 1200}, 1920, 1200, out));
    CHECK_FALSE(Fix({0, 0, 1600, 1200}, 1600, 1200, out));
    CHECK_FALSE(Fix({0, 0, 1365, 768}, 1366, 768, out));  // "16:9", a hair wider
    CHECK(out.l == 1);
    CHECK(SideRoom(2560, 1440) == 0);
    CHECK(SideRoom(1920, 1200) == 0);
    CHECK(SideRoom(1366, 768) == 0);
}

TEST_CASE("list dialog: the 16:9 box at the left edge becomes the whole screen") {
    struct Case {
        Box game;
        int w, h;
        double room;
    };
    const Case cases[] = {{{0, 0, 1920, 1080}, 2560, 1080, 213.33},
                          {{0, 0, 1280, 720}, 1720, 720, 220},
                          {{0, 0, 2560, 1440}, 3440, 1440, 220},
                          {{0, 0, 2844, 1600}, 3840, 1600, 224},
                          {{0, 0, 1920, 1080}, 3840, 1080, 640}};
    for (auto& c : cases) {
        CAPTURE(c.w);
        Box out;
        REQUIRE(Fix(c.game, c.w, c.h, out));
        CHECK(out.l == 0);
        CHECK(out.t == 0);
        CHECK(out.w == c.w);
        CHECK(out.h == c.h);
        CHECK(SideRoom(c.w, c.h) == doctest::Approx(c.room).epsilon(0.001));
    }
}

TEST_CASE("which of the game's movies are centred on wide screens") {
    CHECK(KindOf("ui_core/GenericSelection.swf") == Kind::List);
    CHECK(KindOf("ui_core/genericpopup.swf") == Kind::Popup);
    CHECK(KindOf("ui_core/InfoDialog.swf") == Kind::Panel);  // the item popup, issue #6
    CHECK(KindOf("ui_hud/DeathMenu") == Kind::Panel);
    CHECK(KindOf("ui_merchant/GenericItemPopup.swf") == Kind::Panel);
    CHECK(KindOf("ui_hud/HudItemPopup.swf") == Kind::Other);  // HUD parts are placed by the HUD layout
    CHECK(KindOf("ui_core/HudHealth.swf") == Kind::Other);
    CHECK(KindOf("ui_inventory/CharacterMenu_Inventory.swf") == Kind::Other);
    CHECK(KindOf("") == Kind::Other);
}

TEST_CASE("list dialog: any other viewport is left alone") {
    Box out;
    CHECK_FALSE(Fix({0, 0, 3440, 1440}, 3440, 1440, out));    // already the whole screen
    CHECK_FALSE(Fix({440, 0, 2560, 1440}, 3440, 1440, out));  // centred
    CHECK_FALSE(Fix({0, 0, 1280, 720}, 3440, 1440, out));     // not the screen's height
    CHECK_FALSE(Fix({0, 0, 1290, 1440}, 3440, 1440, out));    // not 16:9
    CHECK_FALSE(Fix({0, 0, 0, 0}, 0, 0, out));
}
