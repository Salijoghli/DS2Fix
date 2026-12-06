#include <doctest/doctest.h>

#include <cstring>

#include "cutscenelogic.h"
#include "escguardlogic.h"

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

// ---- Esc / Start after a scene (escguardlogic.h)

TEST_CASE("EscGuard: a skip press let go after the scene ended doesn't reach gameplay") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Press(3.0, true));  // the game's own skip prompt gets the press
    g.Scene(false, 3.02);       // the scene ends while the key is held
    CHECK_FALSE(g.Release(3.08, false));  // its release would open the pause menu
    CHECK(g.owed);
    CHECK(g.GameSeesDown());  // the game still thinks it is held
    CHECK_FALSE(g.Settle(false));  // not in gameplay
    CHECK(g.Settle(true));          // at the next scene or loading screen
    CHECK_FALSE(g.Settle(true));    // once
}

TEST_CASE("EscGuard: a press and release inside the scene pass") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Press(1.0, true));
    CHECK(g.Release(1.1, true));
    g.Scene(false, 4.0);
    CHECK_FALSE(g.owed);
    CHECK(g.Press(6.0, false));  // a later deliberate press opens the pause menu as usual
    CHECK(g.Release(6.1, false));
}

TEST_CASE("EscGuard: gameplay presses are untouched") {
    escguard::Guard g;
    CHECK(g.Press(1.0, false));
    CHECK(g.Press(1.03, false));  // auto-repeat
    CHECK(g.Release(1.1, false));
    // A press from gameplay held into a scene and let go in it: the release goes to the game.
    CHECK(g.Press(2.0, false));
    g.Scene(true, 2.05);
    CHECK(g.Release(2.2, true));
}

TEST_CASE("EscGuard: a deliberate new press after the release passes") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Press(3.0, true));
    g.Scene(false, 3.02);
    CHECK_FALSE(g.Release(3.1, false));
    // Well after the end: the game gets the press (it settles the owed release) and its release.
    CHECK(g.Press(5.0, false));
    CHECK_FALSE(g.owed);
    CHECK(g.Release(5.1, false));
    CHECK_FALSE(g.Settle(true));
}

TEST_CASE("EscGuard: mashing right after the end is the same skip") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Press(2.8, true));
    CHECK(g.Release(2.9, true));  // tapped in the scene, released before its end
    g.Scene(false, 3.0);          // ends within kRecent of that press
    CHECK_FALSE(g.Press(3.0 + escguard::kAfterEnd - 0.05, false));  // the next tap, right after the end
    CHECK_FALSE(g.Press(3.3, false));  // its auto-repeat
    CHECK_FALSE(g.Release(3.35, false));
    CHECK_FALSE(g.owed);  // the game never saw that press
    CHECK(g.Press(3.0 + escguard::kAfterEnd + 0.05, false));  // later: a deliberate press
    CHECK(g.Release(3.5, false));
}

TEST_CASE("EscGuard: no mash window when the scene's last press was long before its end") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Press(1.0, true));
    CHECK(g.Release(1.1, true));
    g.Scene(false, 1.0 + escguard::kRecent + 0.5);
    CHECK(g.Press(1.0 + escguard::kRecent + 0.6, false));
}

TEST_CASE("EscGuard: a mashed press keeps the release still owed") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Press(3.0, true));
    g.Scene(false, 3.02);
    CHECK_FALSE(g.Release(3.06, false));
    CHECK_FALSE(g.Press(3.15, false));  // kept: the game didn't get it, so it still owes the first release
    CHECK_FALSE(g.Release(3.2, false));
    CHECK(g.owed);
    CHECK(g.Settle(true));
}

TEST_CASE("EscGuard: a controller button reports held until settled") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Poll(true, 3.0, true));   // Start pressed in the scene: the game sees it
    CHECK(g.Poll(true, 3.01, true));
    g.Scene(false, 3.02);
    CHECK(g.Poll(true, 3.03, false));  // still held after the end
    CHECK(g.Poll(false, 3.1, false));  // let go: still reported held (no release edge in gameplay)
    CHECK(g.Poll(false, 3.5, false));
    CHECK(g.Settle(true));             // next scene or loading screen
    CHECK_FALSE(g.Poll(false, 9.0, true));
}

TEST_CASE("EscGuard: a controller's next press after the latch passes") {
    escguard::Guard g;
    g.Scene(true, 0.0);
    CHECK(g.Poll(true, 3.0, true));
    g.Scene(false, 3.02);
    CHECK(g.Poll(false, 3.1, false));  // latched
    CHECK(g.Poll(true, 6.0, false));   // the player presses Start again
    CHECK_FALSE(g.owed);
    CHECK_FALSE(g.Poll(false, 6.1, false));  // its release reaches the game: the pause menu opens as usual
}

TEST_CASE("EscGuard: a lost release is forgotten, the game's own clear drops the owed release") {
    escguard::Guard g;
    CHECK(g.Press(1.0, false));
    g.Physical(false, 1.1);  // up, but its release event may still be on its way
    CHECK(g.down);
    g.Physical(false, 1.1 + escguard::kLostAfter);
    CHECK_FALSE(g.down);
    CHECK(g.Press(3.0, false));  // a real new press, not an auto-repeat

    escguard::Guard h;
    h.Scene(true, 0.0);
    CHECK(h.Press(3.0, true));
    h.Scene(false, 3.02);
    CHECK_FALSE(h.Release(3.1, false));
    h.GameCleared();  // focus lost
    CHECK_FALSE(h.Settle(true));
}
