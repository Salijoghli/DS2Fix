// Regression tests for the small always-on fixes (src/smallfixlogic.h; docs/regression.md).
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "smallfixlogic.h"

using namespace smallfix;

TEST_CASE("smallfix: many-core CPUs: the job system sees at most 8 processors (#72)") {
    struct Case {
        uint32_t in, out;
    } cases[] = {{1, 1}, {4, 4}, {8, 8}, {9, 8}, {16, 8}, {32, 8}, {128, 8}};
    for (auto c : cases) CHECK(CappedProcessors(c.in) == c.out);
    // the measurement probe's lower cap; out-of-range caps fall back to the normal one
    CHECK(CappedProcessors(12, 4) == 4);
    CHECK(CappedProcessors(3, 4) == 3);
    CHECK(CappedProcessors(12, 1) == 8);
    CHECK(CappedProcessors(12, 9) == 8);
}

namespace {
struct Ach {
    std::string name;
    bool got;
    bool answers = true;
};
Bfa Run(const std::vector<Ach>& list) {
    return BfaVerdict(static_cast<uint32_t>(list.size()), [&](uint32_t i, const char*& name, bool& got) {
        name = list[i].name.c_str();
        got = list[i].got;
        return list[i].answers;
    });
}
}  // namespace

TEST_CASE("smallfix: BFA unlocks once every other achievement is unlocked (#54)") {
    CHECK(Run({{"ACH_A", true}, {"ACH_B", true}, {"BFA", false}}) == Bfa::kUnlock);
    CHECK(Run({{"BFA", false}, {"ACH_A", true}, {"ACH_B", true}}) == Bfa::kUnlock);  // any order
    SUBCASE("one other still locked: wait") { CHECK(Run({{"ACH_A", true}, {"ACH_B", false}, {"BFA", false}}) == Bfa::kWait); }
    SUBCASE("BFA already unlocked: done, stop checking") {
        CHECK(Run({{"ACH_A", false}, {"BFA", true}}) == Bfa::kWait);  // a locked one before BFA is seen: still waiting
        CHECK(Run({{"BFA", true}, {"ACH_A", false}}) == Bfa::kDone);
        CHECK(Run({{"ACH_A", true}, {"BFA", true}}) == Bfa::kDone);
    }
    SUBCASE("no BFA in Steam's list: never unlock") { CHECK(Run({{"ACH_A", true}, {"ACH_B", true}}) == Bfa::kWait); }
    SUBCASE("Steam doesn't answer / empty name / odd count: wait") {
        CHECK(Run({{"ACH_A", true, false}, {"BFA", false}}) == Bfa::kWait);
        CHECK(Run({{"", true}, {"BFA", false}}) == Bfa::kWait);
        CHECK(Run({{"BFA", false}}) == Bfa::kWait);
        CHECK(Run({}) == Bfa::kWait);
    }
    SUBCASE("the game's 50 names, 49 unlocked") {
        std::vector<Ach> all;
        for (int i = 0; i < 50; ++i) all.push_back({i == 48 ? "BFA" : "ACH_" + std::to_string(i), i != 48});
        CHECK(Run(all) == Bfa::kUnlock);
        all[3].got = false;
        CHECK(Run(all) == Bfa::kWait);
    }
}

TEST_CASE("smallfix: the Bloodless: kills by anything but Death or his horse are credited (#46)") {
    // bloodless, testAll, havePlayer, attackerIsPlayer, attackerIsHorse, shapeOk -> credit
    struct Case {
        const char* what;
        bool b, all, p, ap, ah, shape, credit;
    } cases[] = {
        {"summoned ghoul kills a Bloodless", true, false, true, false, false, true, true},
        {"no attacker (crows' damage over time)", true, false, true, false, false, true, true},
        {"Death's own kill: the game counts it", true, false, true, true, false, true, false},
        {"Despair's kill: the game redirects it", true, false, true, false, true, true, false},
        {"player not found", true, false, false, false, false, true, false},
        {"unexpected registers", true, false, true, false, false, false, false},
        {"another enemy dies", false, false, true, false, false, true, false},
        {"probe's test mode: any creature", false, true, true, false, false, true, true},
    };
    for (auto& c : cases) {
        INFO(c.what);
        CHECK(CreditToDeath(c.b, c.all, c.p, c.ap, c.ah, c.shape) == c.credit);
    }
}

TEST_CASE("smallfix: a video stuck on its sound plays without it after 2.5 s (#64)") {
    VideoWatch w;
    int v = 0;
    const void* bink = &v;
    SUBCASE("frames come due: nothing happens") {
        for (double t = 0; t < 10; t += 1.0 / 30) CHECK(VideoStep(w, bink, 1, t, false, false) == Video::kNone);
    }
    SUBCASE("BinkWait says wait for 2.5 s in a row: sound off once, then 'plays now' once") {
        Video last = Video::kNone;
        double t = 0;
        for (; t < 2.49; t += 1.0 / 60) CHECK(VideoStep(w, bink, 1, t, true, false) == Video::kNone);
        for (; t < 2.6 && last == Video::kNone; t += 1.0 / 60) last = VideoStep(w, bink, 1, t, true, false);
        CHECK(last == Video::kTurnSoundOff);
        for (int i = 0; i < 300; ++i, t += 1.0 / 60) CHECK(VideoStep(w, bink, 1, t, true, false) == Video::kNone);
        CHECK(VideoStep(w, bink, 1, t, false, false) == Video::kPlaysNow);
        CHECK(VideoStep(w, bink, 1, t + 0.01, false, false) == Video::kNone);
    }
    SUBCASE("paused by the game: never stuck") {
        for (double t = 0; t < 10; t += 1.0 / 60) CHECK(VideoStep(w, bink, 1, t, true, true) == Video::kNone);
    }
    SUBCASE("a gap in the calls (alt-tab) restarts the count") {
        for (double t = 0; t < 2.0; t += 1.0 / 60) VideoStep(w, bink, 1, t, true, false);
        for (double t = 3.0; t < 5.0; t += 1.0 / 60) CHECK(VideoStep(w, bink, 1, t, true, false) == Video::kNone);
    }
    SUBCASE("a new video (BinkOpen) at the same address starts over") {
        for (double t = 0; t < 2.0; t += 1.0 / 60) VideoStep(w, bink, 1, t, true, false);
        for (double t = 2.0; t < 4.0; t += 1.0 / 60) CHECK(VideoStep(w, bink, 2, t, true, false) == Video::kNone);
    }
}

TEST_CASE("smallfix: an actor's light is released once, not twice (exit crash at +0x524B1F)") {
    CHECK(SkipFirstLightRelease(true, 1));   // the case seen in game: the actor's own reference only
    CHECK(SkipFirstLightRelease(true, 2));   // another holder: still one release for the actor's one reference
    CHECK_FALSE(SkipFirstLightRelease(false, 1));  // no light: the game's code returns before the releases
    CHECK_FALSE(SkipFirstLightRelease(true, 0));
    CHECK_FALSE(SkipFirstLightRelease(true, -1));
    CHECK_FALSE(SkipFirstLightRelease(true, static_cast<int32_t>(0xDEADDEADu)));  // already destroyed: left to the game
    CHECK_FALSE(SkipFirstLightRelease(true, kMaxLiveRefs));
}

TEST_CASE("smallfix: Soul Splitter split stores Death's data after the split") {
    int death = 0, other = 0;
    SplitStoreDefer s;
    CHECK_FALSE(s.Skip(&death, true, true));  // outside a split: every store runs (map loads, saves)
    s.StoreRan();
    CHECK(s.CatchUp(10) == nullptr);
    // deferAll: nothing stored inside the split, one catch-up from the next frame unless the game stored first
    s.Enter();
    CHECK(s.Skip(&death, true, true));
    CHECK(s.Skip(&death, true, true));
    s.StoreRan();                       // a store inside the split doesn't count (none runs there anyway)
    CHECK(s.CatchUp(100) == nullptr);   // still inside
    s.Leave(100);
    CHECK(s.CatchUp(100) == nullptr);   // the split's own frame: the game's store after the split may still come
    CHECK(s.CatchUp(101) == &death);    // none came: catch up once
    CHECK(s.CatchUp(102) == nullptr);
    s.Enter();
    CHECK(s.Skip(&death, true, true));
    s.Leave(200);
    s.StoreRan();                       // the game stored right after the split (seen in game): nothing owed
    CHECK(s.CatchUp(201) == nullptr);
    CHECK_FALSE(s.Skip(nullptr, true, true));
    // once: the first store of the split runs, the same body again is skipped
    s.Enter();
    CHECK_FALSE(s.Skip(&death, false, true));
    CHECK(s.Skip(&death, false, true));
    CHECK_FALSE(s.Skip(&other, false, true));
    s.Enter();                          // nested: the same split
    CHECK(s.Skip(&other, false, true));
    s.Leave(300);
    s.Leave(300);
    s.Leave(300);                       // an extra leave is harmless
    CHECK(s.depth == 0);
    CHECK(s.CatchUp(301) == nullptr);   // once never owes a store
    CHECK_FALSE(s.Skip(&death, false, true));  // after the split: stored again
    s.Enter();
    CHECK_FALSE(s.Skip(&death, false, false));  // both off: the game's stores
    CHECK_FALSE(s.Skip(&death, false, false));
    s.Leave(400);
}

TEST_CASE("smallfix: the gilt a store adds for pickups in flight") {
    const int32_t cats[] = {0, 1, 2, 0, 0};
    const float vals[] = {125.9f, 50.f, 30.f, 10.f, 0.5f};
    CHECK(FlyingGilt(cats, vals, 5) == 135);  // truncated per pickup, as cvttss2si: 125 + 10 + 0
    CHECK(FlyingGilt(cats, vals, 0) == 0);
    CHECK(FlyingGilt(cats + 1, vals + 1, 2) == 0);  // health / wrath only
}

TEST_CASE("the game's square pictures fit the screen's height") {
    for (auto [h, want] : {std::pair{2160, 2048}, {1440, 1024}, {1200, 1024}, {1080, 1024}, {1024, 1024}, {900, 512}, {768, 512},
                           {720, 512}, {600, 512}, {480, 256}})
        CHECK(smallfix::PictureSize(h) == want);
}
