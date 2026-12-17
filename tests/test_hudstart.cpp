// The HUD in its chosen layout from the first frame (hudstartlogic.h): when the HUD is held off screen.
#include <doctest/doctest.h>

#include "hudstartlogic.h"

namespace hs = hudstart;

TEST_CASE("hudstart: a preset is pending until worked out for this screen and corner") {
    constexpr int kCount = 4;  // hudpresets::kCount (Custom)
    CHECK(hs::PresetPending(1, kCount, 0, 0, -1, 2560, 1440, 0));         // never worked out (game start)
    CHECK_FALSE(hs::PresetPending(1, kCount, 2560, 1440, 0, 2560, 1440, 0));
    CHECK(hs::PresetPending(1, kCount, 2560, 1440, 0, 1920, 1080, 0));    // resolution change
    CHECK(hs::PresetPending(3, kCount, 2560, 1440, 0, 2560, 1440, 1));    // HUD corner change
    CHECK_FALSE(hs::PresetPending(0, kCount, 0, 0, -1, 2560, 1440, 0));   // Original: nothing to work out
    CHECK_FALSE(hs::PresetPending(kCount, kCount, 0, 0, -1, 2560, 1440, 0));  // Custom: the values as they are
}

TEST_CASE("hudstart: held for the first update, a pending or just applied preset, unknown content") {
    hs::UpdateState s;
    CHECK_FALSE(hs::HoldFor(s));
    s.firstUpdate = true;
    CHECK(hs::HoldFor(s));
    s = {};
    s.presetPending = true;
    CHECK(hs::HoldFor(s));
    s = {};
    s.presetApplied = true;
    CHECK(hs::HoldFor(s));
    s = {};
    s.contentMissing = true;
    CHECK(hs::HoldFor(s));
}

TEST_CASE("hudstart: the gate holds while wanted, at most maxFrames, then shows until the want clears") {
    hs::HoldGate g;
    CHECK_FALSE(g.Step(false, 100, 30));
    // First world entry: held for the frames the layout is not known (several draws per frame count once).
    CHECK(g.Step(true, 101, 30));
    CHECK(g.Step(true, 101, 30));
    CHECK(g.Step(true, 102, 30));
    CHECK(g.held == 2);
    CHECK_FALSE(g.Step(false, 103, 30));
    CHECK_FALSE(g.on);
    // Never known (a part never drawn): shown anyway after maxFrames, and stays shown while the want lasts.
    for (uint64_t f = 200; f < 230; ++f) CHECK(g.Step(true, f, 30));
    CHECK_FALSE(g.Step(true, 230, 30));
    CHECK(g.gaveUp);
    CHECK_FALSE(g.Step(true, 500, 30));
    // Cleared, then wanted again: a new run holds again.
    CHECK_FALSE(g.Step(false, 501, 30));
    CHECK(g.Step(true, 502, 30));
}

TEST_CASE("hudstart: a part's set-up viewport is held, but not for ever") {
    hs::OddRun r;
    CHECK_FALSE(r.Step(false, 10, 30));
    CHECK(r.Step(true, 11, 30));   // the 1280x720 set-up viewport after a load: off screen
    CHECK(r.Step(true, 11, 30));   // drawn twice in the frame: still one frame
    CHECK_FALSE(r.Step(false, 12, 30));
    CHECK(r.Step(true, 50, 30));   // the next load: a new run
    for (uint64_t f = 51; f < 80; ++f) CHECK(r.Step(true, f, 30));
    CHECK_FALSE(r.Step(true, 80, 30));  // 31 frames in a row: a screen where it never ends shows the part
}

TEST_CASE("hudstart: our own viewport handed back by the game stands for the game's") {
    hs::ViewEcho e;
    hs::ViewRect g;
    int a = 0, b = 0;
    const hs::ViewRect full{0, 0, 2560, 1440, 2560, 1440}, parked{2576, 0, 2560, 1440, 2560, 1440};
    CHECK_FALSE(e.Echo(&a, parked, g));  // nothing handed out yet
    e.Handed(&a, full, parked);
    CHECK(e.Echo(&a, parked, g));
    CHECK(g == full);  // the set-up viewport again: the whole screen, not a place
    CHECK_FALSE(e.Echo(&b, parked, g));  // another movie
    CHECK_FALSE(e.Echo(&a, full, g));    // the game's own
    // A moved part, drawn where the layout puts it.
    const hs::ViewRect game{100, 1190, 1100, 150, 2560, 1440}, moved{26, 1260, 880, 120, 2560, 1440};
    e.Handed(&a, game, moved);
    CHECK(e.Echo(&a, moved, g));
    CHECK(g == game);
    CHECK_FALSE(e.Echo(&a, {26, 1260, 880, 120, 2560, 1080}, g));  // the game's new one for another screen
    e.Handed(&a, g, moved);  // handed back twice in a row
    CHECK(e.Echo(&a, moved, g));
    CHECK(g == game);
    // Not moved: never an echo (nothing to undo).
    e.Handed(&a, game, game);
    CHECK_FALSE(e.Echo(&a, game, g));
}

TEST_CASE("hudstart: a hudcanvas clip is judged by what the screen shows") {
    using V = hs::ClipVerdict;
    const hs::ClipFrame place{true, true, false, 100, 1062.5, 155.9, 75.2, 75.2};
    hs::ClipFrame faded = place, parked = place, elsewhere = place;
    faded.artAlpha = 0;
    parked.visible = false, parked.wantHidden = true, parked.y = hs::kParkedY;
    elsewhere.x = 598, elsewhere.y = 112.7;
    CHECK(hs::JudgeClip(place, &place) == V::Fine);
    CHECK(hs::JudgeClip(elsewhere, &place) == V::Elsewhere);
    // The HUD hidden for a conversation a second after a shop closed (2026-12-17): the parked place is never the
    // finished layout, so the second before it is fine, with the prompt showing or not.
    CHECK_FALSE(hs::ClipHasPlace(parked));
    CHECK(hs::ClipHasPlace(faded));
    CHECK(hs::JudgeClip(parked, &place) == V::Fine);
    CHECK(hs::JudgeClip(place, nullptr) == V::Fine);
    // Faded out (the game didn't ask for it): nothing on screen wherever it is.
    hs::ClipFrame fadedElsewhere = elsewhere;
    fadedElsewhere.artAlpha = 0;
    CHECK(hs::JudgeClip(fadedElsewhere, &place) == V::Fine);
    // Hidden by a setting but on screen: wrong, also at its own place and when it is never parked.
    hs::ClipFrame leak = place;
    leak.wantHidden = true;
    CHECK(hs::JudgeClip(leak, &place) == V::ShownWhileHidden);
    CHECK(hs::JudgeClip(leak, nullptr) == V::ShownWhileHidden);
    leak.artAlpha = 25;  // fading in
    CHECK(hs::JudgeClip(leak, nullptr) == V::ShownWhileHidden);
    leak.visible = false;
    CHECK(hs::JudgeClip(leak, nullptr) == V::Fine);
}
