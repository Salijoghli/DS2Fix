#include <doctest/doctest.h>

#include <cstring>
#include <string>

#include "captionlogic.h"

using namespace captionlogic;

namespace {
std::string Caption(const char* event) {
    const Rule* r = Match(event);
    return r ? r->text : "";
}
}  // namespace

TEST_CASE("captions: glob matching is case-insensitive with * for any run") {
    CHECK(Glob("abc", "ABC"));
    CHECK_FALSE(Glob("abc", "abcd"));
    CHECK(Glob("*_roar*", "Voc_Legion_Captain_Roar"));
    CHECK(Glob("*_roar*", "Voc_Legion_Hvy_Roar_100"));
    CHECK_FALSE(Glob("*_roar*", "Roar_Loop"));
    CHECK(Glob("Pickup_Book_Of_The_Dead*", "Pickup_Book_Of_The_Dead_Chapter"));
    CHECK(Glob("*", ""));
    CHECK(Glob("a*b*c", "aXXbYYc"));
    CHECK_FALSE(Glob("a*b*c", "aXXbYY"));
}

TEST_CASE("captions: the table picks the curated events") {
    CHECK(Caption("UI_Death_low_health_heartbeat") == "Heartbeat (low health)");
    CHECK(Caption("UI_level_up") == "Level up");
    CHECK(Caption("UI_level_up_skill").empty());  // exact names stay exact
    CHECK(Caption("UI_quest_objective_complete") == "Objective complete");
    CHECK(Caption("Puzzle_Correct") == "Puzzle: right");
    CHECK(Caption("puzzle_incorrect") == "Puzzle: wrong");
    CHECK(Caption("Pickup_Relic") == "Relic found");
    CHECK(Caption("Barrier_On") == "Barrier up");
    CHECK(Caption("ball_switch_activate_a") == "Switch activated");
    // Enemy telegraphs by part of the name
    CHECK(Caption("Absalom_Attack_Slam_Anticipation") == "Heavy attack coming");
    CHECK(Caption("Construct_Ghorn_Atk_Explode_Buildup") == "Attack charging");
    CHECK(Caption("Atk_TSlam_Warning") == "Attack warning");
    CHECK(Caption("Forge_LavaJet_Warn") == "Attack warning");
    CHECK(Caption("Voc_Legion_Common_Roar") == "Roar");
    CHECK(Caption("Dead_Lord_Atk_Summon_Start") == "Summoning");
    CHECK(Caption("AngelBrute_Spawn_Emerge") == "Enemy emerging");
    CHECK(Caption("Construct_Sentinel_Alert") == "Enemy alerted");
}

TEST_CASE("captions: Death's own, UI, music and voice-over never get an enemy caption") {
    CHECK(Caption("Death_Voc_Breath").empty());
    CHECK(Caption("Voc_Death_Push_Ball").empty());
    CHECK(Caption("UI_options_value_confirm").empty());
    CHECK(Caption("MUS_Combat_Stinger").empty());
    CHECK(Caption("vo_low_health_absalom_01").empty());
    CHECK(Caption("armor_leather_foley_run").empty());
    CHECK(Caption("global_headmute").empty());
    CHECK(Caption("cutscene_2D_start").empty());
    CHECK(Caption("").empty());
    CHECK(Match(nullptr) == nullptr);
    // Every rule's text is short enough for one caption line.
    for (const Rule& r : kRules) {
        CAPTURE(r.pattern);
        CHECK(std::strlen(r.text) <= 32);
        CHECK(Match(r.pattern[0] == '*' ? "Enemy_x_warning" : r.pattern) != nullptr);
    }
}

TEST_CASE("captions: side of a sound from the listener's front and top") {
    const Vec front{0, 0, 1}, top{0, 1, 0}, at{10, 2, 10};  // Wwise: x right, y up, z forward
    CHECK(SideOf(front, top, at, Vec{20, 2, 11}) == Side::Right);
    CHECK(SideOf(front, top, at, Vec{0, 2, 11}) == Side::Left);
    CHECK(SideOf(front, top, at, Vec{10, 2, 30}) == Side::None);    // ahead
    CHECK(SideOf(front, top, at, Vec{11, 2, 0}) == Side::Behind);   // behind, a little right
    CHECK(SideOf(front, top, at, Vec{10, 2, 10}) == Side::None);    // at the listener
    CHECK(SideOf(front, top, at, Vec{12, 30, 12}) == Side::None);   // above, ahead
    CHECK(SideOf(Vec{}, top, at, Vec{20, 2, 10}) == Side::None);    // no listener orientation yet
    // Turned 90 degrees right (front = +x): a sound at +x is ahead, one at -z is to the right.
    CHECK(SideOf(Vec{1, 0, 0}, top, Vec{}, Vec{5, 0, 0}) == Side::None);
    CHECK(SideOf(Vec{1, 0, 0}, top, Vec{}, Vec{0, 0, -5}) == Side::Right);
}

TEST_CASE("captions: board keeps the newest lines, refreshes repeats and fades") {
    Board b;
    b.Add("Roar", Side::Left, 0);
    b.Add("Roar", Side::Right, 1);  // the same caption again: one line, new side and time
    CHECK(b.n == 1);
    CHECK(b.lines[0].side == Side::Right);
    CHECK(b.lines[0].until == doctest::Approx(1 + Board::kHold));
    b.Add("A", Side::None, 1);
    b.Add("B", Side::None, 1);
    b.Add("C", Side::None, 1);
    b.Add("D", Side::None, 1);  // full: the oldest ("Roar") goes
    REQUIRE(b.n == Board::kMax);
    CHECK(std::string(b.lines[0].text) == "A");
    CHECK(std::string(b.lines[3].text) == "D");
    CHECK(Board::Alpha(b.lines[0], 1.0) == doctest::Approx(0.0f));
    CHECK(Board::Alpha(b.lines[0], 1.5) == doctest::Approx(1.0f));
    CHECK(Board::Alpha(b.lines[0], 1 + Board::kHold + Board::kFadeOut / 2) == doctest::Approx(0.5f));
    b.Expire(1 + Board::kHold + Board::kFadeOut + 0.01);
    CHECK(b.n == 0);
}

TEST_CASE("captions: construct attacks (Forge Lands) get a caption, their swings and hits don't") {
    CHECK(Caption("Construct_Melee_Atk_Chop_Start") == "Enemy attack");
    CHECK(Caption("Construct_Ranged_Atk_Swing_Start") == "Enemy attack");
    CHECK(Caption("Construct_Champion_Atk_Smash_Start") == "Enemy attack");
    CHECK(Caption("Construct_Boss_Attack_Start") == "Enemy attack");
    CHECK(Caption("Construct_Champion_Atk_Charge_Start") == "Attack charging");
    CHECK(Caption("Construct_Ghorn_Atk_Explode_Buildup") == "Attack charging");
    CHECK(Caption("Dead_Lord_Atk_Summon_Start") == "Summoning");  // the specific rule before the general one
    CHECK(Caption("Construct_Melee_Atk_Chop_Whoosh").empty());
    CHECK(Caption("Construct_Melee_Atk_Chop_Strike").empty());
    CHECK(Caption("Construct_Hulk_Atk_Ground_Impact").empty());
    CHECK(Caption("D_Atk_Combo_Start").empty());  // Death's own
}

TEST_CASE("captions: fight names are kept for the log when no caption came in two minutes of fighting") {
    FightNames f;
    CHECK(CombatSound("Construct_Melee_Atk_Chop_Whoosh"));
    CHECK_FALSE(CombatSound("Ambient_Wind_Loop"));
    f.Event("Ambient_Wind_Loop", false, 0);  // no fight yet: not kept
    CHECK(f.n == 0);
    f.Event("Construct_Hulk_Atk_Ground_Impact", false, 1);
    f.Event("Prowler_Mouth_Foley", false, 2);  // within the fight gap: kept
    f.Event("Prowler_Mouth_Foley", false, 3);  // once
    CHECK(f.n == 2);
    double now = 3;
    bool fired = false;
    for (int i = 0; i < 200 && !fired; ++i) {
        now += 1;
        if (i % 4 == 0) f.Event("Construct_Melee_Atk_Chop_Whoosh", false, now);
        fired = f.Tick(1.0, now, true);
    }
    CHECK(fired);
    CHECK(f.fought >= FightNames::kFightSeconds);
    CHECK_FALSE(f.Tick(1.0, now + 1, true));  // once
    FightNames g;
    g.Event("Construct_Melee_Atk_Chop_Start", true, 0);  // a caption came: nothing to report
    for (int i = 0; i < 300; ++i) CHECK_FALSE(g.Tick(1.0, i, true));
    FightNames h;
    h.Event("x_attack", false, 0);
    CHECK_FALSE(h.Tick(200.0, 100, true));  // 100 s after the last combat sound: not fighting
}
