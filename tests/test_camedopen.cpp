#include <doctest/doctest.h>

#include "camedopenlogic.h"

using namespace camedopen;

TEST_CASE("camedopen: switch off = Esc presses only, nothing hidden") {
    In in;
    in.direct = false;
    in.sinceRequest = 5;
    Out o = Decide(in);
    CHECK(o.esc);
    CHECK_FALSE(o.hide);
    CHECK_FALSE(o.back);
}

TEST_CASE("camedopen: direct closing hides from the request on and calls Back once the row's keys are up") {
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

TEST_CASE("camedopen: Esc fallback only when no page / pause list was seen for a while") {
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

TEST_CASE("camedopen: Back retried at most once a second") {
    CHECK(BackDue(3.0, -1));
    CHECK_FALSE(BackDue(3.5, 3.0));
    CHECK(BackDue(4.0, 3.0));
}
