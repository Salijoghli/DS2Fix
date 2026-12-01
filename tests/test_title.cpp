#include <doctest/doctest.h>

#include <string>

#include "titlelogic.h"

using namespace titlelogic;

TEST_CASE("title: skip title picks only a plain save and Continue") {
    SaveRow r;
    CHECK_FALSE(Continuable(r));
    CHECK(RowProblem(r) == "no such row in the save list");
    r.exists = true;
    CHECK(Continuable(r));
    SaveRow x = r;
    x.empty = true;
    CHECK(RowProblem(x) == "the slot is empty");
    x = r;
    x.corrupted = true;
    CHECK_FALSE(Continuable(x));
    x = r;
    x.recovered = true;
    CHECK_FALSE(Continuable(x));
    x = r;
    x.dlcRestricted = true;
    CHECK_FALSE(Continuable(x));
    x = r;
    x.downloadRestricted = true;
    CHECK_FALSE(Continuable(x));
    CHECK(IsContinueAction("continuegame"));
    CHECK(IsContinueAction("continuegameplus"));
    CHECK_FALSE(IsContinueAction("options"));
    CHECK_FALSE(IsContinueAction(""));
}

TEST_CASE("title: Shift / Esc hand the title back") {
    CHECK(SkipCancels(Skip::Armed, true, false));
    CHECK(SkipCancels(Skip::KeySent, false, true));
    CHECK(SkipCancels(Skip::Picked, true, true));
    CHECK_FALSE(SkipCancels(Skip::Armed, false, false));
    CHECK_FALSE(SkipCancels(Skip::Off, true, false));
    CHECK_FALSE(SkipCancels(Skip::ContinueSent, true, false));  // Continue is on its way
    CHECK_FALSE(SkipCancels(Skip::Done, false, true));
    CHECK_FALSE(SkipCancels(Skip::Stopped, true, true));
    CHECK(std::string(SkipName(Skip::Stopped)) == "stopped");
}

TEST_CASE("title: title screens from the movie URL") {
    CHECK(ScreenOfUrl("ui_shell/startmenu.swf") == Screen::PressAnyKey);
    CHECK(ScreenOfUrl("media/ui/ui_shell/startmenu_gamedata.gfx") == Screen::SaveList);
    CHECK(ScreenOfUrl("ui_dlc/dlc_startmenu_gamedata.swf") == Screen::SaveList);
    CHECK(ScreenOfUrl("ui_dlc/dlc_mainmenu.swf") == Screen::MainMenu);
    CHECK(ScreenOfUrl("ui_shell/autosavenotification.swf") == Screen::AutosavePopup);
    CHECK(ScreenOfUrl("mainmenu") == Screen::MainMenu);
    CHECK(ScreenOfUrl("d:\\game\\startmenu.swf?x=1") == Screen::PressAnyKey);
    CHECK(ScreenOfUrl("ui_inventory/charactermenu_gamedatamainmenu.swf") == Screen::None);
    CHECK(ScreenOfUrl("ui_credits/mainmenucredits.swf") == Screen::None);
    CHECK(ScreenOfUrl("ui_core/loadingscreenmainmenu.swf") == Screen::None);
    CHECK(ScreenOfUrl("") == Screen::None);
}
