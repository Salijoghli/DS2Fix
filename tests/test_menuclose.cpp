#include <doctest/doctest.h>

#include "menucloselogic.h"

using namespace menuclose;

TEST_CASE("menuclose: switch off = Esc presses only, nothing hidden") {
    In in;
    in.direct = false;
    in.sinceRequest = 5;
    Out o = Decide(in);
    CHECK(o.esc);
    CHECK_FALSE(o.hide);
    CHECK_FALSE(o.back);
}

TEST_CASE("menuclose: direct closing hides from the request on and calls Back once the row's keys are up") {
    In in;
    in.sinceRequest = 0;
    Out o = Decide(in);
    CHECK(o.hide);
    CHECK_FALSE(o.back);  // the F2 menu's own close first
    CHECK_FALSE(o.esc);
    in.sinceRequest = kFirstBack;
    CHECK(Decide(in).back);
    in.acceptHeld = true;  // Enter still down: its release would click the pause list's row
    CHECK_FALSE(Decide(in).back);
    CHECK(Decide(in).hide);
    in.acceptHeld = false;
    in.f2Open = true;
    CHECK_FALSE(Decide(in).back);
    in.f2Open = false;
    in.blocked = true;  // the pause list's returnCancel would be dropped
    CHECK_FALSE(Decide(in).back);
}

TEST_CASE("menuclose: Esc fallback only when no page / pause list was seen for a while") {
    In in;
    in.sinceRequest = 1.9;
    CHECK_FALSE(Decide(in).esc);  // never seen, but too early
    in.sinceRequest = kFallback;
    CHECK(Decide(in).esc);  // never seen: another menu in front
    in.sinceMenuSeen = 0.2;  // the page / list is there: their Back does it
    CHECK_FALSE(Decide(in).esc);
    in.sinceMenuSeen = kQuiet;
    CHECK(Decide(in).esc);
    in.sinceRequest = 10;
    in.sinceMenuSeen = 1.0;
    CHECK_FALSE(Decide(in).esc);
}

TEST_CASE("menuclose: Back retried at most once a second") {
    CHECK(BackDue(3.0, -1));
    CHECK_FALSE(BackDue(3.5, 3.0));
    CHECK(BackDue(4.0, 3.0));
}

TEST_CASE("menuclose: one user closes directly at a time") {
    Owner o;
    CHECK_FALSE(o.Take(1, false));  // switch off: Esc presses, nothing held
    CHECK(o.id == 0);
    CHECK(o.Take(1, true));  // at the click
    CHECK(o.Take(1, true));  // again when the request is taken
    CHECK_FALSE(o.Take(2, true));  // the other user meanwhile: Esc presses
    CHECK_FALSE(o.Release(2));     // and it can't end the first one's hiding
    CHECK(o.id == 1);
    CHECK(o.Release(1));
    CHECK(o.id == 0);
    CHECK_FALSE(o.Release(1));
    CHECK(o.Take(2, true));
}
