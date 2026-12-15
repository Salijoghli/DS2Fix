#include <doctest/doctest.h>

#include <cmath>
#include <string>

#include "itemhelplogic.h"
#include "shopnamelogic.h"

using namespace shopnamelogic;

TEST_CASE("shopnames: the font's advances give the game's textWidth") {
    // Widths the game measured (the inventory header's textWidth at size 24, DS2Fix logs of 2026-12-06..09).
    struct Measured {
        const char* text;
        double width;
    };
    const Measured kMeasured[] = {
        {"Juggernaut Pauldron of Health (Rare)", 361}, {"Mace of the Everflame (Legendary)", 345},
        {"Axe (Possessed)", 158},                      {"Default look", 121},
        {"THIS IS COOL NAME (Possessed)", 347},        {"Wanderer Shroud (Uncommon)", 305},
        {"Frostforged Twins (Legendary)", 303},        {"Double Scythes (Possessed)", 269},
    };
    for (const auto& m : kMeasured) {
        INFO(m.text);
        CHECK(std::abs(TextWidth(m.text, 24) - m.width) <= 1.0);
    }
}

TEST_CASE("shopnames: glyphs") {
    CHECK(Advance('M') == 911);
    CHECK(Advance(' ') == 256);
    CHECK(Advance(0x0416) != kMissingAdvance);  // Cyrillic Zhe: in the font
    CHECK(Advance(0x4E00) == kMissingAdvance);  // not in the font
    CHECK(TextWidth("", 22) == 0);
    // UTF-8: "é" (two bytes) is one glyph
    CHECK(TextWidth("\xC3\xA9", 20) == doctest::Approx(Advance(0xE9) * 20 / kUnitsPerEm));
    CHECK(TextWidth("A", 20) * 2 == doctest::Approx(TextWidth("A", 40)));
}

TEST_CASE("shopnames: the merchant fields have more room than the inventory header") {
    CHECK(Room(kRow.width) == 456);
    CHECK(Room(kHeader.width) == doctest::Approx(528.65));
    CHECK(Room(kInventoryHeader.width) == 379);
    // Room in ems at the game's size: inventory 15.8, rows 20.7, header 26.4.
    double inv = Room(kInventoryHeader.width) / kInventoryHeader.size;
    CHECK(Room(kRow.width) / kRow.size > inv);
    CHECK(Room(kHeader.width) / kHeader.size > Room(kRow.width) / kRow.size);
}

TEST_CASE("shopnames: rarity names fit the merchant fields at the game's size") {
    // The longest tagged names seen in play: shrunk in the inventory header, whole in both merchant fields.
    std::string scepter = itemhelplogic::NameWithTags("Scepter of the Deposed King", 4, false);
    CHECK(ShownSize(scepter, kInventoryHeader) == 22);
    CHECK(ShownSize(scepter, kRow) == 22);
    CHECK(ShownSize(scepter, kHeader) == 20);
    CHECK(Fits(itemhelplogic::NameWithTags("Juggernaut Pauldron of Health", 1, false), kRow));
    // A renamed possessed weapon as long as the rename editor allows (the inventory header's room at 24) with its tag.
    std::string wide(16, 'W');
    CHECK(Fits(wide, kInventoryHeader));
    CHECK(Fits(itemhelplogic::NameWithTags(wide, 5, false), kRow));
    CHECK(Fits(itemhelplogic::NameWithTags(wide, 5, false), kHeader));
}

TEST_CASE("shopnames: with the level marker the rows shrink long names, the header still fits") {
    std::string scepter = itemhelplogic::NameWithTags("Scepter of the Deposed King", 4, true);
    CHECK(TextWidth(scepter, kRow.size) == doctest::Approx(500.6).epsilon(0.001));
    CHECK_FALSE(Fits(scepter, kRow));
    CHECK(ShownSize(scepter, kRow) == 20);
    CHECK(TextWidth(scepter, 20) <= Room(kRow.width));
    CHECK(ShownSize(scepter, kHeader) == 20);
    std::string pauldron = itemhelplogic::NameWithTags("Juggernaut Pauldron of Health", 1, true);
    CHECK(ShownSize(pauldron, kRow) == 19);
    CHECK(TextWidth(pauldron, 19) <= Room(kRow.width));
    CHECK(Fits(pauldron, kHeader));
    // A name that fits the row with its tags keeps the game's size.
    CHECK(ShownSize(itemhelplogic::NameWithTags("Mace of the Everflame", 4, true), kRow) == 22);
    // The widest renamed weapon with both tags: smaller in both, never below 60 %.
    std::string wide = itemhelplogic::NameWithTags(std::string(16, 'W'), 5, true);
    CHECK(ShownSize(wide, kRow) == 17);
    CHECK(ShownSize(wide, kHeader) == 20);  // 520.6 of 528.65: still fits
    CHECK(ShownSize(std::string(60, 'W'), kRow) == 14);  // ceil(22 * 0.6): cut rather than unreadable
}

TEST_CASE("shopnames: the tome's item header is the inventory header") {
    // TomeMenu.swf's Share view m_ShareMC.m_ItemHeader: SH_CLIK_Library's Header Label (382.95 px, 24), as the inventory's.
    CHECK(Room(kTomeHeader.width) == doctest::Approx(Room(kInventoryHeader.width)).epsilon(0.001));
    CHECK(kTomeHeader.size == kInventoryHeader.size);
    // Read back in the tome (2026-12-15, rarity tag on): textWidth 238.6.
    CHECK(std::abs(TextWidth("Chaos Fang (Legendary)", 24) - 238.6) <= 1.0);
}

TEST_CASE("shopnames: long tagged names shrink in the tome as in the inventory") {
    std::string scepter = itemhelplogic::NameWithTags("Scepter of the Deposed King", 4, false);
    CHECK_FALSE(Fits(scepter, kTomeHeader));
    CHECK(ShownSize(scepter, kTomeHeader) == ShownSize(scepter, kInventoryHeader));
    CHECK(ShownSize(scepter, kTomeHeader) == 22);
    std::string both = itemhelplogic::NameWithTags("Scepter of the Deposed King", 4, true);
    double s = ShownSize(both, kTomeHeader);
    CHECK(s < 22);
    CHECK(s >= std::ceil(24 * 0.6));
    CHECK(TextWidth(both, s) <= Room(kTomeHeader.width));
    std::string pauldron = itemhelplogic::NameWithTags("Juggernaut Pauldron of Health", 1, false);
    CHECK(TextWidth(pauldron, ShownSize(pauldron, kTomeHeader)) <= Room(kTomeHeader.width));
    // Short names keep the game's size.
    CHECK(ShownSize("Chaos Fang (Legendary)", kTomeHeader) == 24);
}
