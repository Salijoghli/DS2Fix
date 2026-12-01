#include <doctest/doctest.h>

#include "gnomadlogic.h"

using namespace gnomadlogic;

namespace {
State Lost() { return {2, 1, 0, 0}; }
}  // namespace

TEST_CASE("Gnomad: reward lost only when everything says so") {
    CHECK(RewardLost(Lost()));
    State s = Lost();
    s.mailboxStatus = 0;  // mailbox objective not unlocked yet: still lost
    CHECK(RewardLost(s));
    s = Lost(); s.findStatus = 1;  // statues not all found
    CHECK_FALSE(RewardLost(s));
    s = Lost(); s.mailboxStatus = 2;  // scythe was received (maybe sold since)
    CHECK_FALSE(RewardLost(s));
    s = Lost(); s.heldScythe = 1;
    CHECK_FALSE(RewardLost(s));
    s = Lost(); s.scytheInGift = 1;  // the normal case: waiting in the mailbox
    CHECK_FALSE(RewardLost(s));
    s = Lost(); s.scytheInGift = -1;  // gifts unreadable
    CHECK_FALSE(RewardLost(s));
    s = Lost(); s.heldScythe = -1;
    CHECK_FALSE(RewardLost(s));
    s = Lost(); s.findStatus = -1;  // quest not started
    CHECK_FALSE(RewardLost(s));
}

TEST_CASE("Gnomad: acts once, after the state held") {
    Watch w;
    CHECK_FALSE(w.Step(Lost(), 5));
    CHECK(w.Step(Lost(), 5));
    CHECK_FALSE(w.Step(Lost(), 5));  // once
}

TEST_CASE("Gnomad: a gift added in between resets the wait") {
    Watch w;
    CHECK_FALSE(w.Step(Lost(), 5));
    State s = Lost();
    s.scytheInGift = 1;
    CHECK_FALSE(w.Step(s, 5));
    CHECK_FALSE(w.Step(Lost(), 5));
    CHECK(w.Step(Lost(), 5));
}
