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
