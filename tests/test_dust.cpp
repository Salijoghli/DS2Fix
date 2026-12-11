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

TEST_CASE("dust: on Death") {
    CHECK(OnDeath("PerchOnOwnerIdle"));
    CHECK(OnDeath("PerchOnOwnerFlip"));
    CHECK(OnDeath("ForceLandOnOwner"));
    CHECK(OnDeath("OwnerTakeOff"));
    CHECK_FALSE(OnDeath("ShuffleOnPerch"));  // also on his waypoints
    CHECK_FALSE(OnDeath("TravelToTarget"));
    CHECK_FALSE(OnDeath("Idle"));
}

TEST_CASE("dust: held on Death while nothing is in range") {
    // Hold(onDeath, idleBehavior, near, noneInRange, holding)
    CHECK(Hold(true, true, true, true, false));          // perched under an idle behavior, nothing in range: start
    CHECK_FALSE(Hold(true, false, true, true, false));   // not under his wander (or guidance) behavior
    CHECK_FALSE(Hold(true, true, true, false, false));   // a waypoint in range: the game's own take-off
    CHECK(Hold(true, false, true, true, true));          // once held, it stays while nothing is in range
    CHECK_FALSE(Hold(true, true, true, false, true));    // a waypoint comes in range: let go, he takes off
    CHECK_FALSE(Hold(false, true, true, true, true));    // no longer on Death: let go
}

TEST_CASE("dust: held while he flies in to land, decided once he is on Death") {
    CHECK(Hold(true, true, false, false, false));        // landing from afar: held whatever is in range round him
    CHECK(Hold(true, true, false, true, true));
    CHECK_FALSE(Hold(true, true, true, false, true));    // landed with a waypoint in range: let go
    CHECK(Hold(true, true, true, true, true));           // landed with nothing in range: stays held
    CHECK_FALSE(Hold(true, false, false, true, false));  // not under an idle behavior: never
}

TEST_CASE("dust: taking off") {
    CHECK(TakingOff("OwnerTakeOff", true));
    CHECK_FALSE(TakingOff("OwnerTakeOff", false));  // not for his wander behavior (guidance)
    CHECK_FALSE(TakingOff("PerchOnOwnerIdle", true));
    CHECK_FALSE(TakingOff("TravelToTargetIntro", true));
}

TEST_CASE("dust: an empty target list") {
    CHECK(EmptyList("()"));
    CHECK(EmptyList(""));
    CHECK(EmptyList(" ( ) "));
    CHECK_FALSE(EmptyList("(dust/dustwaypoint Z1_OS_06_Dust_Wpt_17)"));
}

TEST_CASE("dust: kept on Death at every take-off with no waypoint in range") {
    Watch w;
    CHECK(Update(w, false, true, true, 1.0) == Act::Keep);
    CHECK(Update(w, false, false, false, 1.1) == Act::None);  // perched again
    CHECK(Update(w, false, true, true, 1.3) == Act::Keep);    // no cooldown: every take-off there
    CHECK(Update(w, false, true, true, 1.4) == Act::Keep);
    CHECK(Update(w, false, true, false, 5.0) == Act::None);   // a waypoint in range: he takes off
}

TEST_CASE("dust: sent back once per freeze after the hold") {
    Watch w;
    CHECK(Update(w, true, false, false, 10.0) == Act::None);
    CHECK(Update(w, true, false, false, 10.5) == Act::None);
    CHECK(Update(w, true, false, false, 11.0) == Act::SendBack);  // 1.0 s without interruption
    CHECK(Update(w, true, false, false, 11.5) == Act::None);      // once per freeze
    CHECK(Update(w, true, false, false, 20.0) == Act::None);
    CHECK(Update(w, false, false, false, 20.1) == Act::None);     // the freeze ends
    CHECK(Update(w, true, false, false, 21.0) == Act::None);
    CHECK(Update(w, true, false, false, 22.0) == Act::SendBack);  // a new freeze, past the cooldown
}

TEST_CASE("dust: an interrupted wait starts again; the cooldown holds") {
    Watch w;
    CHECK(Update(w, true, false, false, 0.0) == Act::None);
    CHECK(Update(w, false, false, false, 0.9) == Act::None);  // he got a target in time
    CHECK(Update(w, true, false, false, 1.0) == Act::None);
    CHECK(Update(w, true, false, false, 1.9) == Act::None);
    CHECK(Update(w, true, false, false, 2.0) == Act::SendBack);
    CHECK(Update(w, false, false, false, 2.1) == Act::None);
    CHECK(Update(w, true, false, false, 2.2) == Act::None);
    CHECK(Update(w, true, false, false, 3.5) == Act::None);  // held 1.3 s but within 3 s of the last send
    CHECK(Update(w, true, false, false, 5.0) == Act::SendBack);
}

TEST_CASE("dust: sent back, then kept: no take-off / return cycle") {
    Watch w;
    CHECK(Update(w, true, false, false, 0.0) == Act::None);
    CHECK(Update(w, true, false, false, 1.0) == Act::SendBack);  // the freeze
    CHECK(Update(w, false, false, false, 1.5) == Act::None);     // landed on Death
    CHECK(Update(w, false, true, true, 2.0) == Act::Keep);       // Death rides on, still nothing in range
    CHECK(Update(w, false, true, true, 2.5) == Act::Keep);
}
