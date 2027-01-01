#include <doctest/doctest.h>

#include <set>
#include <string>

#include "bosslogic.h"

using namespace bosslogic;

namespace {
const devplaces::Boss& B(const char* key) {
    int i = Find(key);
    REQUIRE(i >= 0);
    return devplaces::kBosses[i];
}
bool HasFlag(const char* key, const char* flag, const char* value) {
    int bi = Find(key);
    for (int fi : Flags(bi)) {
        auto& f = devplaces::kBossFlags[fi];
        if (std::string(f.flag) == flag) return std::string(f.value) == value;
    }
    return false;
}
}  // namespace

TEST_CASE("Bosses: the table is consistent") {
    std::set<std::string> keys;
    for (auto& b : devplaces::kBosses) {
        CAPTURE(b.key);
        CHECK(keys.insert(b.key).second);  // keys are unique
        CHECK(b.world >= 0);
        CHECK(b.world < static_cast<int>(std::size(devplaces::kWorlds)));
        REQUIRE(b.region >= 0);
        REQUIRE(b.region < static_cast<int>(std::size(devplaces::kRegions)));
        CHECK(devplaces::kRegions[b.region].world == b.world);  // travel stays in the boss's world
        std::string kind = b.kind;
        CHECK((kind == "trigger" || kind == "event" || kind == "load" || kind == "call"));
        if (kind == "trigger" || kind == "event") CHECK(b.object[0] != 0);
        if (kind == "event") CHECK(b.event[0] != 0);
        if (kind == "call") CHECK(b.callScript[0] != 0);
        CHECK((b.callScript[0] != 0) == (b.callName[0] != 0));
        CHECK(std::string(b.cls).find('/') != std::string::npos);
    }
    for (auto& f : devplaces::kBossFlags) {
        CHECK(f.boss >= 0);
        CHECK(f.boss < static_cast<int>(std::size(devplaces::kBosses)));
        CHECK(f.flag[0] != 0);
        CHECK((std::string(f.value) == "True" || std::string(f.value) == "False" || std::string(f.value) == "true"));
    }
    for (auto& o : devplaces::kBossObjectives) {
        CHECK(o.boss >= 0);
        CHECK(o.boss < static_cast<int>(std::size(devplaces::kBosses)));
    }
}

TEST_CASE("Bosses: War starts from the throne room's trigger, with the level script's call as the fallback") {
    auto& b = B("war");
    CHECK(std::string(b.kind) == "trigger");
    CHECK(std::string(b.object) == "Z0_CF_Rm09_triggerregion");
    CHECK(std::string(devplaces::kRegions[b.region].name) == "Z0_CF_Rm09");
    CHECK(std::string(b.callScript) == "Z0_CF_RM09_Combat_VSM");
    CHECK(std::string(b.callName) == "Cutscene03 Done");
    CHECK(std::string(b.cls) == "crow_father/crow_father_boss");  // he sends War out
    CHECK(std::string(b.spawn) == "spawnpoint");
    const double d = wherelogic::Dist(b.spot, b.at);  // waits outside the trigger, close to it
    CHECK(d > 413);
    CHECK(d < 2500);
    CHECK(HasFlag("war", "Crowfather_Fight_Started", "True"));  // straight to the fight, without the scene before it
}

TEST_CASE("Bosses: the rooms of a finished dungeon are loaded in the version with the boss") {
    CHECK(HasFlag("hulk", "Z1_MD3_CombatRTNActive", "False"));
    CHECK(HasFlag("ghorn", "SD1_LavaRaised", "True"));
    CHECK(HasFlag("ghorn", "Z1_SD2_CombatRTNActive", "False"));
    CHECK(HasFlag("foundry", "Z1_LD_BossConstructed", "True"));
    CHECK(HasFlag("foundry", "Z1_LD_CombatRTNActive", "False"));
    CHECK(HasFlag("tormentor", "Z2_MD3_Door_CombatRTNActive", "False"));
}

TEST_CASE("Bosses: the Archon's own room") {
    auto& b = B("archon");
    CHECK(std::string(b.kind) == "load");  // his spawn point is asked there
    CHECK(std::string(devplaces::kRegions[b.region].name) == "Z3_AO_Boss");
    CHECK(std::string(b.cls) == "archon/archon");
    CHECK(SpawnWait(b) == 6.0);
    CHECK(SpawnWait(B("foundry")) == 12.0);
    CHECK(std::string(B("gnashor").kind) == "load");
    CHECK(SpawnWait(B("wickedk")) == 35.0);  // after the call the Crucible brings him itself, 25 s later
    CHECK(std::string(B("wickedk").callName) == "CR_FightKillingtonManual");
    // The scene must not count as played, and the arena must be unbeaten.
    CHECK(HasFlag("archon", "Z3_CS15B_Played", "False"));
    CHECK(HasFlag("archon", "The_Archon_Is_Defeated", "False"));
    CHECK(HasFlag("archon", "Z3_Archon_Defeated", "False"));
    // The trigger is armed once the Scribe is beaten: logged.
    bool scribe = false;
    for (int oi : Objectives(Find("archon"))) scribe |= std::string(devplaces::kBossObjectives[oi].objective) == "Z3MQ5_obj3_defeat_the_scribe";
    CHECK(scribe);
}

TEST_CASE("Bosses: kinds of start") {
    CHECK(std::string(B("gharn").kind) == "call");
    CHECK(std::string(B("gharn").callName) == "Z1_MD1_RM09_KoolAid");  // from the intro scene's script track
    CHECK(std::string(B("bheithir").kind) == "load");
    CHECK(HasFlag("bheithir", "Bheithir_Killed", "False"));
    CHECK(std::string(B("forge").kind) == "event");
    CHECK(std::string(B("forge").event) == "onInteractive");
    CHECK(std::string(B("crucible100").callName) == "FL_099_Complete");
    int crucible = Find("crucible015");
    CHECK(Flags(crucible).empty());  // the Crucible's progress is left alone
}

TEST_CASE("Bosses: lookup by key, key start or label") {
    CHECK(Find("ARCHON") == Find("archon"));
    CHECK(Find("arch") == Find("archon"));  // the only key starting with it
    CHECK(Find("wailing") == Find("wailinghost"));
    CHECK(Find("Abyssal Forge") == -1);     // two labels contain it
    bool amb = false;
    CHECK(Find("crucible", &amb) == -1);    // several keys start with it
    CHECK(amb);
    CHECK(Find("nosuchboss", &amb) == -1);
    CHECK_FALSE(amb);
    CHECK(Find("") == -1);
    CHECK(Find("Wicked K") == Find("wickedk"));  // label
}

TEST_CASE("Bosses: argument and list") {
    bool skip = false;
    CHECK(ParseArg("archon/skip", skip) == "archon");
    CHECK(skip);
    CHECK(ParseArg("archon", skip) == "archon");
    CHECK_FALSE(skip);
    CHECK(ParseArg("archon/SKIP", skip) == "archon");
    CHECK(skip);
    auto lines = ListLines();
    CHECK(lines.size() == std::size(devplaces::kBosses));
    CHECK(lines[Find("war")].find("war: War (the Crowfather, Z0_CF_Rm09) (Z0_CF_Rm09, trigger Z0_CF_Rm09_triggerregion") == 0);
    CHECK(wherelogic::DevChangesGame("boss", "archon"));
    CHECK_FALSE(wherelogic::DevChangesGame("boss", "list"));
}

TEST_CASE("Bosses: flags are written under the right world name") {
    auto& b = B("archon");
    devplaces::BossFlag f{Find("archon"), "Z3_World", "Z3_AO", "The_Archon_Is_Defeated", "False"};
    CHECK(FlagWorld(f, b, "z3_world") == "z3_world");  // in that world: its live name
    CHECK(FlagWorld(f, b, "Z3_World") == "Z3_World");
    CHECK(FlagWorld(f, b, "world") == "z3_world");     // elsewhere: the file name
    CHECK(FlagWorld(f, b, "") == "z3_world");
    devplaces::BossFlag g{Find("archon"), "Global", "Global", "X", "False"};
    CHECK(FlagWorld(g, b, "world") == "Global");
}

TEST_CASE("Bosses: when to call, finish or give up") {
    auto& trig = B("war");
    Progress p;
    p.hasCall = true;
    p.played = 5;
    CHECK(Next(trig, p) == Step::Wait);
    p.played = 12.5;
    CHECK(Next(trig, p) == Step::Call);  // the trigger did nothing: the level script's next step
    p.called = true;
    p.playedSinceCall = 10;
    CHECK(Next(trig, p) == Step::Wait);
    p.playedSinceCall = 46;
    CHECK(Next(trig, p) == Step::Fail);
    p.bossNew = true;
    CHECK(Next(trig, p) == Step::Done);  // a new boss wins over everything
    // No call to fall back on: give up after the start's wait.
    Progress q;
    q.played = 13;
    CHECK(Next(B("hulk"), q) == Step::Fail);
    // A region's load gets longer.
    q.played = 20;
    CHECK(Next(B("bheithir"), q) == Step::Wait);
    // Scenes and videos are not gameplay but count against the overall limit.
    Progress r;
    r.hasCall = true;
    r.total = kTimeout + 1;
    CHECK(Next(trig, r) == Step::Fail);
}
