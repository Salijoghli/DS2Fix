#include <doctest/doctest.h>

#include "sacrificelogic.h"

using namespace sacrificelogic;

TEST_CASE("sacrifice: ability names and script abilities") {
    CHECK(AbilityName("$Item.Attributes.Legendary.LichLightning") == "LichLightning");
    CHECK(AbilityName("MidasTouch") == "MidasTouch");
    CHECK(AbilityName(nullptr).empty());
    CHECK(ScriptDriven("$Item.Attributes.Legendary.MidasTouch"));
    CHECK(ScriptDriven("$Item.Attributes.Legendary.SearingVenom"));
    CHECK_FALSE(ScriptDriven("$Item.Attributes.Legendary.LichLightning"));
    CHECK_FALSE(ScriptDriven("$Item.Attributes.Legendary.BheithirsFire"));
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
    CHECK(Decide(false, true, false, 0, 10, 0) == Verdict::kOff);
    CHECK(Decide(true, false, false, 0, 10, 0) == Verdict::kNotTransferable);
    CHECK(Decide(true, true, true, 4, 10, 0) == Verdict::kAlreadyHas);
    CHECK(Decide(true, true, false, 4, 100, 0) == Verdict::kFull);
    CHECK(Decide(true, true, false, 5, 100, 0) == Verdict::kFull);
    CHECK(Decide(true, true, false, 3, 10, 9) == Verdict::kCarriedOver);
    CHECK(Decide(true, true, false, 3, 10, 10) == Verdict::kLost);
    CHECK(Decide(true, true, false, 0, 100, 99) == Verdict::kCarriedOver);
}

TEST_CASE("sacrifice: panel note") {
    CHECK(NoteText(false, true, true, false, 0, "Lich Lightning", 10).empty());
    CHECK(NoteText(true, false, true, false, 0, "", 10).empty());
    CHECK(NoteText(true, true, true, false, 1, "Lich Lightning", 10) == "10% chance that Lich Lightning carries over");
    CHECK(NoteText(true, true, true, false, 4, "Lich Lightning", 10) ==
          "Your possessed weapon has 4 special abilities and can't gain more");
    CHECK(NoteText(true, true, true, true, 4, "Lich Lightning", 10) == "Your possessed weapon already has Lich Lightning");
    CHECK(NoteText(true, true, false, false, 0, "Midas Touch", 10) ==
          "Midas Touch can't carry over (it belongs to this weapon)");
    CHECK(CarriedText("Arcing") == "Arcing carried over to your possessed weapon!");
}
