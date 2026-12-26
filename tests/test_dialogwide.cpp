// The pause menu's list and the Yes / No popup on screens wider than 16:9 (dialogwidelogic.h). The boxes are the ones the
// game gave in a test session at each size.
#include <doctest/doctest.h>

#include <cmath>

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
    using dialogwide::BarsOf;
    CHECK(BarsOf("SH%5FNavigationBar").count == 2);
    CHECK(BarsOf("SH_NavigationBar").bar[1].right);
    CHECK(BarsOf("ui%5Fshell/StartMenu%5FGameData").inPage);
    CHECK(BarsOf("ui%5Fmerchant/MerchantMenu").bar[0].right);
    CHECK(BarsOf("ui%5Fmerchant/BlackrootMenu").bar[0].right);
    CHECK(BarsOf("ui%5Finventory/CharacterMenu%5FSkills").count == 1);
    CHECK(BarsOf("ui%5Finventory/CharacterMenu%5FOptions").bar[0].top > BarsOf("CharacterMenu_Stats").bar[0].top + 30);
    CHECK(BarsOf("ui_core/genericselection").count == 0);
    for (int i = 0; i < 600; ++i) CHECK(std::fabs(dialogwide::InkEdge(i)) <= 2.5);
    CHECK(KindOf("ui_merchant/GenericItemPopup.swf") == Kind::ShadedPanel);
    CHECK(KindOf("ui%5Fmerchant/MerchantQuestRewardPopup") == Kind::ShadedPanel);
    CHECK(KindOf("ui_hud/HudItemPopup.swf") == Kind::Other);  // HUD parts are placed by the HUD layout
    CHECK(KindOf("ui_core/HudHealth.swf") == Kind::Other);
    CHECK(KindOf("ui%5Fcore/Menu%5FBG") == Kind::Cover);
    CHECK(KindOf("ui%5Fcore/MenuTransitionOut") == Kind::Stretch);
    CHECK(KindOf("ui%5Finventory/ChronicleMenu%5FQuest") == Kind::Map);
    CHECK(KindOf("ui_chronicle/ChronicleMenu_QuestInventory") == Kind::Other);
    CHECK(KindOf("ui%5Finventory/CharacterMenu%5FInventory") == Kind::Page);
    CHECK(KindOf("") == Kind::Other);
    CHECK(KindOf("ui%5Fshell/StartMenu%5FGameData") == Kind::Backdrop);
    CHECK(KindOf("ui_shell/AutosaveNotification") == Kind::Backdrop);
    CHECK(KindOf("ui_credits/credits") == Kind::Backdrop);
    CHECK(KindOf("ui%5Fdlc/DLC%5FMainMenu") == Kind::MainMenu);
    CHECK(KindOf("ui_shell/startmenu") == Kind::Start);
    CHECK(KindOf("ui_dlc/DLC_StartMenu_GameData") == Kind::Backdrop);
}

TEST_CASE("a background or wipe fills the wide screen about its middle") {
    for (auto [w, h] : {std::pair{2560, 1080}, {3440, 1440}, {3840, 1600}, {5120, 1440}}) {
        CAPTURE(w);
        const double room = SideRoom(w, h);
        for (bool keep : {true, false}) {
            const Span s = Fill(w, h, keep);
            CHECK(s.x == doctest::Approx(-room));
            CHECK(s.x + kStageW * s.sx / 100 == doctest::Approx(kStageW + room));
            CHECK(s.y + kStageH / 2 * s.sy / 100 == doctest::Approx(kStageH / 2));
            CHECK(s.sy == doctest::Approx(keep ? s.sx : 100));
        }
    }
    const Span s = Fill(2560, 1440, true);
    CHECK(s.x == 0);
    CHECK(s.sx == 100);
    CHECK(s.sy == 100);
}

TEST_CASE("a layer goes on beside its edge without a line") {
    for (auto [w, h] : {std::pair{2560, 1080}, {3440, 1440}, {3840, 1600}, {5120, 1440}, {2560, 720}})
        for (auto [edge, rightOf] : {std::pair{-7.0, true}, {1283.0, false}, {0.0, true}, {1280.0, false}}) {
            CAPTURE(w);
            CAPTURE(edge);
            const double a = 0.5, u = h / kStageH, room = SideRoom(w, h), px = (room + edge) * u;
            const Seam s = SeamAt(edge, rightOf, a, w, h);
            const double p0 = (room + s.from) * u, p1 = (room + s.to) * u;
            CHECK(p1 - p0 == doctest::Approx(1));  // one whole pixel
            CHECK(p0 == doctest::Approx(std::round(p0)));
            CHECK(px >= p0 - 1e-5);
            CHECK(px <= p1 + 1e-5);
            const double covered = rightOf ? p1 - px : px - p0;
            CHECK((1 - a * covered) * (1 - s.alpha) == doctest::Approx(1 - a));  // as dark as the rest
            CHECK(s.alpha >= -1e-6);
            CHECK(s.rest == (rightOf ? s.from : s.to));
        }
}

TEST_CASE("the level-up box's veil goes on beside its own rectangle without a line") {
    // The game's rectangle covers part of the pixel its edge runs through; that pixel ends up as light as the rest.
    for (auto [w, h] : {std::pair{2560, 1080}, {3440, 1440}, {3840, 1080}, {5120, 1440}})
        for (bool rightOf : {true, false}) {
            const double edge = rightOf ? kLevelUpLeft : kLevelUpRight, u = h / kStageH, room = SideRoom(w, h);
            const Seam s = SeamAt(edge, rightOf, kLevelUpAlpha, w, h);
            const double covered = rightOf ? (s.to - edge) * u : (edge - s.from) * u;
            CAPTURE(w);
            CHECK(1 - (1 - kLevelUpAlpha * covered) * (1 - s.alpha) == doctest::Approx(kLevelUpAlpha));
            CHECK((rightOf ? s.rest > -room : s.rest < kStageW + room));  // room for it on the screen
        }
}

TEST_CASE("list dialog: any other viewport is left alone") {
    Box out;
    CHECK_FALSE(Fix({0, 0, 3440, 1440}, 3440, 1440, out));    // already the whole screen
    CHECK_FALSE(Fix({440, 0, 2560, 1440}, 3440, 1440, out));  // centred
    CHECK_FALSE(Fix({0, 0, 1280, 720}, 3440, 1440, out));     // not the screen's height
    CHECK_FALSE(Fix({0, 0, 1290, 1440}, 3440, 1440, out));    // not 16:9
    CHECK_FALSE(Fix({0, 0, 0, 0}, 0, 0, out));
}
