#include <doctest/doctest.h>

#include <cstring>
#include <string>
#include <vector>

#include "itemhelplogic.h"

using namespace itemhelplogic;

TEST_CASE("itemhelp: the generated list knows the scaling items") {
    const auto* fang = FindScalingClass("weapons/weapon_scythe_chaos_fang");
    REQUIRE(fang != nullptr);
    CHECK_FALSE(fang->onLevelUp);  // its script sets the level in onAttach only
    const auto* hands = FindScalingClass("armor/armor_hands_abyssal_a01");
    REQUIRE(hands != nullptr);
    CHECK(hands->onLevelUp);  // armor_abyssal_base also has onLevelUp
    CHECK(FindScalingClass("WEAPONS/Weapon_Buckler_Mortis") != nullptr);  // case does not matter
    CHECK(FindScalingClass("weapons/weapon_dlc_hammer_q01") == nullptr);  // SetToDeathsLevelOnPickup: levelled once
    CHECK(FindScalingClass("weapons/weapon_scythe_bheithir_talons") == nullptr);  // fixed template level
    CHECK(FindScalingClass("weapons/weapon_scythe_chaos_fang_x") == nullptr);     // whole name only
    CHECK(FindScalingClass("weapons/weapon_scythe_chaos") == nullptr);
    CHECK(FindScalingClass("") == nullptr);
    CHECK(FindScalingClass(nullptr) == nullptr);
}

TEST_CASE("itemhelp: the generated list has item classes only, each once") {
    std::vector<std::string> seen;
    for (const auto& c : fixes::scalingitems::kScalingClasses) {
        std::string n = c.name;
        CHECK((n.rfind("weapons/", 0) == 0 || n.rfind("armor/", 0) == 0 || n.rfind("items/", 0) == 0));
        for (const auto& s : seen) CHECK(s != n);
        seen.push_back(n);
    }
    CHECK(seen.size() >= 12);
}

TEST_CASE("itemhelp: scaling line and help paragraphs") {
    std::string load = ScalingText(false), up = ScalingText(true);
    CHECK(load == "Scales with Death's level (updated on every load).");
    CHECK(up == "Scales with Death's level (also at every level up).");
    CHECK(JoinHelp("", "") == "");
    CHECK(JoinHelp("Execution: x", "") == "Execution: x");
    CHECK(JoinHelp("", load) == load);
    CHECK(JoinHelp("Execution: x", load) == "Execution: x\n" + load);
    // The html paragraphs show the same words.
    CHECK(StripTags(ScalingParagraph(false)) == load);
    CHECK(ScalingParagraph(true).find(std::string("<font color=\"") + kLabel + "\">Scales with Death's level</font>") == 0);
}

TEST_CASE("itemhelp: colouring keeps the text and marks the core words") {
    std::string html = Colorize("Adds Fire damage. 10% chance per hit, and every critical hit, to burn for 5s (+3%).");
    CHECK(StripTags(html) == "Adds Fire damage. 10% chance per hit, and every critical hit, to burn for 5s (+3%).");
    CHECK(html.find("<font color=\"#FF9A4D\">Fire damage</font>") != std::string::npos);
    CHECK(html.find(std::string("<font color=\"") + kNumber + "\">10%</font>") != std::string::npos);
    CHECK(html.find(std::string("<font color=\"") + kNumber + "\">5s</font>") != std::string::npos);
    CHECK(html.find(std::string("<font color=\"") + kNumber + "\">+3%</font>") != std::string::npos);
    CHECK(html.find(std::string("<font color=\"") + kTerm + "\">critical hit</font>") != std::string::npos);
    // Ranges, and words that only contain a term or a number stay plain.
    CHECK(Colorize("10-20%").find(">10-20%<") != std::string::npos);
    CHECK(Colorize("skill") == "skill");
    CHECK(Colorize("Icebound") == "Icebound");
    CHECK(Colorize("Level27") == "Level27");
    // html special characters are escaped.
    CHECK(Colorize("a < b & c") == "a &lt; b &amp; c");
    CHECK(StripTags(Colorize("a < b & c")) == "a < b & c");
    // The ability name is gold.
    CHECK(AbilityParagraph("Midas Touch", "x").rfind(std::string("<font color=\"") + kGold + "\">Midas Touch</font>: ", 0) == 0);
}

TEST_CASE("itemhelp: wrapped line count") {
    CHECK(WrappedLines("", 10) == 1);
    CHECK(WrappedLines("aaaa bbbb", 10) == 1);
    CHECK(WrappedLines("aaaa bbbbbb", 10) == 2);
    CHECK(WrappedLines("aaaa\nbbbb", 10) == 2);
    CHECK(WrappedLines("aaaaaaaaaaaaaaaaaaaaa", 10) == 3);  // a long word breaks
}

// "BheithirsFire" -> "Bheithirs Fire": the name as shown, close enough in length to the game's translation.
static std::string Spaced(const char* key) {
    std::string out;
    for (const char* p = key; *p; ++p) {
        if (p != key && *p >= 'A' && *p <= 'Z') out += ' ';
        out += *p;
    }
    return out;
}

TEST_CASE("itemhelp: every explanation fits the inventory panel without being cut") {
    // The free right column (4 or fewer rows; measured 232.6 x 120.6 px at the 14 px row font): at a conservative
    // 7 px per character, 33 characters a line and 6 lines, with the scaling line too (an item can have both).
    // (With 5+ rows the text spans both columns and the panel extends below it; More Info scrolls.)
    for (const auto& a : kAbilities) {
        std::string ability = StripTags(AbilityParagraph(Spaced(a.name), a.text));
        CAPTURE(ability);
        CHECK(WrappedLines(ability, kPanelCharsPerLine) <= kPanelLines - 2);
        std::string both = JoinHelp(ability, ScalingText(false));
        CHECK(WrappedLines(both, kPanelCharsPerLine) <= kPanelLines);
        std::string both2 = JoinHelp(ability, ScalingText(true));
        CHECK(WrappedLines(both2, kPanelCharsPerLine) <= kPanelLines);
    }
}

TEST_CASE("itemhelp: every special ability key has an explanation") {
    const char* keys[] = {"Absolution", "Arcing", "BheithirsFire", "BlackenedHeart", "Blademaster", "Bloodlust",
                          "DarkTalons", "Defile", "Demonfire", "Demonheart", "Execution", "Fate", "GazeOfSaron",
                          "Gnomad", "Grim", "Hoardseeker", "LichLightning", "Lifebane", "MidasTouch", "MightOfSaron",
                          "Mortis", "SearingVenom", "Shielding", "Skeletal", "StaticShock"};
    for (const char* k : keys) {
        std::string key = std::string("$Item.Attributes.Legendary.") + k;
        CAPTURE(key);
        CHECK(FindAbility(key.c_str()) != nullptr);
    }
    CHECK(FindAbility("Bheithir's Fire") != nullptr);
    CHECK(FindAbility("$Item.Attributes.Legendary.Nothing") == nullptr);
}

TEST_CASE("itemhelp: help appended to a description") {
    CHECK(AppendHelp("A blade.", "") == "A blade.");
    CHECK(AppendHelp("A blade.  \n", "Help") == "A blade.\n\nHelp");
    CHECK(AppendHelp("", "Help") == "Help");
    CHECK(AppendHelp("\n\n", "Help") == "Help");
}

TEST_CASE("itemhelp: run-time panel picks the clip with the item's rows") {
    auto row = [](const char* path, bool m) {
        RowClip r;
        r.path = path;
        r.parent = ParentPath(path);
        r.matches = m;
        return r;
    };
    CHECK(ParentPath("_root.a.b") == "_root.a");
    CHECK(ParentPath("_root") == "");
    // Category headers elsewhere (more SubHeaders, none matching) lose to the panel.
    std::vector<RowClip> rows = {row("_root.m_Cat.h1", false), row("_root.m_Cat.h2", false), row("_root.m_Cat.h3", false),
                                 row("_root.m_Page.m_Info.m_Stat1", true), row("_root.m_Page.m_Info.m_Stat2", false)};
    CHECK(PickRowParent(rows) == "_root.m_Page.m_Info");
    // More matches win; on a tie the clip with more rows.
    rows.push_back(row("_root.m_Popup.s1", true));
    rows.push_back(row("_root.m_Popup.s2", true));
    CHECK(PickRowParent(rows) == "_root.m_Popup");
    rows.push_back(row("_root.m_Page.m_Info.m_Stat3", true));
    rows.push_back(row("_root.m_Page.m_Info.m_Stat4", false));
    CHECK(PickRowParent(rows) == "_root.m_Page.m_Info");
    // Nothing matches: no panel.
    CHECK(PickRowParent({row("_root.x.a", false), row("_root.x.b", false)}) == "");
    CHECK(PickRowParent({}) == "");
    CHECK(LabelMatches("$Item.Attributes.SpecialAbility", {"$Item.Attributes.Damage", "$Item.Attributes.SpecialAbility"}));
    CHECK_FALSE(LabelMatches("", {""}));
    CHECK_FALSE(LabelMatches("Damage", {"Defense"}));
}

TEST_CASE("itemhelp: run-time panel area under the shown rows") {
    // Two columns of rows (x 0 and 240, 22 px apart); rows 1-2 shown, 3-4 hidden.
    std::vector<Box> rows = {{0, 100, 200, 20, true}, {0, 122, 200, 20, true}, {240, 100, 200, 20, false},
                             {240, 122, 200, 20, false}};
    Box a = AreaBelowRows(rows, 300, 4, 6);
    CHECK(a.x == doctest::Approx(0));
    CHECK(a.y == doctest::Approx(146));  // 122 + 20 + 4
    CHECK(a.w == doctest::Approx(440));  // both columns
    CHECK(a.h == doctest::Approx(148));  // 300 - 6 - 146
    // Unknown bottom (or above the rows): no height limit.
    CHECK(AreaBelowRows(rows, 0, 4, 6).h == 0);
    CHECK(AreaBelowRows(rows, 140, 4, 6).h == 0);
    // Nothing shown: no area.
    rows[0].visible = rows[1].visible = false;
    CHECK(AreaBelowRows(rows, 300, 4, 6).w == 0);
    CHECK(AreaBelowRows({}, 300, 4, 6).w == 0);
}

TEST_CASE("itemhelp: overlap of boxes") {
    CHECK(Overlap({0, 0, 10, 10, true}, {5, 5, 10, 10, true}));
    CHECK_FALSE(Overlap({0, 0, 10, 10, true}, {10, 0, 10, 10, true}));  // touching edges only
    CHECK_FALSE(Overlap({0, 0, 0, 10, true}, {0, 0, 10, 10, true}));    // no size
}
