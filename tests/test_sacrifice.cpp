#include <doctest/doctest.h>

#include <string>

#include "sacrificelogic.h"

using namespace sacrificelogic;

TEST_CASE("sacrifice: the panel note goes into the free right column") {
    NoteRow rows[6];
    for (int i = 0; i < 6; ++i) {
        rows[i].ok = true;
        rows[i].x = i < 3 ? 523 : 780;
        rows[i].y = 545 + 24 * (i % 3);
        rows[i].w = 240;
        rows[i].h = 23;
    }
    // three rows (the screenshot: Damage, Critical Damage, Special Ability): beside row 1, right column width
    for (int i = 0; i < 3; ++i) rows[i].visible = true;
    NoteSpot s = PlaceNote(rows, 1038, 6, 2, 545, 522);
    CHECK(s.beside);
    CHECK(s.x == 780);
    CHECK(s.y == 545);
    CHECK(s.w == 240);
    // five rows: under row 5 in the right column
    rows[3].visible = rows[4].visible = true;
    s = PlaceNote(rows, 1038, 6, 2, 545, 522);
    CHECK(s.beside);
    CHECK(s.y == doctest::Approx(545 + 24 + 23 + 2));
    // six rows: under all of them, both columns, inside the panel's right edge
    rows[5].visible = true;
    s = PlaceNote(rows, 1038, 6, 2, 545, 522);
    CHECK_FALSE(s.beside);
    CHECK(s.x == 523);
    CHECK(s.y == doctest::Approx(545 + 48 + 23 + 2));
    CHECK(s.w == doctest::Approx(1020 - 523));
    // the column is cut at the panel's right edge
    for (auto& r : rows) r.visible = false;
    rows[0].visible = true;
    rows[3].w = 400;
    s = PlaceNote(rows, 1038, 6, 2, 545, 522);
    CHECK(s.w == doctest::Approx(1032 - 780));
    // positions unreadable: the fallback spot under the rows
    NoteRow none[6];
    s = PlaceNote(none, 1038, 6, 2, 545, 522);
    CHECK_FALSE(s.beside);
    CHECK(s.x == 522);
    CHECK(s.y == 547);
}

TEST_CASE("sacrifice: ability names and script abilities") {
    CHECK(AbilityName("$Item.Attributes.Legendary.LichLightning") == "LichLightning");
    CHECK(AbilityName("MidasTouch") == "MidasTouch");
    CHECK(AbilityName(nullptr).empty());
    // Data abilities have no script class.
    CHECK(ScriptSource("$Item.Attributes.Legendary.LichLightning", true) == nullptr);
    CHECK_FALSE(IsScriptAbility("$Item.Attributes.Legendary.BheithirsFire"));
    // Midas Touch: the source whose weapon type matches the possessed weapon's slot.
    CHECK(std::string(ScriptSource("$Item.Attributes.Legendary.MidasTouch", true)) == "weapons/weapon_scythe_goldbringer");
    CHECK(std::string(ScriptSource("$Item.Attributes.Legendary.MidasTouch", false)) == "weapons/weapon_polearm_belial");
    // Single-source abilities ignore the slot.
    CHECK(std::string(ScriptSource("$Item.Attributes.Legendary.Execution", false)) ==
          "weapons/weapon_claws_executioners_hooks");
    CHECK(std::string(ScriptSource("$Item.Attributes.Legendary.GazeOfSaron", true)) ==
          ScriptSource("$Item.Attributes.Legendary.MightOfSaron", true));
    CHECK(std::string(ScriptSource("$Item.Attributes.Legendary.Hoardseeker", true)) == "items/talisman_hoardseeker");
    CHECK(ScriptSource("$Item.Attributes.Legendary.Unknown", true) == nullptr);
}

TEST_CASE("sacrifice: every known special ability can carry over") {
    // The 25 abilities in the game data (docs/development.md, "Special abilities: what the data says"): data ones carry their effect, the
    // rest have a script class.
    const char* data[] = {"BheithirsFire", "Demonfire", "Lifebane", "Absolution", "Arcing",
                          "StaticShock",   "LichLightning", "Shielding", "Defile", "Bloodlust"};
    const char* script[] = {"MidasTouch", "Execution", "Fate", "MightOfSaron", "GazeOfSaron",
                            "Gnomad",     "Mortis",    "Skeletal", "SearingVenom", "DarkTalons",
                            "BlackenedHeart", "Grim",  "Demonheart", "Hoardseeker", "Blademaster"};
    for (const char* n : data) {
        std::string key = std::string("$Item.Attributes.Legendary.") + n;
        CAPTURE(key);
        CHECK(Transferable(key.c_str(), true, true));
        CHECK_FALSE(IsScriptAbility(key.c_str()));
    }
    for (const char* n : script) {
        std::string key = std::string("$Item.Attributes.Legendary.") + n;
        CAPTURE(key);
        CHECK(IsScriptAbility(key.c_str()));
        CHECK(Transferable(key.c_str(), false, true));  // label-only modifier, carried by the script
    }
    CHECK_FALSE(Transferable("$Item.Attributes.Legendary.MidasTouch", true, false));  // scripted modifier class
    CHECK_FALSE(Transferable("$Item.Attributes.Legendary.Unknown", false, true));     // nothing to copy or run
    CHECK(Transferable("$Item.Attributes.Legendary.Unknown", true, true));
}

TEST_CASE("sacrifice: roll") {
    CHECK(RollWins(0, 10));
    CHECK(RollWins(9, 10));
    CHECK_FALSE(RollWins(10, 10));
    CHECK_FALSE(RollWins(-1, 10));
    CHECK(RollWins(99, 100));
    CHECK(RollWins(0, 0));  // clamped to 1 %
    CHECK_FALSE(RollWins(1, 0));
    CHECK(ClampChance(500) == 100);
    // Exactly `chance` of the 100 possible rolls win.
    for (int chance : {1, 10, 25, 100}) {
        int wins = 0;
        for (int r = 0; r < 100; ++r) wins += RollWins(r, chance);
        CHECK(wins == chance);
    }
}

TEST_CASE("sacrifice: verdicts in order of precedence") {
    CHECK(Decide(false, false, 0, 10, 0) == Verdict::kNotTransferable);
    CHECK(Decide(true, true, 4, 10, 0) == Verdict::kAlreadyHas);
    CHECK(Decide(true, false, 4, 100, 0) == Verdict::kFull);
    CHECK(Decide(true, false, 5, 100, 0) == Verdict::kFull);
    CHECK(Decide(true, false, 3, 10, 9) == Verdict::kCarriedOver);
    CHECK(Decide(true, false, 3, 10, 10) == Verdict::kLost);
    CHECK(Decide(true, false, 0, 100, 99) == Verdict::kCarriedOver);
}

TEST_CASE("sacrifice: panel note") {
    CHECK(NoteText(false, true, false, 0, "", 10).empty());
    CHECK(NoteText(true, true, false, 1, "Lich Lightning", 10) == "10% chance that Lich Lightning carries over");
    CHECK(NoteText(true, true, false, 4, "Lich Lightning", 10) ==
          "Lich Lightning can't carry over: the weapon already has 4 attributes");
    CHECK(NoteText(true, true, false, 6, "Lich Lightning", 10) ==
          "Lich Lightning can't carry over: the weapon already has 4 attributes");  // 4 or more rows
    CHECK(NoteText(true, true, false, 3, "Lich Lightning", 10) == "10% chance that Lich Lightning carries over");
    CHECK(NoteText(true, true, true, 4, "Lich Lightning", 10) == "Your possessed weapon already has Lich Lightning");
    CHECK(NoteText(true, false, false, 0, "Something", 10) == "Something can't carry over");
    CHECK(NoteText(true, true, false, 0, "Midas Touch", 10) == "10% chance that Midas Touch carries over");
}

TEST_CASE("sacrifice: question before a legendary") {
    // Only legendaries (a special ability) that aren't possessed: the game asks itself for possessed weapons.
    CHECK(WarnBeforeSacrifice(true, false, true));
    CHECK_FALSE(WarnBeforeSacrifice(true, true, true));    // possessed: the game's own question
    CHECK_FALSE(WarnBeforeSacrifice(true, true, false));
    CHECK_FALSE(WarnBeforeSacrifice(true, false, false));  // plain item: no question, as in the game
    CHECK_FALSE(WarnBeforeSacrifice(false, false, true));  // switched off (F2)

    const std::string head = "This is a legendary item: sacrificing it destroys it. ";
    CHECK(WarnText(true, false, 1, "Lich Lightning", 10) ==
          head + "Its special ability, Lich Lightning, has a 10% chance to carry over. Sacrifice it?");
    CHECK(WarnText(true, false, 0, "Midas Touch", 250) ==
          head + "Its special ability, Midas Touch, has a 100% chance to carry over. Sacrifice it?");
    CHECK(WarnText(true, true, 2, "Lich Lightning", 10) ==
          head + "Your possessed weapon already has Lich Lightning, so it won't carry over. Sacrifice it?");
    CHECK(WarnText(true, false, 4, "Lich Lightning", 10) ==
          head + "Lich Lightning can't carry over: your possessed weapon already has 4 attributes. Sacrifice it?");
    CHECK(WarnText(false, false, 0, "Something", 10) ==
          head + "Something can't carry over. Sacrifice it?");
    // Already having it wins over being full, as in the panel note.
    CHECK(WarnText(true, true, 4, "Arcing", 10).find("already has Arcing") != std::string::npos);

    CHECK(HtmlEscape("Bheithir's Fire") == "Bheithir's Fire");
    CHECK(HtmlEscape("a < b & c > d") == "a &lt; b &amp; c &gt; d");
}

TEST_CASE("sacrifice: what a carried-over ability's firing looks like") {
    FireSpec d = FireSpecFor("$Item.Attributes.Legendary.Defile");
    REQUIRE(d.name != nullptr);
    CHECK(d.trigger == Trigger::Crit);
    CHECK(d.chancePct == 50);
    CHECK(EffectMatches(d, "items/enhancement_elemental_defile"));
    CHECK_FALSE(EffectMatches(d, "items/enhancement_elemental_shock"));
    CHECK_FALSE(EffectMatches(d, nullptr));
    FireSpec m = FireSpecFor("MidasTouch");  // script ability, nothing to watch but its handlers
    REQUIRE(m.name != nullptr);
    CHECK(m.trigger == Trigger::Script);
    CHECK(m.effect == nullptr);
    CHECK_FALSE(EffectMatches(m, "items/enhancement_elemental_defile"));
    FireSpec e = FireSpecFor("Execution");  // script ability that also applies a buff
    CHECK(e.trigger == Trigger::Script);
    CHECK(EffectMatches(e, "items/enhancement_executioner_buff"));
    CHECK(FireSpecFor("Bloodlust").name == nullptr);  // data ability with nothing to watch
    for (auto& f : kFireSpecs) CHECK(f.effect != nullptr);
}

TEST_CASE("sacrifice: expected to fire but never did") {
    CHECK_FALSE(LooksBroken(19, 0, 50));  // 9.5 expected
    CHECK(LooksBroken(20, 0, 50));        // 10 expected
    CHECK(LooksBroken(30, 0, 50));
    CHECK_FALSE(LooksBroken(30, 1, 50));  // fired once: working
    CHECK_FALSE(LooksBroken(99, 0, 10));
    CHECK(LooksBroken(100, 0, 10));
    CHECK(LooksBroken(10, 0, 100));
    CHECK_FALSE(LooksBroken(0, 0, 100));
    CHECK_FALSE(LooksBroken(50, 0, 0));
    CHECK(BrokenText("Defile", Trigger::Crit, 30) == "Defile: 0 fires in 30 crits - not working?");
    CHECK(BrokenText("Midas Touch", Trigger::Hit, 40) == "Midas Touch: 0 fires in 40 hits - not working?");
    CHECK(DataRateText("Defile", Trigger::Crit, 12, 6, 50) ==
          "Defile: trigger (critical hit) met 12 times in the last minute, fired 6 times (50% chance: about 6 expected)");
    CHECK(DataRateText("Lifebane", Trigger::Hit, 1, 1, 100) ==
          "Lifebane: trigger (hit) met 1 time in the last minute, fired 1 time (100% chance: about 1 expected)");
    CHECK(DataRateText("X", Trigger::Hit, 5, 0, 0) == "X: trigger (hit) met 5 times in the last minute, fired 0 times");
}

TEST_CASE("sacrifice: a script ability's trigger") {
    ScriptTrigger f = ScriptTriggerFor("$Item.Attributes.Legendary.Fate");
    REQUIRE(f.name != nullptr);
    CHECK(f.event == ScriptEvent::Hit);
    CHECK(std::string(ScriptHandler(f.event)) == "onHitVictim");
    CHECK(ScriptTriggerFor("Hoardseeker").event == ScriptEvent::Kill);
    CHECK(std::string(ScriptHandler(ScriptEvent::Kill)) == "onKilled");
    CHECK(ScriptTriggerFor("Demonheart").event == ScriptEvent::Equip);
    CHECK(ScriptHandler(ScriptEvent::Equip) == nullptr);
    CHECK(ScriptTriggerFor("Defile").name == nullptr);
    CHECK(std::string(EquipBuff("weapons/weapon_scythe_guillotine")) == "items/enhancement_guillotine_buff");
    CHECK(EquipBuff("weapons/weapon_claws_executioners_hooks") == nullptr);  // per-hit buff, cleared by its script
    CHECK(EquipBuff(nullptr) == nullptr);
    for (auto& a : kScriptAbilities) CHECK(ScriptTriggerFor(a.name).name != nullptr);  // every script ability
    CHECK(ScriptRateText("Fate", ScriptEvent::Hit, 22, 22, 18, true, "a hit") ==
          "Fate: its script got 22 of 22 hits in the last minute; trigger (a hit) met on 18 of them");
    CHECK(ScriptRateText("Fate", ScriptEvent::Hit, 3, 3, 0, false, "a hit") ==
          "Fate: its script got 3 of 3 hits in the last minute; trigger (a hit) can't be checked");
    CHECK(ScriptMissText("Fate", ScriptEvent::Hit, 18) == "Fate: its script got 0 of 18 hits - not running?");
    CHECK(ScriptMissText("Hoardseeker", ScriptEvent::Kill, 10) ==
          "Hoardseeker: its script got 0 of 10 kills - not running?");
}

TEST_CASE("sacrifice: the note beside the candidate's name") {
    // Inventory movie: right column at 779, panel bound 1038 less the 41 frame inset, header 511 to the first row 545.
    HeaderArea a = HeaderSpot(700, 779, 1038, 41, 511, 545, 12);  // short name: from the right column
    CHECK(a.ok);
    CHECK(a.x == 779);
    CHECK(a.w == 1038 - 41 - 779);
    CHECK(a.h == 34);
    a = HeaderSpot(800, 779, 1038, 41, 511, 545, 12);  // long name: after it
    CHECK(a.x == 812);
    CHECK(a.ok);
    CHECK_FALSE(HeaderSpot(920, 779, 1038, 41, 511, 545, 12).ok);  // no room left beside the name
    CHECK_FALSE(HeaderSpot(700, 779, 1038, 41, 540, 545, 12).ok);  // no height
}

TEST_CASE("sacrifice: special abilities after the stats") {
    auto isAb = [](char c) { return c == 'A'; };
    char a[] = {'A', 'd', 'c'};  // carried-over ability, then stats a level-up appended
    CHECK(AbilitiesLast(a, 3, isAb) == 1);
    CHECK(std::string(a, 3) == "dcA");
    CHECK(AbilitiesLast(a, 3, isAb) == 0);  // in order: nothing changes
    CHECK(std::string(a, 3) == "dcA");
    char b[] = {'x', 'A', 'y', 'B', 'z'};
    auto isAb2 = [](char c) { return c == 'A' || c == 'B'; };
    CHECK(AbilitiesLast(b, 5, isAb2) == 2);
    CHECK(std::string(b, 5) == "xyzAB");  // both groups keep their order
    char c[] = {'x', 'y'};
    CHECK(AbilitiesLast(c, 2, isAb) == 0);  // no ability
    char d[] = {'A'};
    CHECK(AbilitiesLast(d, 1, isAb) == 0);
    CHECK(AbilitiesLast<char>(nullptr, 3, isAb) == 0);
}

TEST_CASE("sacrifice: level-up preview leaves out entries without an attribute") {
    // {id, now, id, next}: Damage 201 > 208, the special ability's label attribute (id -2), Crit 5 > 6.
    int e[] = {7, 201, 7, 208, -2, -1, -2, -1, 12, 5, 12, 6};
    CHECK(DropInvalidPassives(e, 3) == 2);
    CHECK(e[0] == 7);
    CHECK(e[3] == 208);
    CHECK(e[4] == 12);
    CHECK(e[7] == 6);
    int f[] = {-1, 0, -1, 0};
    CHECK(DropInvalidPassives(f, 1) == 0);
    int g[] = {3, 1, 3, 2};
    CHECK(DropInvalidPassives(g, 1) == 1);
    CHECK(DropInvalidPassives(nullptr, 0) == 0);
}

TEST_CASE("sacrifice: possessed weapon level count survives drop and pickup") {
    // Item level 15: levels 15..20, cap 20. onPickup sets level 15, cap 20 again.
    CHECK(GainedLevels(15, 20) == 0);
    CHECK(GainedLevels(18, 20) == 3);
    CHECK(GainedLevels(20, 20) == 5);
    CHECK(GainedLevels(1, 10) == 0);   // component defaults (never set from an item level)
    CHECK(GainedLevels(25, 20) == 5);  // clamped
    CHECK(PickupLevel(20, 20, 15, 20) == 20);  // maxed stays maxed
    CHECK(PickupLevel(17, 20, 15, 20) == 17);  // partly levelled keeps its levels
    CHECK(PickupLevel(15, 20, 15, 20) == 15);  // fresh weapon: the game's value
    CHECK(PickupLevel(1, 10, 15, 20) == 15);   // fresh loot with default component values
    // A level change of the item on pickup (scaling items): the gained levels move with the new range.
    CHECK(PickupLevel(12, 15, 20, 25) == 22);
    CHECK(PickupLevel(15, 15, 20, 25) == 25);
    // Never past the new cap, never below what the game set.
    CHECK(PickupLevel(20, 20, 18, 20) == 20);
    CHECK(PickupLevel(15, 20, 18, 23) == 18);
}

TEST_CASE("sacrifice: the question for possessed armor") {
    CHECK(ArmorQuestion("You are about to sacrifice a Possessed Weapon. Are you sure?") ==
          "You are about to sacrifice a Possessed Armor piece. Are you sure?");
    CHECK(ArmorQuestion("Eine andere Sprache").empty());
}
