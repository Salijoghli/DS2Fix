#include <doctest/doctest.h>

#include <cstring>

#include "cutscenelogic.h"

using namespace cutscenelogic;

namespace {
Scene Pan(float time) {  // a scripted camera pan: main scene, no game skip
    Scene s;
    s.director = s.main = true;
    s.length = 4.0f;
    s.time = time;
    return s;
}
}  // namespace

TEST_CASE("CutsceneSkip: only main scenes the game gives no skip for") {
    CHECK(Eligible(Pan(0)));
    Scene s = Pan(0);
    s.skippable = true;  // story cutscenes and videos keep the game's own skip
    CHECK_FALSE(Eligible(s));
    s = Pan(0);
    s.main = false;  // background sequences (lights, props) don't take the camera
    CHECK_FALSE(Eligible(s));
    s = Pan(0);
    s.director = false;
    CHECK_FALSE(Eligible(s));
}

TEST_CASE("CutsceneSkip: the key works once the scene has run a moment") {
    CHECK_FALSE(KeyAllowed(Pan(0)));
    CHECK_FALSE(KeyAllowed(Pan(kMinKeyTime - 0.01f)));
    CHECK(KeyAllowed(Pan(kMinKeyTime)));
    Scene s = Pan(3);
    s.skippable = true;
    CHECK_FALSE(KeyAllowed(s));
}

TEST_CASE("CutsceneSkip: the fast-forward reaches past the end in bounded steps") {
    for (float len : {0.0f, 0.3f, 4.0f, 7.0f, 95.067f, 155.0f}) {
        for (float t : {0.0f, 1.0f, 2.5f}) {
            CAPTURE(len);
            CAPTURE(t);
            auto f = PlanFastForward(len, t);
            CHECK(f.step >= 1.0f / 30.0f - 1e-6f);
            CHECK(f.step <= 0.5f);
            // The director stops once its time has passed Length: that takes one step beyond it.
            float remaining = len > t ? len - t : 0.0f;
            CHECK(f.maxSteps * f.step > remaining + f.step);
            CHECK(f.maxSteps <= 4000);
        }
    }
    auto bad = PlanFastForward(NAN, 1.0f);
    CHECK(bad.maxSteps > 0);
    CHECK(bad.step > 0);
}

TEST_CASE("CutsceneSkip: only noise and shake tracks are muted") {
    for (const char* t : kMutedTracks) {
        for (const char* kept : {"VisScriptTrack", "DSCameraStateTrack", "EnableInputTrack", "FadeSceneTrack"}) {
            CAPTURE(kept);
            CHECK(std::strcmp(t, kept) != 0);
        }
    }
}

TEST_CASE("CutsceneSkip: scenes with timed script steps wait for them") {
    // The Lich intro: summons until 9.3 s, last move state 11.5 s of 12 s: no skip.
    float lich = SkipFrom("Z2_MD3_Rm04_Combat_Cine");
    CHECK(lich > 11.5f);
    CHECK_FALSE(SkipPossible(lich, 12.0f));
    CHECK(SkipFrom("z2_md3_rm04_combat_cine") == lich);  // names compare without case
    // The bridge reveal has no timed steps: skippable at once.
    CHECK(SkipFrom("Z2_MD1_Rm09_cinematic_03") == 0.0f);
    CHECK(SkipPossible(0.0f, 4.0f));
    CHECK(SkipPossible(3.0f, 10.0f));
    CHECK_FALSE(SkipPossible(9.5f, 10.0f));
}

TEST_CASE("CutsceneSkip: scenes whose finish cancels a walk complete it first") {
    // Uriel walks to the Earth barrier during the scene and breaks it on arrival: skippable, the walk completed first.
    CHECK(SkipFrom("z3_Earth_Rm05_AngelBarrier_Cine") == 0.0f);
    auto* w = FindWalk("Z3_EARTH_RM05_ANGELBARRIER_CINE");
    REQUIRE(w != nullptr);
    CHECK((w->character == "Uriel"));
    CHECK(FindWalk("z3_Earth_Rm03_AngelBarrier_Cine") != nullptr);
    CHECK(FindWalk("Z2_MD3_Rm04_Combat_Cine") == nullptr);
    cutscenetimed::WalkLink ok[] = {{1, 0}}, wrong[] = {{0, 0}};
    CHECK(WalkLinksMatch(*w, ok, 1));
    CHECK_FALSE(WalkLinksMatch(*w, wrong, 1));
    CHECK_FALSE(WalkLinksMatch(*w, ok, 0));
    CHECK(WaitForArrival(true, false, 0.5));
    CHECK_FALSE(WaitForArrival(true, true, 0.5));
    CHECK_FALSE(WaitForArrival(true, false, kArrivalWait));
    CHECK_FALSE(WaitForArrival(false, false, 0.0));
}

TEST_CASE("CutsceneSkip: rides jump to before the triggers ahead") {
    // The griffon flight to the Lostlight (Z3_AO_03): known by its path length, skippable mid-flight with the rider.
    const ridelist::Ride* g = FindRide(86234.81f);
    REQUIRE(g != nullptr);
    CHECK(std::strcmp(g->path, "Z3_AO_03_Griffin_FlightPath_01") == 0);
    CHECK(g->skipTo > 60000.0f);
    CHECK(g->skipTo < 78675.0f);  // the dismount trigger is flown through after the jump
    CHECK(FindRide(1000.0f) == nullptr);
    CHECK_FALSE(RideSkippable(*g, 500.0f, true));  // takeoff
    CHECK(RideSkippable(*g, 20000.0f, true));
    CHECK_FALSE(RideSkippable(*g, 20000.0f, false));  // nobody riding
    CHECK_FALSE(RideSkippable(*g, g->skipTo - 10.0f, true));  // nothing left to save
    CHECK_FALSE(RideSkippable(*g, NAN, true));
}
