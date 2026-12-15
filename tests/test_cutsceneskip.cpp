#include <doctest/doctest.h>

#include <cmath>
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

TEST_CASE("CutsceneSkip: steps behind control-off's output count too") {
    // Z4_LD_08 Intro_Cine (12 s): start -> control off -> InputDisabled -> 5 s -> Death walks forward; EndWalk at
    // 12 s stops him. A skip before 5 s left him walking (v0.6.0, skipped at 3.3 s): it now waits until after 5 s.
    float intro = SkipFrom("Intro_Cine");
    CHECK(intro > 5.0f);
    CHECK(SkipPossible(intro, 12.0f));
    CHECK(SkipFrom("Z1_MD2_Rm17_Cine_01") > 7.1f);  // walk forward at 0.1 s, "Idle - Move" 7.1 s (Delay chain)
    CHECK(SkipFrom("Z2_MD2_RM14_Undead_Abom_Reveal_Director") > 7.5f);  // "Idle - Cinematic" 3.6 s .. 7.5 s
    CHECK(SkipFrom("Z1_LD_Rm11_Intro_Cine_01") > 4.0f);                 // walk forward 0 s .. 4 s
    CHECK(SkipFrom("Z2_MD2_Rm11_DeadLord_Riveal_Cine_02") > 9.0f);      // "Special - Idle" at 9 s
}

TEST_CASE("CutsceneSkip: with the script's delays run on, every scene skips at once") {
    // The table only holds a skip when the delays can't be run on with the fast-forward.
    float lich = SkipFrom("Z2_MD3_Rm04_Combat_Cine");
    CHECK(HoldUntil(true, lich) == 0.0f);
    CHECK(SkipPossible(HoldUntil(true, lich), 12.0f));
    CHECK(HoldUntil(false, lich) == lich);
    CHECK(HoldUntil(true, 0.0f) == 0.0f);
    // DLC scenes reported held or not skippable (v0.6.x): skippable at 1 s with the delays run on.
    for (const char* name : {"DLC2_Rm07_cinematic_01", "DLC60_Rm07_Sorcerer_Cine_01", "DLC90_Rm02_MageReveal_Cine_01",
                             "DLC60_Rm08_Cinematic_01"}) {
        CAPTURE(name);
        float table = SkipFrom(name);
        CHECK(table > 0.0f);
        float from = HoldUntil(true, table);
        CHECK(PromptNow(!SkipPossible(from, 4.0f), 1.0f, from));
    }
}

TEST_CASE("CutsceneSkip: the skip prompt shows only when a skip would run") {
    CHECK(PromptNow(false, 0.5f, 0.0f));
    CHECK_FALSE(PromptNow(true, 5.0f, 0.0f));   // not skippable at all
    CHECK_FALSE(PromptNow(false, 3.0f, 7.8f));  // held until 7.8 s
    CHECK(PromptNow(false, 7.8f, 7.8f));
}

TEST_CASE("CutsceneSkip: the skip prompt from the keyboard: any key shows it, only a later Enter skips") {
    // Show: any fresh key after the prompt delay (2 s), not while it is up.
    CHECK(PromptShows(false, 2.4f, 2.0f));
    CHECK_FALSE(PromptShows(true, 2.4f, 2.0f));
    CHECK_FALSE(PromptShows(false, 1.5f, 2.0f));
    CHECK_FALSE(PromptShows(false, 2.0f, 2.0f));  // the game's test is strict
    CHECK_FALSE(PromptShows(false, std::nanf(""), 2.0f));
    // Confirm: the prompt key only, with the prompt up for a moment already (the press that showed it, still held or
    // not, never confirms it).
    CHECK(IsPromptKey(0x0D));           // Enter
    CHECK_FALSE(IsPromptKey('W'));      // movement keys never confirm
    CHECK_FALSE(IsPromptKey('A'));
    CHECK_FALSE(IsPromptKey(0x1B));     // Esc pauses, never confirms
    CHECK_FALSE(PromptConfirms(false, 0.0, true));           // not up: this press shows it
    CHECK_FALSE(PromptConfirms(true, 0.016, true));          // up since the last frame (the showing press)
    CHECK(PromptConfirms(true, kPromptMinShown, true));
    CHECK(PromptConfirms(true, 0.6, true));                  // probe: second Enter 0.6 s later
    CHECK_FALSE(PromptConfirms(true, 0.6, false));           // W while the prompt is up
    // The game's own confirm (any key, even still held) counts only from a controller.
    CHECK(GameConfirmCounts(true));
    CHECK_FALSE(GameConfirmCounts(false));
}

namespace {
// One scene with the game's skip prompt from the keyboard, frame by frame: DS2Fix's confirm before the game's update,
// the game's own confirm in it (a shown prompt + Enter held -> word 0x100: confirmed, shown cleared), DS2Fix undoing
// that from the keyboard, and DS2Fix's show after the update.
struct PromptScene {
    PromptFlags f;
    double now = 0, shownAt = 0;  // shownAt: first seen up (0 = not up)
    float delay = 2.0f;
    bool skipped = false;
    // dt later; enterDown = Enter held this frame, fresh = a new press this frame (of Enter when enter, else of W)
    void Frame(double dt, bool enterDown, bool fresh, bool enter = true) {
        now += dt;
        if (!f.shown) shownAt = 0;
        else if (shownAt <= 0) shownAt = now;
        bool before = f.shown;
        if (fresh && PromptConfirms(f.shown, now - shownAt, enter && IsPromptKey(0x0D))) skipped = true;
        if (f.shown && enterDown) f = {false, true};  // the game's confirm
        if (f.confirmed && !GameConfirmCounts(false)) f = UndoGameConfirm(f);
        if (fresh && !before && PromptShows(f.shown, static_cast<float>(now), delay)) f.shown = true;
    }
};
}  // namespace

TEST_CASE("CutsceneSkip: Enter opening the skip prompt leaves it up, the next Enter skips") {
    PromptScene s;
    s.now = 2.3;
    // First Enter at 2.4 s, held 0.1 s (6 frames): shows the prompt; the game's confirm on the held key is undone and
    // the prompt stays up.
    s.Frame(0.1, true, true);
    for (int i = 0; i < 6; ++i) {
        s.Frame(1.0 / 60, i < 5, false);
        CHECK(s.f.shown);
        CHECK_FALSE(s.f.confirmed);
        CHECK_FALSE(s.skipped);
    }
    // Released; second Enter at 3.0 s: skips.
    s.Frame(0.5, false, false);
    CHECK(s.f.shown);
    s.Frame(0.0, true, true);
    CHECK(s.skipped);
}

TEST_CASE("CutsceneSkip: a key opening the skip prompt, then Enter, skips; W alone never does") {
    PromptScene s;
    s.now = 2.1;
    s.Frame(0.1, false, true, false);  // W
    CHECK(s.f.shown);
    for (int i = 0; i < 30; ++i) s.Frame(1.0 / 60, false, i % 10 == 0, false);  // more W presses
    CHECK_FALSE(s.skipped);
    s.Frame(0.5, true, true);  // Enter
    CHECK(s.skipped);
}

TEST_CASE("CutsceneSkip: the two options: skip in-game scenes, show skip prompt") {
    // The game's prompt runs only with both on; a video scene keeps the game's own.
    CHECK(GamePromptAllowed(true, true));
    CHECK_FALSE(GamePromptAllowed(true, false));   // prompt hidden (videos too)
    CHECK_FALSE(GamePromptAllowed(false, true));   // skipping off: no prompt anywhere, videos included
    CHECK_FALSE(GamePromptAllowed(false, false));
    // Keys that skip at once: Space; Enter only with the prompt hidden; Esc and movement keys never.
    CHECK(SkipsAtOnce(kSpace, true));
    CHECK(SkipsAtOnce(kSpace, false));
    CHECK_FALSE(SkipsAtOnce(kEnter, true));  // prompt shown: Enter confirms it instead
    CHECK(SkipsAtOnce(kEnter, false));       // prompt hidden: the first Enter skips
    for (int vk : {kEsc, int{'W'}, int{'A'}, int{'S'}, int{'D'}, int{'E'}, 0x10})
        for (bool show : {true, false}) {
            CAPTURE(vk);
            CHECK_FALSE(SkipsAtOnce(vk, show));
        }
    // The game's own Skippable scenes: DS2Fix skips them only with skipping on and the prompt hidden, never videos.
    CHECK(HandlesGameSkippable(true, false, true));         // a Skippable scene or a pre-rendered video
    CHECK_FALSE(HandlesGameSkippable(true, true, true));    // the game's own prompt does it
    CHECK_FALSE(HandlesGameSkippable(false, false, true));  // skipping off
    CHECK_FALSE(HandlesGameSkippable(true, false, false));  // not Skippable: DS2Fix's own fast-forward
}

TEST_CASE("story videos: DS2Fix's keys with the game's prompt") {
    CHECK(VideoKeys(true, true, true, true));          // a video playing in a Skippable scene, prompt shown
    CHECK_FALSE(VideoKeys(true, true, true, false));   // a Skippable cutscene without a video: the game's own prompt
    CHECK_FALSE(VideoKeys(true, true, false, true));   // not Skippable (DS2Fix's own scenes have their own path)
    CHECK_FALSE(VideoKeys(false, true, true, true));   // skipping off: no prompt at all
    CHECK_FALSE(VideoKeys(true, false, true, true));   // prompt hidden: HandlesGameSkippable (keys skip at once)
    CHECK(HandlesGameSkippable(true, false, true));    // ... which covers videos then
    // Esc shows the prompt only in a video (no pause menu during the load), never skips anywhere.
    CHECK(ShowsPromptIn(kEsc, true));
    CHECK_FALSE(ShowsPromptIn(kEsc, false));
    for (int vk : {0x57, 0x41, kEnter}) {
        CHECK(ShowsPromptIn(vk, true));
        CHECK(ShowsPromptIn(vk, false));
    }
    for (bool show : {true, false}) CHECK_FALSE(SkipsAtOnce(kEsc, show));
    CHECK(SkipsAtOnce(kSpace, true));                 // Space skips a video at once
    CHECK_FALSE(SkipsAtOnce(kEnter, true));           // Enter confirms the prompt
    CHECK_FALSE(PromptConfirms(true, 0.1, true));     // not the press that showed it
    CHECK(PromptConfirms(true, 0.5, true));
    CHECK_FALSE(GameConfirmCounts(false));            // the game's confirm from a held key is undone
    CHECK(GameConfirmCounts(true));                   // a controller's B stays the game's
}

TEST_CASE("CutsceneSkip: Esc pauses in every scene: it never skips, shows or confirms the prompt") {
    for (bool show : {true, false}) CHECK_FALSE(SkipsAtOnce(kEsc, show));
    CHECK_FALSE(IsPromptKey(kEsc));
    CHECK_FALSE(ShowsPrompt(kEsc));
    CHECK(ShowsPrompt('W'));  // any other key still shows it
    CHECK(ShowsPrompt(kEnter));
    // The game's own prompt check is passed over while Esc is down and a moment after its release.
    CHECK(PromptKeptFromEsc(true, -1));
    CHECK(PromptKeptFromEsc(true, 5.0));
    CHECK(PromptKeptFromEsc(false, 0.0));
    CHECK(PromptKeptFromEsc(false, kEscPromptGap - 0.01));
    CHECK_FALSE(PromptKeptFromEsc(false, kEscPromptGap));
    CHECK_FALSE(PromptKeptFromEsc(false, 2.0));
    CHECK_FALSE(PromptKeptFromEsc(false, -1));  // never released (never pressed)
    CHECK_FALSE(PromptKeptFromEsc(false, std::nan("")));
    CHECK_FALSE(PromptKeptFromEsc(false, INFINITY));
}

TEST_CASE("CutsceneSkip: an Esc in a scene with the prompt shown: no prompt, no confirm, the next Enter still skips") {
    // Frame by frame as PromptScene, with the game's own check (any key pressed shows, any key held confirms) passed
    // over while PromptKeptFromEsc says so.
    PromptFlags f;
    bool skipped = false;
    double now = 2.5, escUp = -1;
    auto frame = [&](double dt, bool escDown, bool otherDown, bool otherFresh) {
        now += dt;
        bool kept = PromptKeptFromEsc(escDown, escUp < 0 ? -1 : now - escUp);
        if (!kept) {
            if (f.shown && (escDown || otherDown)) f = {false, true};    // the game's confirm
            else if (!f.shown && (escDown || otherFresh)) f.shown = true;  // the game's show
        }
        if (f.confirmed && !GameConfirmCounts(false)) f = UndoGameConfirm(f);
        if (f.confirmed) skipped = true;
    };
    // Esc pressed, held 0.1 s, released: the prompt never shows.
    for (int i = 0; i < 6; ++i) frame(1.0 / 60, true, false, false);
    escUp = now;
    for (int i = 0; i < 6; ++i) frame(1.0 / 60, false, false, false);
    CHECK_FALSE(f.shown);
    CHECK_FALSE(skipped);
    // W shows it; then Esc again: no confirm (and the keyboard confirm would be undone anyway).
    frame(0.5, false, true, true);
    CHECK(f.shown);
    for (int i = 0; i < 6; ++i) frame(1.0 / 60, true, false, false);
    escUp = now;
    frame(0.2, false, false, false);
    CHECK(f.shown);
    CHECK_FALSE(f.confirmed);
    CHECK_FALSE(skipped);
}

TEST_CASE("CutsceneSkip: the HUD's cancel picture (the skip prompt's) is the left click, the menus' keep Esc") {
    CHECK(std::strcmp(kClickTexture, "mouse_button1") == 0);
    CHECK(PromptShowsClick(true, "ui_hud/!button_cancel-nopack.dds"));     // hudcanvas: the skip prompt
    CHECK(PromptShowsClick(true, "UI_HUD/!Button_Cancel-NoPack.DDS"));
    CHECK_FALSE(PromptShowsClick(true, "ui_core/!button_cancel-nopack.dds"));  // the navigation bars' Back
    CHECK_FALSE(PromptShowsClick(true, "!button_cancel-nopack.dds"));          // the title's preload, no category
    CHECK_FALSE(PromptShowsClick(true, "ui_core/!ui_button_cancel-nopack.dds"));
    CHECK_FALSE(PromptShowsClick(true, "ui_hud/!button_accept-nopack.dds"));
    CHECK_FALSE(PromptShowsClick(true, nullptr));                              // not found
    CHECK_FALSE(PromptShowsClick(false, "ui_hud/!button_cancel-nopack.dds"));  // switched off (F2 Dev > Testing)
}

TEST_CASE("CutsceneSkip: delays due in a step fire earliest first") {
    Delay d[5];
    d[0] = {5.0f, 3.3f, false};  // due in 1.7 s
    d[1] = {2.0f, 1.9f, false};  // due in 0.1 s
    d[2] = {1.0f, 0.2f, true};   // a loop: keeps its own pace
    d[3] = {9.0f, 3.3f, false};  // due after this step
    d[4] = {0.0f, 0.0f, false};  // a 0 s delay started this frame: due at once
    int order[5];
    int n = DueInStep(d, 5, 2.0f, order, 5);
    REQUIRE(n == 3);
    CHECK(order[0] == 4);
    CHECK(order[1] == 1);
    CHECK(order[2] == 0);
    // the game's test is strict: elapsed > duration
    Delay exact{1.0f, 0.5f, false};
    CHECK(DueInStep(&exact, 1, 0.5f, order, 1) == 0);
    CHECK(DueInStep(&exact, 1, 0.51f, order, 1) == 1);
    // the cap
    CHECK(DueInStep(d, 5, 2.0f, order, 2) == 2);
    Delay bad{std::nanf(""), 0.0f, false};
    CHECK(DueInStep(&bad, 1, 10.0f, order, 1) == 0);
}

TEST_CASE("CutsceneSkip: the delays move on by the scene's remaining time, no more") {
    // A skip at 3.3 of 12 s: 8.7 s in steps of 0.087 s.
    auto plan = PlanFastForward(12.0f, 3.3f);
    float remaining = 12.0f - 3.3f, advanced = 0;
    int steps = 0;
    while (steps < plan.maxSteps + 5) {
        float dt = DelayStep(plan.step, remaining, advanced);
        if (dt <= 0) break;
        advanced += dt;
        ++steps;
    }
    CHECK(advanced == doctest::Approx(remaining));
    CHECK(steps <= plan.maxSteps);
    CHECK(DelayStep(0.5f, 1.0f, 0.8f) == doctest::Approx(0.2f));
    CHECK(DelayStep(0.5f, 1.0f, 1.0f) == 0.0f);
    CHECK(DelayStep(0.5f, 1.0f, 2.0f) == 0.0f);
    CHECK(DelayStep(std::nanf(""), 1.0f, 0.0f) == 0.0f);
    // Z4_LD_08 Intro_Cine skipped at 3.3 s: the 5 s walk delay (started with the scene) comes due 1.7 s into the
    // fast-forward, before the scene's EndWalk event at 12 s, as in the game.
    Delay walk{5.0f, 3.3f, false};
    float t = 0;
    int order[1];
    while (DueInStep(&walk, 1, plan.step, order, 1) == 0) {
        walk.elapsed += plan.step;
        t += plan.step;
    }
    CHECK(3.3f + t + plan.step < 12.0f);
    CHECK(3.3f + t + plan.step >= 5.0f);
}

TEST_CASE("CutsceneSkip: scripted hold states") {
    CHECK(IsHeldState("Special - Walk Forward"));
    CHECK(IsHeldState("special - walk forward"));
    CHECK(IsHeldState("Idle - Cinematic"));
    CHECK(IsHeldState("Special - Idle Look Around (Cinematic)"));
    CHECK_FALSE(IsHeldState(kFreeState));
    CHECK_FALSE(IsHeldState("Scythe - Idle"));
    CHECK_FALSE(IsHeldState("Jump"));
    CHECK_FALSE(IsHeldState(""));
    CHECK_FALSE(IsHeldState("?"));
}

TEST_CASE("CutsceneSkip: control back after a skip") {
    using A = AfterSkip;
    // Intro_Cine skipped at 3.3 of 12 s: watched until 8.7 s + grace after the stop.
    A a;
    a.Start(100.0, 12.0f, 3.3f);
    CHECK(a.active);
    CHECK(a.until == doctest::Approx(100.0 + 8.7 + kAfterSkipGrace).epsilon(1e-4));
    CHECK(a.Tick(100.0, false, false, true) == A::None);  // the finish gave control back; Death free
    CHECK(a.Tick(101.0, false, false, true) == A::None);
    CHECK(a.Tick(101.7, false, true, true) == A::ResetMove);  // the late walk starts with control on: ended
    CHECK(a.Tick(101.8, false, true, true) == A::None);       // not every frame ...
    CHECK(a.Tick(102.3, false, true, true) == A::ResetMove);  // ... but again if it is still there
    CHECK(a.Tick(105.0, false, false, true) == A::None);
    CHECK(a.active);
    CHECK(a.Tick(109.8, false, false, true) == A::None);  // the natural end + grace: done
    CHECK_FALSE(a.active);
    CHECK(a.Tick(110.0, false, true, true) == A::None);  // after the watch nothing is touched
    CHECK(a.resets == 2);

    // A held state with control off is a scripted sequence (walking Death into the next scene): left alone.
    A b;
    b.Start(0.0, 10.0f, 2.0f);
    CHECK(b.Tick(0.0, false, false, false) == A::None);
    CHECK(b.Tick(1.0, false, true, false) == A::None);
    // Control off right after the stop (the finish's own doing) is not given back at the end.
    CHECK(b.Tick(20.0, false, false, false) == A::None);
    CHECK_FALSE(b.active);

    // Control switched off after the skip and still off at the natural end: given back.
    A c;
    c.Start(0.0, 10.0f, 2.0f);
    CHECK(c.Tick(0.0, false, false, true) == A::None);
    CHECK(c.Tick(2.0, false, false, false) == A::None);
    CHECK(c.Tick(8.9, false, false, false) == A::None);
    CHECK(c.Tick(9.1, false, false, false) == A::GiveControl);
    CHECK_FALSE(c.active);
    // ... unless the script gave it back itself meanwhile.
    A d;
    d.Start(0.0, 10.0f, 2.0f);
    CHECK(d.Tick(0.0, false, false, true) == A::None);
    CHECK(d.Tick(2.0, false, false, false) == A::None);
    CHECK(d.Tick(3.0, false, false, true) == A::None);
    CHECK(d.Tick(9.1, false, false, true) == A::None);
    CHECK_FALSE(d.active);

    // Another scene takes Death over: the watch ends, nothing is done.
    A e;
    e.Start(0.0, 10.0f, 2.0f);
    CHECK(e.Tick(0.0, false, false, true) == A::None);
    CHECK(e.Tick(1.0, true, true, true) == A::None);
    CHECK_FALSE(e.active);
    CHECK(e.Tick(2.0, false, true, true) == A::None);

    // A state that won't go away is tried a few times only; odd lengths keep the watch short.
    A f;
    f.Start(0.0, 60.0f, 1.0f);
    CHECK(f.until <= kAfterSkipMax + 1e-9);
    int n = 0;
    for (double t = 0; t < 30.0; t += 0.1) n += f.Tick(t, false, true, true) == A::ResetMove;
    CHECK(n == A::kMaxResets);
    A g;
    g.Start(5.0, std::nanf(""), 1.0f);
    CHECK(g.until == doctest::Approx(5.0 + kAfterSkipGrace));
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

TEST_CASE("Game's Skippable scenes: keyboard shows the prompt, only a later confirm key counts") {
    CHECK(GameSceneKeyShows('W'));
    CHECK(GameSceneKeyShows(kEnter));
    CHECK_FALSE(GameSceneKeyShows(kEsc));  // Esc never shows or confirms it
    CHECK(GameSceneConfirmKey(kEnter));
    CHECK(GameSceneConfirmKey(kSpace));
    CHECK_FALSE(GameSceneConfirmKey('W'));
    // W showed it at 10.0 (DS2Fix, shown seen at 10.02); W still held, the game confirms: undone
    CHECK_FALSE(GameSceneConfirmCounts(false, 0.0, 10.02, 10.05));
    // Enter pressed (10.0) showed it, still held a frame later: not a confirm (press before it was shown)
    CHECK_FALSE(GameSceneConfirmCounts(false, 10.0, 10.02, 10.05));
    // a fresh Enter with the prompt up confirms
    CHECK(GameSceneConfirmCounts(false, 11.0, 10.02, 11.03));
    // an old confirm press doesn't count for a later game confirm
    CHECK_FALSE(GameSceneConfirmCounts(false, 11.0, 10.02, 11.0 + kGameConfirmWindow + 0.1));
    // a controller: the game's own flow
    CHECK(GameSceneConfirmCounts(true, 0.0, 0.0, 5.0));
}
