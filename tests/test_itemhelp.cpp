#include <doctest/doctest.h>

#include <cstring>
#include <string>
#include <vector>

#include "itemhelplogic.h"
#include "relicrewardlogic.h"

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
    CHECK(load == "Scales with Death's level.");
    CHECK(up == "Scales with Death's level.");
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

TEST_CASE("itemhelp: the right column ends inside the panel's frame") {
    // Row 5 (x 201.3, 232.6 wide): wrapped at 411, not at the cell's edge 433.9 (the frame, in-game screenshot).
    CHECK(ColumnWidth(201.3, 232.6, kInventoryTextRight) == doctest::Approx(209.7));
    CHECK(201.3 + ColumnWidth(201.3, 232.6, kInventoryTextRight) <= kInventoryTextRight);
    CHECK(ColumnWidth(201.3, 100, kInventoryTextRight) == doctest::Approx(100));  // a narrower cell stays
    CHECK(ColumnWidth(420, 232.6, kInventoryTextRight) == 0);                     // no room
    CHECK(kFrameTextInset == doctest::Approx(41));
    CHECK(kPanelCharsPerLine == 29);
}

static void InventoryRows(Box (&rows)[8], int shown) {
    for (int i = 0; i < 8; ++i)
        rows[i] = {i < 4 ? -34.7 : 201.3, 439.4 + 22 * (i % 4), 232.6, 21.9, i < shown};
}

TEST_CASE("itemhelp: inventory text areas stay inside the frame") {
    Box rows[8];
    // 3 rows: the right column from row 5's top, 209.7 x 102.6
    InventoryRows(rows, 3);
    auto a = InventoryAreas(rows, kInventoryTextRight, kInventoryTextBottom, 4);
    REQUIRE(a.size() == 2);
    CHECK(a[0].column);
    CHECK(a[0].box.x == doctest::Approx(201.3));
    CHECK(a[0].box.y == doctest::Approx(439.4));
    CHECK(a[0].box.w == doctest::Approx(209.7));
    CHECK(a[0].box.h == doctest::Approx(102.6));
    // 5 rows (the screenshot: 4 left + Arcane right): the right column under row 5 comes first (76.7 high); under all
    // rows only 10.7 is left above the frame, the fallback with the backing
    InventoryRows(rows, 5);
    a = InventoryAreas(rows, kInventoryTextRight, kInventoryTextBottom, 4);
    REQUIRE(a.size() == 2);
    CHECK(a[0].column);
    CHECK(a[0].box.y == doctest::Approx(439.4 + 21.9 + 4));
    CHECK(a[0].box.h == doctest::Approx(kInventoryTextBottom - (439.4 + 21.9 + 4)));
    CHECK_FALSE(a[1].column);
    CHECK(a[1].box.x == doctest::Approx(-34.7));
    CHECK(a[1].box.y == doctest::Approx(439.4 + 66 + 21.9 + 4));
    CHECK(a[1].box.x + a[1].box.w <= kInventoryTextRight);
    CHECK(a[1].box.y + a[1].box.h <= kInventoryTextBottom);
    // 8 rows: under them only
    InventoryRows(rows, 8);
    a = InventoryAreas(rows, kInventoryTextRight, kInventoryTextBottom, 4);
    REQUIRE(a.size() == 1);
    CHECK_FALSE(a[0].column);
    CHECK(a[0].box.h == doctest::Approx(kInventoryTextBottom - (439.4 + 66 + 21.9 + 4)));  // 10.7: the backing
    // every area ends inside the frame
    for (int n = 0; n <= 8; ++n) {
        InventoryRows(rows, n);
        for (const auto& t : InventoryAreas(rows, kInventoryTextRight, kInventoryTextBottom, 4)) {
            CHECK(t.box.x + t.box.w <= kInventoryTextRight + 1e-9);
            CHECK(t.box.y + t.box.h <= kInventoryTextBottom + 1e-9);
        }
    }
    CHECK(kFrameBottomInset == doctest::Approx(24));
}

static std::string Spaced(const char* key);  // below: "BheithirsFire" -> "Bheithirs Fire"

TEST_CASE("itemhelp: items with several special abilities explain each one") {
    // Fists of Elhazar: two "Special Ability" modifiers
    auto keys = UniqueAbilityKeys({"$Item.Attributes.Legendary.GazeOfSaron", "$Item.Attributes.Legendary.MightOfSaron"});
    REQUIRE(keys.size() == 2);
    std::vector<std::string> paras;
    const char* names[] = {"Elhazar's Glare", "Elhazar's Might"};
    for (size_t i = 0; i < keys.size(); ++i) {
        const Ability* a = FindAbility(keys[i].c_str());
        REQUIRE(a != nullptr);
        paras.push_back(AbilityParagraph(names[i], a->text));
    }
    std::string html = JoinHelp(JoinLines(paras), ScalingParagraph(false));
    std::vector<ColorSpan> spans;
    std::string plain = HtmlToSpans(html, spans);
    CHECK(plain.rfind("Elhazar's Glare: ", 0) == 0);
    CHECK(plain.find("\nElhazar's Might: ") != std::string::npos);
    CHECK(plain.find("\nScales with Death's level") != std::string::npos);
    int gold = 0;
    for (const auto& s : spans) gold += s.rgb == kGoldRgb;
    CHECK(gold == 2);  // each ability name in gold
    // repeats (the same key twice, or a possessed weapon carrying the ability it already has) count once
    CHECK(UniqueAbilityKeys({"$Item.Attributes.Legendary.Fate", "$Item.Attributes.Legendary.Fate", ""}).size() == 1);
    CHECK(UniqueAbilityKeys({"$Item.Attributes.Legendary.Fate", "Fate"}).size() == 1);
    // unknown keys stay (they are logged), in order
    auto k2 = UniqueAbilityKeys({"$Item.Attributes.Legendary.X", "$Item.Attributes.Legendary.Fate"});
    REQUIRE(k2.size() == 2);
    CHECK(k2[0] == "$Item.Attributes.Legendary.X");
    CHECK(JoinLines({"a", "", "b"}) == "a\nb");
    CHECK(JoinLines({}).empty());
}

TEST_CASE("itemhelp: two abilities fit the inventory's right column at 75 %") {
    // Fists of Elhazar's pair beside four rows: 102.6 px of column; stepped down to 75 % it holds 7 lines of 38
    // characters (conservative). Longer pairs go under the rows, with the panel's backing (InventoryAreas).
    std::string glare = std::string("Elhazar's Glare: ") + FindAbility("GazeOfSaron")->text;
    std::string might = std::string("Elhazar's Might: ") + FindAbility("MightOfSaron")->text;
    CHECK(WrappedLines(glare + "\n" + might, kPanelCharsPerLineSmall) <= kPanelLinesSmall);
    // any pair fits the column at 75 %, or takes at most 4 lines across the full width under the rows (445 px, 84
    // characters at 75 %), so the backing below the panel stays short
    for (const auto& a : kAbilities)
        for (const auto& b : kAbilities) {
            if (&a == &b) continue;
            std::string t = Spaced(a.name) + ": " + a.text + "\n" + Spaced(b.name) + ": " + b.text;
            CAPTURE(t);
            CHECK((WrappedLines(t, kPanelCharsPerLineSmall) <= kPanelLinesSmall || WrappedLines(t, 445 / 7 * 4 / 3) <= 4));
        }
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
    // The free right column (4 or fewer rows; 209.7 x 120.6 px at the 14 px row font, kept inside the frame): at a
    // conservative 7 px per character, 29 characters a line and 6 lines, with the one-line scaling line too (an item
    // can have both).
    // (With 5+ rows the text spans both columns and the panel extends below it; More Info scrolls.)
    for (const auto& a : kAbilities) {
        std::string ability = StripTags(AbilityParagraph(Spaced(a.name), a.text));
        CAPTURE(ability);
        CHECK(WrappedLines(ability, kPanelCharsPerLine) <= kPanelLines);  // full size
        std::string both = JoinHelp(ability, ScalingText(false));
        CHECK(WrappedLines(both, kPanelCharsPerLine) <= kPanelLinesSmall);  // after the 75 % step
        std::string both2 = JoinHelp(ability, ScalingText(true));
        CHECK(WrappedLines(both2, kPanelCharsPerLine) <= kPanelLinesSmall);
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

TEST_CASE("itemhelp: html -> plain text and colour spans for the panel fields") {
    std::vector<ColorSpan> spans;
    std::string html = AbilityParagraph("You Mad?", "Hits can freeze for 5s & more.");
    std::string plain = HtmlToSpans(html, spans);
    CHECK(plain == "You Mad?: Hits can freeze for 5s & more.");
    CHECK(plain == StripTags(html));
    REQUIRE(spans.size() == 3);
    CHECK(plain.substr(spans[0].begin, spans[0].end - spans[0].begin) == "You Mad?");
    CHECK(spans[0].rgb == kGoldRgb);
    CHECK(plain.substr(spans[1].begin, spans[1].end - spans[1].begin) == "freeze");
    CHECK(spans[1].rgb == 0x9EE6FF);
    CHECK(plain.substr(spans[2].begin, spans[2].end - spans[2].begin) == "5s");
    // nesting, single quotes, colourless font tags, an unclosed tag at the end
    plain = HtmlToSpans("a<font color='#FF0000'>b<font size='3'>c</font><font color=\"#00ff00\">d</font></font>e", spans);
    CHECK(plain == "abcde");
    REQUIRE(spans.size() == 2);
    CHECK((spans[0].begin == 1 && spans[0].end == 4 && spans[0].rgb == 0xFF0000));
    CHECK((spans[1].begin == 3 && spans[1].end == 4 && spans[1].rgb == 0x00FF00));
    plain = HtmlToSpans("<font color=\"#123456\">x", spans);
    CHECK(plain == "x");
    REQUIRE(spans.size() == 1);
    CHECK(spans[0].end == 1);
    CHECK(HtmlToSpans("<font color=\"#12\">x</font>", spans) == "x");
    CHECK(spans.empty());
    CHECK(HtmlToSpans("", spans).empty());
}

TEST_CASE("itemhelp: every help text is plain ASCII with whole spans") {
    for (const auto& a : kAbilities) {
        std::vector<ColorSpan> spans;
        std::string html = JoinHelp(AbilityParagraph(Spaced(a.name), a.text), ScalingParagraph(true));
        std::string plain = HtmlToSpans(html, spans);
        INFO(a.name);
        CHECK(TextIssue(plain) == "");
        for (char c : plain) CHECK(static_cast<unsigned char>(c) < 0x7F);
        for (const auto& s : spans) CHECK((s.begin < s.end && s.end <= plain.size()));
    }
}

TEST_CASE("itemhelp: text checks of the item text probe") {
    CHECK(TextIssue("Damage") == "");
    CHECK(TextIssue("") == "empty");
    CHECK(TextIssue(" \r\n") == "empty");
    CHECK(TextIssue("", true) == "");
    CHECK(TextIssue("Line one\rLine two\n") == "");
    CHECK(TextIssue("Caf\xC3\xA9 \xE2\x80\x94 \xE2\x80\x99s") == "");  // Latin-1 letter, em dash, curly quote
    CHECK(TextIssue("<font color=\"#FFFFFF\">x</font>") == "markup shown as text");
    CHECK(TextIssue("a &amp; b") == "markup shown as text");
    CHECK(TextIssue("\xE2\x80\xA2 bullet").find("U+2022") != std::string::npos);
    CHECK(TextIssue("thin\xE2\x80\x89space").find("U+2009") != std::string::npos);
    CHECK(TextIssue("\xE2\x96\xBC arrow").find("U+25BC") != std::string::npos);
    CHECK(TextIssue("bad \xEF\xBF\xBD").find("U+FFFD") != std::string::npos);
    CHECK(TextIssue("cut \xC3") == "invalid UTF-8");
    CHECK(TextIssue("bell\x07") == "control character 7");
}

TEST_CASE("itemhelp: rarity word and level marker after the item name") {
    CHECK(std::string(RarityWord(0)) == "Common");
    CHECK(std::string(RarityWord(4)) == "Legendary");
    CHECK(std::string(RarityWord(5)) == "Possessed");
    CHECK(RarityWord(-1) == nullptr);
    CHECK(RarityWord(6) == nullptr);
    CHECK(NameWithTags("Mace of Ruin", 4, false) == "Mace of Ruin (Legendary)");
    CHECK(NameWithTags("Mace of Ruin", 4, true) == "Mace of Ruin (Legendary, level too high)");
    CHECK(NameWithTags("Mace of Ruin", -1, true) == "Mace of Ruin (level too high)");
    CHECK(NameWithTags("Mace of Ruin", -1, false) == "Mace of Ruin");
    CHECK(NameWithTags("Mace of Ruin", 9, false) == "Mace of Ruin");  // unknown rarity: no word
    CHECK(NameWithTags("", 2, true) == "");
    // An entry built twice keeps one set of tags.
    std::string once = NameWithTags("Axe", 2, true);
    CHECK(NameWithTags(once, 2, true) == once);
}

TEST_CASE("itemhelp: rarity words only for weapons, armor and talismans") {
    for (const char* c : {"PrimaryWeapon", "SecondaryWeapon", "BodyArmor", "Boot", "Gauntlet", "Shoulder", "Talisman",
                          "primaryweapon"})
        CHECK(RarityContainer(c));
    for (const char* c : {"Gear", "GearPassive", "Consumables", "Quest", "MiscItem", "", "PrimaryWeapons", "ds2fix_look"})
        CHECK_FALSE(RarityContainer(c));
    CHECK_FALSE(RarityContainer(nullptr));
}

TEST_CASE("itemhelp: level too high only against a known level of Death's") {
    CHECK(LevelTooHigh(31, 30));
    CHECK_FALSE(LevelTooHigh(30, 30));
    CHECK_FALSE(LevelTooHigh(12, 30));
    CHECK_FALSE(LevelTooHigh(0, 30));   // no requirement
    CHECK_FALSE(LevelTooHigh(31, 0));   // Death's level unknown (no player)
    CHECK_FALSE(LevelTooHigh(31, -1));
}

TEST_CASE("itemhelp: rarity words in the game's RarityLevels order") {
    // RarityLevels of every weapon in scripts.obsp: Common, Enchanted, Rare, Elite, Legendary, Possessed PickupTitles;
    // tiers 1 (Enchanted) and 3 (Elite) are shown as "Uncommon" and "Epic".
    const char* const words[] = {"Common", "Uncommon", "Rare", "Epic", "Legendary", "Possessed"};
    for (int i = 0; i < 6; ++i) CHECK(std::string(RarityWord(i)) == words[i]);
}

TEST_CASE("itemhelp: tags after a renamed possessed weapon's name") {
    // A custom name (UserCustomName, up to 32 characters) gets the tags like any name; the stored name is not touched.
    std::string custom = "Grimfang";
    CHECK(NameWithTags(custom, 5, false) == "Grimfang (Possessed)");
    CHECK(NameWithTags(custom, 5, true) == "Grimfang (Possessed, level too high)");
    std::string longest(32, 'W');
    CHECK(NameWithTags(longest, 5, true) == longest + " (Possessed, level too high)");
    // A name that happens to end in a different tag set still gets its own.
    CHECK(NameWithTags("Axe (Rare)", 4, false) == "Axe (Rare) (Legendary)");
    // Level marker alone on an item without a rarity word (gear never gets the word: RarityContainer).
    CHECK(NameWithTags("Redemption", RarityContainer("Gear") ? 0 : -1, true) == "Redemption (level too high)");
    CHECK(NameWithTags("Redemption", RarityContainer("Gear") ? 0 : -1, false) == "Redemption");
}

TEST_CASE("itemhelp: a tagged name too wide for its field gets a smaller size") {
    CHECK(FitSize(24, 300, 375) == 24);                    // fits
    CHECK(FitSize(24, 375, 375) == 24);                    // exactly
    CHECK(FitSize(24, 450, 375) == doctest::Approx(20));   // 24 * 375 / 450 = 20
    CHECK(FitSize(24, 451, 375) == doctest::Approx(19));   // rounded down: never wider than the room
    CHECK(FitSize(24, 1000, 375) == doctest::Approx(15));  // at least 60 % (14.4 -> 15)
    CHECK(FitSize(24, 0, 375) == 24);                      // unmeasured: the game's size
    CHECK(FitSize(24, 450, 0) == 24);
    CHECK(FitSize(0, 450, 375) == 0);
}

TEST_CASE("itemhelp: possessed names in the possessed red") {
    CHECK(PossessedNameColour() == "0xff3f3f");                  // ItemEdgeRarityColors[5] (1.5, 0.25, 0.25), clamped
    CHECK(NameColour(1.0, 0.89, 0.63) == "0xffe2a0");            // the game's own possessed name colour
    CHECK(NameColour(0.93, 0.89, 0.49) == "0xede27c");           // legendary: unchanged
    CHECK(EntryNameColour(5, true) == "0xff3f3f");
    CHECK(EntryNameColour(5, false).empty());
    for (int r : {-1, 0, 1, 2, 3, 4, 6}) CHECK(EntryNameColour(r, true).empty());
}

TEST_CASE("itemhelp: a name that starts with its rarity word loses it in front") {
    CHECK(DropRarityPrefix("Possessed Double Scythes", 5) == "Double Scythes");
    CHECK(NameWithTags(DropRarityPrefix("Possessed Double Scythes", 5), 5, false) == "Double Scythes (Possessed)");
    CHECK(DropRarityPrefix("possessed axe", 5) == "axe");                 // any case
    CHECK(DropRarityPrefix("Legendary Blade", 4) == "Blade");             // every rarity
    CHECK(DropRarityPrefix("Epic Hammer", 3) == "Hammer");
    CHECK(DropRarityPrefix("Rare Cowl", 2) == "Cowl");
    CHECK(DropRarityPrefix("Common Boots", 0) == "Boots");
    CHECK(DropRarityPrefix("Uncommon Wraps", 1) == "Wraps");
    CHECK(DropRarityPrefix("Enchanted Wraps", 1) == "Enchanted Wraps");  // tier 1 is shown as "Uncommon"
    CHECK(DropRarityPrefix("Possessed Axe", 4) == "Possessed Axe");       // another rarity's word stays
    CHECK(DropRarityPrefix("Possessedaxe", 5) == "Possessedaxe");         // whole word only
    CHECK(DropRarityPrefix("Possessed", 5) == "Possessed");               // nothing would be left
    CHECK(DropRarityPrefix("Possessed ", 5) == "Possessed ");
    CHECK(DropRarityPrefix("Rusanov's Axe", 5) == "Rusanov's Axe");
    CHECK(DropRarityPrefix("Possessed Axe", -1) == "Possessed Axe");      // no rarity word shown: unchanged
    CHECK(DropRarityPrefix("Elite Guard Helm", 3) == "Elite Guard Helm"); // tier 3 is shown as "Epic"
    CHECK(DropRarityPrefix("Murderous Hammer", 3) == "Murderous Hammer");
    CHECK(DropRarityPrefix("Hache possédée", 5) == "Hache possédée");     // other languages: nothing dropped
}

TEST_CASE("relics: what Ostegoth gives, for the stack, for one relic and for the last of its kind") {
    using namespace relicreward;
    const Relic* scarce = Find("items/item_z2_sq3_ostegoth_relic_scarce");
    const Relic* rare = Find("items/Item_Z2_SQ3_Ostegoth_Relic_Rare");
    const Relic* veryRare = Find("items/item_z2_sq3_ostegoth_relic_extremely_rare");
    REQUIRE(scarce);
    REQUIRE(rare);
    REQUIRE(veryRare);
    CHECK(Find("items/item_z1_sq11_enchantment_stone_red") == nullptr);
    CHECK(Find(nullptr) == nullptr);
    CHECK(scarce->total + rare->total + veryRare->total == 30);
    auto rows = Rows(*rare, 5);  // sold in the game: 175 and 50
    REQUIRE(rows.size() == 4);
    CHECK(Label(rows[0], "Health") == "Health");
    CHECK(rows[0].value == "+175");
    CHECK(rows[1].value == "+50");
    CHECK(Label(rows[2], "Health") == "One relic: Health");
    CHECK(rows[2].value == "+35");
    CHECK(Label(rows[3], "Wrath") == "One relic: Wrath");
    CHECK(rows[3].value == "+10");
    rows = Rows(*scarce, 5);
    REQUIRE(rows.size() == 2);
    CHECK(Label(rows[0], "Gilt Rewarded: ") == "Gilt Rewarded");
    CHECK(rows[0].value == "+15000");
    CHECK(Label(rows[1], "Gilt Rewarded:") == "One relic");
    CHECK(rows[1].value == "+3000");
    CHECK(Rows(*veryRare, 1).size() == 1);  // a single one: nothing to tell apart
    CHECK(Rows(*veryRare, 0)[0].value == "+1");
    CHECK(Sentence(*rare) == "Selling one relic gives 35 Health and 10 Wrath. The last of all 10 gives 70 Health and 20 Wrath on top.");
    CHECK(Sentence(*veryRare) == "Selling one relic gives 1 skill point. The last of all 5 gives 1 skill point on top.");
}
