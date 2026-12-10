#include <doctest/doctest.h>

#include "shopkeyslogic.h"

using namespace shopkeyslogic;

TEST_CASE("Shop keys: Q / E = LB / RB (Buy / Sell), A / D = LT / RT (categories)") {
    CHECK(ForKey('Q') == Action::Buy);
    CHECK(ForKey('E') == Action::Sell);
    CHECK(ForKey('A') == Action::PrevCategory);
    CHECK(ForKey('D') == Action::NextCategory);
    CHECK(ForKey('W') == Action::None);
    CHECK(ForKey('R') == Action::None);
    CHECK(ForKey(0x25) == Action::None);  // Left arrow: the game's own
    CHECK(NavCode(Action::Buy) == 81);
    CHECK(NavCode(Action::Sell) == 87);
    CHECK(NavCode(Action::PrevCategory) == 69);
    CHECK(NavCode(Action::NextCategory) == 82);
    CHECK(NavCode(Action::None) == 0);
}

TEST_CASE("Shop keys: only in the merchant screen with nothing over it") {
    State s;
    s.merchantFront = true;
    CHECK(ShouldAct(Action::Buy, s));
    CHECK_FALSE(ShouldAct(Action::None, s));
    State off = s;
    off.enabled = false;
    CHECK_FALSE(ShouldAct(Action::Sell, off));
    State notShop = s;
    notShop.merchantFront = false;
    CHECK_FALSE(ShouldAct(Action::Sell, notShop));
    State dialog = s;
    dialog.overlay = true;  // Buy? / Sell? question, item popup
    CHECK_FALSE(ShouldAct(Action::NextCategory, dialog));
    State typing = s;
    typing.textEntry = true;
    CHECK_FALSE(ShouldAct(Action::PrevCategory, typing));
    State bound = s;
    bound.boundInMenus = true;  // the player's own binding wins
    CHECK_FALSE(ShouldAct(Action::Buy, bound));
    State held = s;
    held.repeat = true;
    CHECK_FALSE(ShouldAct(Action::Buy, held));
}

TEST_CASE("Shop keys: one action per press, key repeat ignored") {
    Keys k;
    CHECK(k.Event('Q', true));
    CHECK_FALSE(k.Event('Q', true));  // repeat
    CHECK_FALSE(k.Event('Q', true));
    CHECK_FALSE(k.Event('Q', false));
    CHECK(k.Event('Q', true));
    CHECK(k.Event('D', true));  // keys are tracked apart
    CHECK_FALSE(k.Event('D', true));
    CHECK_FALSE(k.Event('W', true));  // not one of them
}
