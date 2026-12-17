#include <doctest/doctest.h>

#include "probelogic.h"

using namespace probelogic;

TEST_CASE("probes: names compare without case") {
    CHECK(SameName("world", "World"));  // devtools::Where vs worlds.bin (run35 shoptest)
    CHECK(SameName("dlc2_world", "DLC2_World"));
    CHECK(SameName("ui_core/PauseMenu", "ui_core/pausemenu"));
    CHECK_FALSE(SameName("Z2_World", "World"));
    CHECK_FALSE(SameName("World", "Worl"));
    CHECK(SameName("", ""));
    CHECK(HasName("DLC2_SD_Rm05_rolleyball_01", "dlc2_sd_rm05"));
    CHECK(HasName("rolleyball_02", ""));
    CHECK_FALSE(HasName("rolleyball_02", "DLC2_SD_Rm05"));
    CHECK_FALSE(HasName("ab", "abc"));
}

TEST_CASE("probes: the menu key is the Chronicle command's, never the pause menu's I") {
    CHECK(MenuKey('O', false) == 'O');
    CHECK(MenuKey('J', false) == 'J');            // rebound
    CHECK(MenuKey(0, false) == kVkO);             // input map not readable
    CHECK(MenuKey(0x04, true) == kVkO);           // a mouse button: no key to send
    CHECK(MenuKey(kVkEscape, false) == kVkO);     // Esc is the pause menu
}

TEST_CASE("probes: the ball probe skips solved balls and other rooms' balls") {
    // run35: the save stood in DLC2_Rm06 (rolleyball_02) while the check wanted the R05 bridge ball
    CHECK_FALSE(BallUsable("rolleyball_02", "DLC2_SD_Rm05", false, true, 2));
    CHECK(BallUsable("DLC2_SD_Rm05_rolleyball_01", "DLC2_SD_Rm05", false, true, 1));
    CHECK(BallUsable("rolleyball_02", "", false, true, 2));
    CHECK_FALSE(BallUsable("rolleyball_02", "", true, true, 2));             // on its plate: solved
    CHECK_FALSE(BallUsable("Z1_MD2_Rm01_PushStatue", "", false, true, 0));  // stuck=1 needs a stuck rule
    CHECK(BallUsable("Z1_MD2_Rm01_PushStatue", "", false, false, 0));
}

TEST_CASE("probes: a delay= out of range is refused, never replaced by the default") {
    double d = 3;
    CHECK(ReadDelay("", d) == DelayRead::None);
    CHECK(ReadDelay("keys=1\nstartdelay=9", d) == DelayRead::None);
    CHECK(d == 3);
    CHECK(ReadDelay("delay=670\n", d) == DelayRead::Ok);  // the plan of 2026-12-17: over the old limit of 600
    CHECK(d == 670);
    CHECK(ReadDelay("keys=1 delay=0", d) == DelayRead::Ok);
    CHECK(d == 0);
    CHECK(ReadDelay("delay=3600", d) == DelayRead::Ok);
    for (const char* bad : {"delay=3601", "delay=-1", "delay=", "delay=x", "delay=nan"}) {
        d = 3;
        CHECK(ReadDelay(bad, d) == DelayRead::Bad);
        CHECK(d == 3);
    }
}
