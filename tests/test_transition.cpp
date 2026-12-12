#include <doctest/doctest.h>

#include "transitionlogic.h"

using namespace transitionlogic;

TEST_CASE("Transition: only the category handshake is watched") {
    CHECK(IsHandshake("onDesiredUICategoryLoaded"));
    CHECK_FALSE(IsHandshake("onDestroy"));
    CHECK_FALSE(IsHandshake("_root.onDesiredUICategoryLoaded"));
}

TEST_CASE("Transition: a call is held only while the root can still define it") {
    CHECK(Decide(true, 1, 2, 0) == Action::Pass);    // defined: as the game does
    CHECK(Decide(false, 1, 2, 0) == Action::Hold);   // MenuTransitionOut on frame 1 of 2: lost without the hold
    CHECK(Decide(false, 1, 2, 0.5) == Action::Hold);
    CHECK(Decide(false, 1, 2, kMaxHold) == Action::Pass);  // bounded
    CHECK(Decide(false, 2, 2, 0) == Action::Pass);   // last frame: it never comes, pass as the game does
    CHECK(Decide(false, 0, 2, 0) == Action::Pass);   // unreadable
    CHECK(Decide(false, 1, 0, 0) == Action::Pass);
}

TEST_CASE("Transition: window names") {
    CHECK(IsTransitionWindow("ui_core/transitionscreenOut"));
    CHECK(IsTransitionWindow("ui_core/TransitionScreenTeleportOut"));
    CHECK(IsTransitionWindow("ui_core/transitionscreen"));
    CHECK_FALSE(IsTransitionWindow("ui_hud/hud"));
    CHECK_FALSE(IsTransitionWindow("ui_core/loadingscreen"));
    CHECK_FALSE(IsTransitionWindow(""));
}
