#include <doctest/doctest.h>

#include "dustlogic.h"

using namespace dustlogic;

TEST_CASE("dust: waiting for a target") {
    CHECK(Waiting("TravelToTarget", true, true));
    CHECK(Waiting("TravelToTargetIntro", true, true));
    CHECK_FALSE(Waiting("TravelToTarget", true, false));   // has a target: flying to it
    CHECK_FALSE(Waiting("TravelToTarget", false, true));   // a behavior without a Target member (player idle)
    CHECK_FALSE(Waiting("TeleportStart", true, true));     // the normal teleport hover
    CHECK_FALSE(Waiting("CircleOverTarget", true, true));
    CHECK_FALSE(Waiting("PerchOnOwnerIdle", true, true));
}

TEST_CASE("dust: sent back once per freeze after the hold") {
    Watch w;
    CHECK_FALSE(Update(w, true, 10.0));
    CHECK_FALSE(Update(w, true, 10.5));
    CHECK(Update(w, true, 11.0));        // 1.0 s without interruption
    CHECK_FALSE(Update(w, true, 11.5));  // once per freeze
    CHECK_FALSE(Update(w, true, 20.0));
    CHECK_FALSE(Update(w, false, 20.1)); // the freeze ends
    CHECK_FALSE(Update(w, true, 21.0));
    CHECK(Update(w, true, 22.0));        // a new freeze, past the cooldown
}

TEST_CASE("dust: an interrupted wait starts again; the cooldown holds") {
    Watch w;
    CHECK_FALSE(Update(w, true, 0.0));
    CHECK_FALSE(Update(w, false, 0.9));  // he got a target in time
    CHECK_FALSE(Update(w, true, 1.0));
    CHECK_FALSE(Update(w, true, 1.9));
    CHECK(Update(w, true, 2.0));
    CHECK_FALSE(Update(w, false, 2.1));
    CHECK_FALSE(Update(w, true, 2.2));
    CHECK_FALSE(Update(w, true, 3.5));   // held 1.3 s but within 3 s of the last send
    CHECK(Update(w, true, 5.0));
}
