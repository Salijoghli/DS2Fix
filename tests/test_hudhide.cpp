#include <doctest/doctest.h>

#include "hudhidelogic.h"

using namespace hudhide;

TEST_CASE("hudhide: nothing hidden by default") {
    State s;
    CHECK_FALSE(HideGearFollowers(s));
    CHECK_FALSE(ForceGearFollowers(s));
    CHECK_FALSE(HideSplitterPrompt(s));
    CHECK_FALSE(HideBossBar(s));
    CHECK_FALSE(HideWrathMenu(s));
    CHECK_FALSE(HidePotions(s));
    CHECK_FALSE(HideHealth(s));
}

TEST_CASE("hudhide: the whole-HUD hide keeps every clip hidden") {
    State s;
    s.hudHidden = true;
    CHECK(ForceGearFollowers(s));
    CHECK(HideGearFollowers(s));
    CHECK(HideSplitterPrompt(s));
    CHECK(HideBossBar(s));
    CHECK(HideWrathMenu(s));
    CHECK(HidePotions(s));
    CHECK_FALSE(HideHealth(s));  // its control isn't drawn under the flag: left to the game
    // Given back hidden while the flag is still on (the game's cutscene hide after ours).
    CHECK_FALSE(FadedVisibleAfter(s, 2));
    CHECK_FALSE(WrathMenuVisibleAfter(s));
}

TEST_CASE("hudhide: hiding the gear icon takes the pips, overheat meter and Splitter prompt along") {
    State s;
    s.hideGearIcon = true;
    CHECK(ForceGearFollowers(s));
    CHECK(HideSplitterPrompt(s));
    CHECK_FALSE(HideBossBar(s));
    CHECK_FALSE(HideWrathMenu(s));
}

TEST_CASE("hudhide: single parts") {
    State s;
    s.hideSplitter = true;
    CHECK(HideSplitterPrompt(s));
    CHECK_FALSE(HideGearFollowers(s));
    s = {};
    s.splitterInIcon = true;
    CHECK(HideGearFollowers(s));
    CHECK(ForceGearFollowers(s));  // forced every frame: Redemption under Soul Splitter fades its pips on
    s = {};
    s.hideBoss = true;
    CHECK(HideBossBar(s));
    CHECK_FALSE(HideWrathMenu(s));
    s = {};
    s.hideWrath = true;
    CHECK(HideWrathMenu(s));
    CHECK_FALSE(HideBossBar(s));
    s = {};
    s.hidePotions = true;
    CHECK(HidePotions(s));
    CHECK_FALSE(HideHealth(s));
    s = {};
    s.hideHealth = true;
    CHECK(HideHealth(s));
    CHECK_FALSE(HidePotions(s));
}

TEST_CASE("hudhide: faded clips given back as the movie's state says") {
    State s;
    CHECK_FALSE(FadedVisibleAfter(s, 0));  // INVISIBLE: not up
    CHECK(FadedVisibleAfter(s, 1));        // fading in
    CHECK(FadedVisibleAfter(s, 2));        // visible
    CHECK(FadedVisibleAfter(s, 3));        // fading out: still drawn until it ends
    CHECK(WrathMenuVisibleAfter(s));
}

TEST_CASE("hudhide: part keys and values") {
    CHECK(PartIndex(L"HealthBars") == kHealthBars);
    CHECK(PartIndex(L"wrathmenu") == kWrathMenu);
    CHECK(PartIndex(L"HideMinimap") == -1);
    CHECK(PartIndex(nullptr) == -1);
    CHECK(ParseMode(L"Auto", false) == kAuto);
    CHECK(ParseMode(L"hidden", false) == kHidden);
    CHECK(ParseMode(L"ALWAYS", true) == kAlways);
    CHECK(ParseMode(L"Always", false) == -1);  // not offered for event-only parts
    CHECK(ParseMode(L"", true) == -1);
    CHECK(ParseMode(L"1", true) == -1);
    // Always is offered exactly for the parts that go away when nothing happens: the game's timers, ShowWhen = Fights.
    for (int i = 0; i < kPartCount; ++i)
        CHECK(kParts[i].canAlways == (i == kHealthBars || i == kPotions || i == kGilt || i == kGearIcon || i == kMinimap));
}

TEST_CASE("hudhide: older keys are read while the new key is missing") {
    const PartDef& minimap = kParts[kMinimap];
    const PartDef& health = kParts[kHealthBars];
    const PartDef& gilt = kParts[kGilt];
    const PartDef& wrath = kParts[kWrathMenu];
    CHECK(ResolveMode(minimap, L"", L"1", L"") == kHidden);
    CHECK(ResolveMode(minimap, L"", L"0", L"") == kAuto);
    CHECK(ResolveMode(minimap, L"", L"", L"") == kAuto);
    CHECK(ResolveMode(minimap, L"", L"true", L"") == kHidden);
    CHECK(ResolveMode(health, L"", L"", L"1") == kAlways);
    CHECK(ResolveMode(health, L"", L"", L"on") == kAlways);
    CHECK(ResolveMode(gilt, L"", L"1", L"1") == kHidden);  // Hide wins over Always
    CHECK(ResolveMode(gilt, L"", L"0", L"1") == kAlways);
    CHECK(ResolveMode(wrath, L"", L"", L"") == kHidden);  // nothing set: the part's default
    // The wrath quick menu is Hidden by default, every other part Auto (the Soul Splitter prompt too, so a new player
    // sees how to switch forms); an older HideSplitterPrompt = 1 / 0 is the player's choice.
    const PartDef& splitter = kParts[kSplitterPrompt];
    for (int i = 0; i < kPartCount; ++i)
        CHECK(kParts[i].def == (i == kWrathMenu ? kHidden : kAuto));
    CHECK(ResolveMode(splitter, L"", L"", L"") == kAuto);
    CHECK(ResolveMode(splitter, L"", L"0", L"") == kAuto);
    CHECK(ResolveMode(splitter, L"", L"1", L"") == kHidden);
    CHECK(ResolveMode(splitter, L"Auto", L"", L"") == kAuto);
    // The new key wins when it holds a valid value; an invalid one falls back to the older keys.
    CHECK(ResolveMode(minimap, L"Auto", L"1", L"") == kAuto);
    CHECK(ResolveMode(health, L"Hidden", L"", L"1") == kHidden);
    CHECK(ResolveMode(health, L"bogus", L"", L"1") == kAlways);
    CHECK(ResolveMode(minimap, L"Always", L"1", L"") == kAlways);  // offered since ShowWhen
    CHECK(ResolveMode(minimap, L"Always", L"", L"") == kAlways);
    CHECK(ResolveMode(kParts[kReticle], L"Always", L"", L"") == kAuto);  // not offered: its default
}

TEST_CASE("hudhide: only in fights") {
    FightView v;
    Signs s;
    s.gear = 0, s.health = 1.0f;
    v.Enter(100);
    v.Update(s, 100);
    CHECK(v.Fight(104.9));  // just arrived: everything shows for a moment
    CHECK_FALSE(v.Fight(105.1));
    CHECK_FALSE(v.Gear(105.1));
    CHECK_FALSE(v.Bars(105.1));
    SUBCASE("the game's combat flag, then 5 seconds") {
        s.combat = true;
        v.Update(s, 200);
        s.combat = false;
        v.Update(s, 201);
        CHECK(v.Fight(204.9));
        CHECK(v.Gear(204.9));
        CHECK(v.Bars(204.9));
        CHECK_FALSE(v.Fight(205.1));
    }
    SUBCASE("a living boss keeps it up") {
        s.boss = true;
        for (double t = 200; t < 260; t += 1) {
            v.Update(s, t);
            CHECK(v.Fight(t));
        }
    }
    SUBCASE("locked on to an enemy") {
        s.locked = true;
        v.Update(s, 200);
        s.locked = false;
        v.Update(s, 201);
        CHECK(v.Fight(204.9));
        CHECK_FALSE(v.Fight(205.1));
    }
    SUBCASE("an enemy noticed him") {
        s.threat = 300;
        v.Update(s, 300.1);
        CHECK(v.Fight(304.9));
        v.Update(s, 306);  // the same old threat doesn't bring it back
        CHECK_FALSE(v.Fight(306));
    }
    SUBCASE("a gear change or aiming shows the gear icon alone") {
        s.gear = 1;
        v.Update(s, 200);
        CHECK(v.Gear(202.9));
        CHECK_FALSE(v.Fight(202.9));
        CHECK_FALSE(v.Gear(203.1));
        s.gear = -2;  // not known for a moment (a menu): no change
        v.Update(s, 210);
        s.gear = 1;
        v.Update(s, 211);
        CHECK_FALSE(v.Gear(211));
        s.aiming = true;
        v.Update(s, 220);
        CHECK(v.Gear(222));
    }
    SUBCASE("low health keeps the bars up, not the rest") {
        s.health = 0.29f;
        v.Update(s, 200);
        CHECK(v.Bars(200));
        CHECK_FALSE(v.Fight(200));
        s.health = 0.33f;  // still low until over 35 %
        v.Update(s, 201);
        CHECK(v.Bars(201));
        s.health = -1;  // not readable: as before
        v.Update(s, 202);
        CHECK(v.Bars(202));
        s.health = 0.36f;
        v.Update(s, 203);
        CHECK_FALSE(v.Bars(203));
    }
}
