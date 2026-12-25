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
    CHECK_FALSE(Glob("*_roar*", "Roar_Loop"));
    CHECK(Glob("Pickup_Book_Of_The_Dead*", "Pickup_Book_Of_The_Dead_Chapter"));
    CHECK(Glob("*", ""));
    CHECK(Glob("a*b*c", "aXXbYYc"));
    CHECK_FALSE(Glob("a*b*c", "aXXbYY"));
}

TEST_CASE("captions: sound names only for the world and the UI") {
    CHECK(Caption("UI_Death_low_health_heartbeat") == "Heartbeat (low health)");
    CHECK(Caption("UI_level_up") == "Level up");
    CHECK(Caption("UI_level_up_skill").empty());  // exact names stay exact
    CHECK(Caption("UI_quest_objective_complete") == "Objective complete");
    CHECK(Caption("Puzzle_Correct") == "Puzzle: right");
    CHECK(Caption("puzzle_incorrect") == "Puzzle: wrong");
    CHECK(Caption("Pickup_Relic") == "Relic found");
    CHECK(Caption("Barrier_On") == "Barrier up");
    CHECK(Caption("ball_switch_activate_a") == "Switch activated");
    // No enemy sound names at all (2026-12-08: allies and NPCs play the same footsteps and voices; the Absalom fight's
    // attacks, movement, idle loops; the old wind-up / roar / summon / spawn patterns): the combat captions cover them.
    for (const char* n : {"Absalom_Attack_Swipe1", "Absalom_Attack_Backhand", "Absalom_Corruption_Movement_Short",
                          "Absalom_Foley_Footstep_Slow", "Absalom_Foley_Armor_Slow_HV", "Absalom_Corruption_Loop_Idle_01",
                          "Absalom_Attack_Slam_Anticipation", "Voc_Legion_Common_Roar", "Dead_Lord_Atk_Summon_Start",
                          "Construct_Melee_Atk_Chop_Start", "voc_Stalker_Idle", "Construct_Sentinel_Alert",
                          "vo_player_ko_absalom_01", "voc_dust_caw_angry", "dust_slow_wingflap", "dust_glide_loop",
                          "footstep_creature_large_stone_run", "footstep_creature_medium_stone_run",
                          "Despair_footstep_creature_large_run", "Construct_Common_Spawn_Portal", "voc_Ghoul_Idle"}) {
        CAPTURE(n);
        CHECK(Caption(n).empty());
    }
}

TEST_CASE("captions: Death's own, UI, music and voice-over never get an enemy caption") {
    CHECK(Caption("Voc_Death_Push_Ball").empty());
    CHECK(Caption("MUS_Combat_Stinger").empty());
    CHECK(Caption("Chest_Rare_SpawnPortal").empty());
    CHECK(Caption("").empty());
    CHECK(Match(nullptr) == nullptr);
    for (const Rule& r : kRules) {
        CAPTURE(r.pattern);
        CHECK(std::strlen(r.text) <= 32);
        CHECK((r.group != Group::World || r.prio == Prio::World));
        CHECK(Match(r.pattern) != nullptr);
    }
}

TEST_CASE("captions: continuing sounds show once while they go on") {
    Quiet q;
    const Rule* beat = Match("UI_Death_low_health_heartbeat");
    REQUIRE(beat);
    CHECK(q.Allow(beat, 10));
    CHECK_FALSE(q.Allow(beat, 11));  // still beating
    CHECK_FALSE(q.Allow(beat, 14));  // ... every 3 s: the same low-health spell
    CHECK(q.Allow(beat, 20));        // 6 s without: a new one
    const Rule* puzzle = Match("Puzzle_Correct");
    CHECK(q.Allow(puzzle, 1));
    CHECK(q.Allow(puzzle, 1));
}

TEST_CASE("captions: enemy captions only for actors hostile to Death") {
    // Hostile and targeting Death: shown.
    CHECK(CombatShown(Source::Action, true, true));
    CHECK(CombatShown(Source::ScriptAttack, true, true));
    CHECK(CombatShown(Source::Alert, true, true));
    CHECK(CombatShown(Source::Spawn, true, false));  // an encounter spawn has no target yet
    // Allies, NPCs, Death's summons, Despair (the game's isEnemy says no): never, whatever they do.
    for (Source s : {Source::Action, Source::ScriptAttack, Source::Alert, Source::Spawn}) {
        CHECK_FALSE(CombatShown(s, false, true));
        CHECK_FALSE(CombatShown(s, false, false));
    }
    // A hostile one busy with something else (another target): no line.
    CHECK_FALSE(CombatShown(Source::Action, true, false));
    CHECK_FALSE(CombatShown(Source::Alert, true, false));
}

TEST_CASE("captions: words of data names") {
    std::string out;
    ForEachWord("AttackSwipe2_End", [&](const char* w) {
        out += std::string(w) + ",";
        return false;
    });
    CHECK(out == "attack,swipe,end,");
    out.clear();
    ForEachWord("Atk_TSlam-Start HTMLText", [&](const char* w) {
        out += std::string(w) + ",";
        return false;
    });
    CHECK(out == "atk,t,slam,start,html,text,");
}

TEST_CASE("captions: AI actions say what an enemy starts (Absalom's and other creatures' data names)") {
    // Absalom (absolom/tendrils CombatBehavior): attacks by ID; the follow-ups, turns and moves get nothing.
    CHECK(ClassifyAction("AttackSwipe", "", 0) == Combat::Attack);
    CHECK(ClassifyAction("AttackSwipeFar", "", 0) == Combat::Attack);
    CHECK(ClassifyAction("AttackSpin2", "", 0) == Combat::Attack);
    CHECK(ClassifyAction("AttackJump", "", 0) == Combat::Heavy);
    CHECK(ClassifyAction("AttackSwipeEnd", "", 0) == Combat::None);
    CHECK(ClassifyAction("TurnR", "MoveToFastTurn", 0) == Combat::None);
    CHECK(ClassifyAction("EvadeBack", "", 0) == Combat::None);
    CHECK(ClassifyAction("Stunned", "", 0) == Combat::None);
    CHECK(ClassifyAction("MoveTo", "", 0) == Combat::None);
    // Others
    CHECK(ClassifyAction("Atk_Summon_Start", "", 0) == Combat::Summon);
    CHECK(ClassifyAction("DL_Champ_Summon_Go", "", 0) == Combat::Summon);
    CHECK(ClassifyAction("Taunt_A", "", 0) == Combat::Roar);
    CHECK(ClassifyAction("Roar_L_Start", "", 0) == Combat::Roar);
    CHECK(ClassifyAction("Ground_Taunt_A", "", 0) == Combat::Roar);
    CHECK(ClassifyAction("Construct_AtkHeavy", "", 0) == Combat::Heavy);
    CHECK(ClassifyAction("Atk_TSlam", "", 0) == Combat::Heavy);
    CHECK(ClassifyAction("AngelBrute_Spawn_Emerge", "", 0) == Combat::Appear);
    CHECK(ClassifyAction("Atk_Leap_Windup", "", 0) == Combat::Heavy);
    // The MoveState when the ID says nothing
    CHECK(ClassifyAction("Action3", "Attack1_Bite", 0) == Combat::Attack);
    CHECK(ClassifyAction("", "Shoot_Fireball", 0) == Combat::Attack);
    // AttackType (the combat manager's attack) makes a plain name an attack, not a move or an end
    CHECK(ClassifyAction("Combo3", "Combo3", 1) == Combat::Attack);
    CHECK(ClassifyAction("Primary", "State_A", 2) == Combat::Attack);
    CHECK(ClassifyAction("Approach", "Strafe", 1) == Combat::None);
    CHECK(ClassifyAction("Primary", "State_A", 0) == Combat::None);
    CHECK(ClassifyAction(nullptr, nullptr, 0) == Combat::None);
    CHECK(ClassifyAction(nullptr, nullptr, 3) == Combat::Attack);
}

TEST_CASE("captions: combat texts, priorities and the boss's name") {
    CHECK(std::string(CombatText(Combat::Attack)) == "Enemy attack");
    CHECK(std::string(CombatText(Combat::Heavy)) == "Heavy attack coming");
    CHECK(std::string(CombatText(Combat::Alert)) == "Enemy alerted");
    CHECK(CombatPrio(Combat::Heavy) == Prio::Attack);
    CHECK(CombatPrio(Combat::Roar) == Prio::Alert);
    CHECK(CombatCaption(Combat::Attack, nullptr) == "Enemy attack");
    CHECK(CombatCaption(Combat::Attack, "") == "Enemy attack");
    CHECK(CombatCaption(Combat::Attack, "Absalom") == "Absalom: attack");
    CHECK(CombatCaption(Combat::Heavy, "Absalom") == "Absalom: heavy attack");
    CHECK(CombatCaption(Combat::Roar, "The Wailing Host") == "The Wailing Host: roar");
}

TEST_CASE("captions: side from the rendered camera (Z up, horizontal angle only)") {
    const Vec cam{0, 0, 100}, fwd{1, 0, -0.3f}, right{0, -1, 0};  // looking along +x, a little down; right = -y
    CHECK(SideOnScreen(cam, fwd, right, Vec{500, 0, 0}) == Side::None);       // ahead
    CHECK(SideOnScreen(cam, fwd, right, Vec{500, 200, 0}) == Side::None);     // 22 degrees off: still ahead
    CHECK(SideOnScreen(cam, fwd, right, Vec{100, -500, 0}) == Side::Right);
    CHECK(SideOnScreen(cam, fwd, right, Vec{100, 500, 0}) == Side::Left);
    CHECK(SideOnScreen(cam, fwd, right, Vec{-500, 50, 0}) == Side::Behind);
    CHECK(SideOnScreen(cam, fwd, right, Vec{-300, -400, 900}) == Side::Behind);  // height doesn't count
    CHECK(SideOnScreen(cam, fwd, right, Vec{0, 0, 500}) == Side::None);          // straight above: no place
    CHECK(SideOnScreen(cam, Vec{}, right, Vec{0, 500, 0}) == Side::None);        // no camera yet
}

TEST_CASE("captions: side of a sound from the listener's front and top (Wwise)") {
    const Vec front{0, 0, 1}, top{0, 1, 0}, at{10, 2, 10};
    CHECK(SideOf(front, top, at, Vec{20, 2, 11}) == Side::Right);
    CHECK(SideOf(front, top, at, Vec{0, 2, 11}) == Side::Left);
    CHECK(SideOf(front, top, at, Vec{10, 2, 30}) == Side::None);
    CHECK(SideOf(front, top, at, Vec{11, 2, 0}) == Side::Behind);
    CHECK(SideOf(front, top, at, Vec{10, 2, 10}) == Side::None);
}

TEST_CASE("captions: the side in the line, arrow or text") {
    CHECK(LineText("Enemy attack", Side::Left, true) == "\xE2\x97\x84 [Enemy attack]");
    CHECK(LineText("Enemy attack", Side::Right, true) == "[Enemy attack] \xE2\x96\xBA");
    CHECK(LineText("Enemy attack", Side::Left, false) == "< [Enemy attack]");
    CHECK(LineText("Enemy attack", Side::Right, false) == "[Enemy attack] >");
    CHECK(LineText("Roar", Side::Behind, true) == "[Roar, behind]");
    CHECK(LineText("Roar", Side::None, true) == "[Roar]");
}

TEST_CASE("captions: board refreshes repeats, keeps three lines by priority and fades") {
    Board b;
    CHECK(b.Add("Roar", Side::Left, Prio::Alert, 0));
    CHECK(b.Add("Roar", Side::Right, Prio::Alert, 1));  // the same caption again: one line, new side and time
    CHECK(b.n == 1);
    CHECK(b.lines[0].side == Side::Right);
    CHECK(b.lines[0].until == doctest::Approx(1 + Board::kHold));
    CHECK(b.Add("Low priority", Side::None, Prio::Movement, 1));
    CHECK(b.Add("Puzzle: right", Side::None, Prio::World, 1));
    REQUIRE(b.n == Board::kMax);
    // Full: an attack drops the lowest line (movement), newest at the bottom.
    CHECK(b.Add("Enemy attack", Side::Left, Prio::Attack, 1.2));
    REQUIRE(b.n == 3);
    CHECK(std::string(b.lines[0].text) == "Roar");
    CHECK(std::string(b.lines[1].text) == "Puzzle: right");
    CHECK(std::string(b.lines[2].text) == "Enemy attack");
    // A movement line doesn't push out higher ones.
    CHECK_FALSE(b.Add("Low priority", Side::None, Prio::Movement, 1.3));
    CHECK(b.n == 3);
    // Same priority: the oldest of the lowest goes.
    CHECK(b.Add("Level up", Side::None, Prio::World, 1.4));
    CHECK(std::string(b.lines[2].text) == "Level up");
    CHECK(std::string(b.lines[1].text) == "Enemy attack");
    // Refreshed in place, priority raised.
    CHECK(b.Add("Roar", Side::Behind, Prio::Attack, 1.5));
    CHECK(std::string(b.lines[0].text) == "Roar");
    CHECK(b.lines[0].prio == Prio::Attack);
    // Fade
    const auto& l = b.lines[2];
    CHECK(Board::Alpha(l, 1.4) == doctest::Approx(0.0f));
    CHECK(Board::Alpha(l, 1.6) == doctest::Approx(1.0f));
    CHECK(Board::Alpha(l, 1.4 + Board::kHold + Board::kFadeOut / 2) == doctest::Approx(0.5f));
    b.Expire(1.5 + Board::kHold + Board::kFadeOut + 0.01);
    CHECK(b.n == 0);
    // A line fading out comes back at once when refreshed.
    Board c;
    c.Add("Roar", Side::None, Prio::Alert, 0);
    double t = Board::kHold + Board::kFadeOut / 2;
    c.Add("Roar", Side::None, Prio::Alert, t);
    CHECK(Board::Alpha(c.lines[0], t) == doctest::Approx(1.0f));
    CHECK_FALSE(c.Add("", Side::None, Prio::Attack, 0));
}

TEST_CASE("captions: the subtitles' place, moved up only to clear the subtitles and the boss bar") {
    Anchor a;
    a.Size(2560, 1440);
    CHECK(a.bottom == doctest::Approx(1440 * Anchor::kDefaultBottom));
    double area = 200;
    // Something below the lines: nothing moves.
    CHECK_FALSE(a.Clear({800, 1300, 1760, 1400}, area));
    // The subtitle line is in their place: right above it, and back once no line is up.
    CHECK(a.Clear({800, 1228, 1760, 1282}, area));
    CHECK(a.bottom == doctest::Approx(1228 - 1440 * Anchor::kGap));
    a.Reset();
    CHECK(a.bottom == doctest::Approx(1440 * Anchor::kDefaultBottom));
    // A boss bar that reaches up into the lines' bottom: moved up just above it.
    CHECK(a.Clear({700, 1100, 1860, 1140}, area));
    CHECK(a.bottom == doctest::Approx(1100 - 1440 * Anchor::kGap));
    double placed = a.bottom;
    // The same bar again, something lower, something beside the column, something far above: no move.
    CHECK_FALSE(a.Clear({700, 1100, 1860, 1140}, area));
    CHECK_FALSE(a.Clear({800, 1250, 1700, 1300}, area));
    CHECK_FALSE(a.Clear({0, 1000, 500, 1200}, area));
    CHECK_FALSE(a.Clear({800, 100, 1700, 300}, area));
    CHECK(a.bottom == doctest::Approx(placed));
    // A tall subtitle block: up, but never above kHighest.
    CHECK(a.Clear({600, 200, 1900, 1120}, area));
    CHECK(a.bottom == doctest::Approx(1440 * Anchor::kHighest));
    // Same size: kept; a new size starts over.
    a.Size(2560, 1440);
    CHECK(a.bottom == doctest::Approx(1440 * Anchor::kHighest));
    a.Size(1920, 1080);
    CHECK(a.bottom == doctest::Approx(1080 * Anchor::kDefaultBottom));
    Anchor none;
    CHECK_FALSE(none.Clear({0, 0, 10, 10}, area));  // no screen yet
}

TEST_CASE("captions: lines stacked up from the anchor, newest at the bottom") {
    CHECK(LineTop(2, 3, 600, 30, 4) == doctest::Approx(570));
    CHECK(LineTop(1, 3, 600, 30, 4) == doctest::Approx(536));
    CHECK(LineTop(0, 3, 600, 30, 4) == doctest::Approx(502));
    CHECK(LineTop(0, 1, 600, 30, 4) == doctest::Approx(570));
}

TEST_CASE("captions: fight names are kept for the log when no caption came in two minutes of fighting") {
    FightNames f;
    CHECK(CombatSound("Construct_Melee_Atk_Chop_Whoosh"));
    CHECK_FALSE(CombatSound("Ambient_Wind_Loop"));
    f.Event("Ambient_Wind_Loop", false, 0);
    CHECK(f.n == 0);
    f.Event("Construct_Hulk_Atk_Ground_Impact", false, 1);
    f.Event("Prowler_Mouth_Foley", false, 2);
    f.Event("Prowler_Mouth_Foley", false, 3);
    CHECK(f.n == 2);
    double now = 3;
    bool fired = false;
    for (int i = 0; i < 200 && !fired; ++i) {
        now += 1;
        if (i % 4 == 0) f.Event("Construct_Melee_Atk_Chop_Whoosh", false, now);
        fired = f.Tick(1.0, now, true);
    }
    CHECK(fired);
    CHECK_FALSE(f.Tick(1.0, now + 1, true));
    FightNames g;
    g.Event(nullptr, true, 0);  // a combat caption came: nothing to report
    for (int i = 0; i < 300; ++i) CHECK_FALSE(g.Tick(1.0, i, true));
}
