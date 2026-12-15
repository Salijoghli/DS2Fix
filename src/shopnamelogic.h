#pragma once
// Item names in the merchant screens and the tome (fixes/itemhelp.cpp, the name fit): the name fields of
// ui_merchant/MerchantMenu.swf (merchants, Vulgrim and the trainer all use it; dumped 2026-12-10) and the font they
// draw in, testable offline (unit tested in tests/test_shopnames.cpp). Accessibility > Text's tags ([ItemPanel] RarityName / LevelMarker) make names
// longer than the game made these fields for; like the inventory header, a name too wide for its field gets the whole
// text at the size that fits (itemhelplogic::FitSize, at least 60 %). The game measures at run time (the field's
// textWidth), so this header is the reference: the fields' sizes, and the font's advances that reproduce the game's
// textWidth (checked against widths the game measured, see the tests) to work out what fits where.
//
// The name fields (DefineEditText in MerchantMenu.swf; no autoSize, no wordWrap, single line, no maxLength, nothing in
// the movie's ActionScript shortens a name: a too long one is cut at the field's right edge):
//   - list rows: _root.m_PageMC.m_Renderer1..4 (MerchantListItemRenderer, sprite 50; the four the SWF places, the CLIK
//     ScrollingList m_MerchantList reuses them) .m_ItemName (sprite 49) .m_Text: character 48, $MenuFontLarge 22
//     (fontHeight 440), bounds x -40..9160 twips = 460 px wide, plain text; MerchantListItemRenderer.updateAfterStateChange
//     sets m_Text.text = data.name and its textColor. (m_ItemNameRestricted, the same sprite, is never shown.)
//   - the highlighted item's header: _root.m_PageMC.m_Merchant.m_ItemName: character 75, $MenuFontLarge 20 (fontHeight
//     400; html with size 20 in its initial text), bounds -40..10613 = 532.65 px wide; frame 2's CallbackItemDetails
//     sets .text = name and textColor.
//   - the trainer's header _root.m_PageMC.m_Trainer.m_ItemName (character 71, 24, 530.35 px): skills, never equipment,
//     so never tagged.
// The Serpent Tome (ui_tome/tomemenu, TomeMenu.swf, dumped 2026-12-15): items have a name only in its Share view (the
// inventory grid to pick a gift's items): _root.m_PageMC.m_ShareMC.m_ItemHeader (the "Header" Label of SH_CLIK_Library,
// sprite 258) .textField: character 257, $MenuFontLarge 24 (fontHeight 480), bounds -40..7619 twips = 382.95 px, plain
// text, the same field as the inventory's item header; frame 2's OnInventoryItemChange sets .text = name and the
// textField's textColor. The gift view shows a gift's items as icons only (m_GiftItemMC.m_Item1..5, no name field).
// A field keeps 2 px gutters on each side: 4 px less room for the text than its width (as the inventory header's).
//
// The font: $MenuFontLarge comes from gfxfontlib (font_default.swf), "Ascender Serif" (DefineFont3 id 1, 1024 units per
// em). The game's textWidth is the sum of the glyph advances at the field's size, without kerning (its kerning table
// would make "Wanderer Shroud (Uncommon)" 303.4 wide at 24; the game measured 305, the plain sum 305.3).
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>

#include "itemhelplogic.h"

namespace shopnamelogic {

constexpr double kUnitsPerEm = 1024;
constexpr double kGutters = 4;  // 2 px each side

// Ascender Serif's advances (code point, units of 1/1024 em), every glyph of the font, sorted by code point.
struct Glyph {
    uint16_t code;
    uint16_t advance;
};
constexpr Glyph kAdvances[] = {
    {32, 256}, {33, 341}, {34, 418}, {35, 512}, {36, 512}, {37, 853}, {38, 797}, {39, 185}, {40, 341}, {41, 341},
    {42, 512}, {43, 578}, {44, 256}, {45, 341}, {46, 256}, {47, 285}, {48, 512}, {49, 512}, {50, 512}, {51, 512},
    {52, 512}, {53, 512}, {54, 512}, {55, 512}, {56, 512}, {57, 512}, {58, 285}, {59, 285}, {60, 578}, {61, 578},
    {62, 578}, {63, 455}, {64, 943}, {65, 740}, {66, 683}, {67, 683}, {68, 740}, {69, 626}, {70, 570}, {71, 740},
    {72, 740}, {73, 341}, {74, 399}, {75, 740}, {76, 626}, {77, 911}, {78, 740}, {79, 740}, {80, 570}, {81, 740},
    {82, 683}, {83, 570}, {84, 626}, {85, 740}, {86, 740}, {87, 967}, {88, 740}, {89, 740}, {90, 626}, {91, 341},
    {92, 285}, {93, 341}, {94, 481}, {95, 512}, {96, 341}, {97, 455}, {98, 512}, {99, 455}, {100, 512}, {101, 455},
    {102, 341}, {103, 512}, {104, 512}, {105, 285}, {106, 285}, {107, 512}, {108, 285}, {109, 797}, {110, 512},
    {111, 512}, {112, 512}, {113, 512}, {114, 341}, {115, 399}, {116, 285}, {117, 512}, {118, 512}, {119, 740},
    {120, 512}, {121, 512}, {122, 455}, {123, 492}, {124, 205}, {125, 492}, {126, 554}, {160, 256}, {161, 341},
    {162, 512}, {163, 512}, {165, 512}, {169, 778}, {170, 283}, {171, 512}, {174, 778}, {176, 410}, {180, 341},
    {181, 590}, {186, 318}, {187, 512}, {191, 455}, {192, 740}, {193, 740}, {194, 740}, {195, 740}, {196, 740},
    {197, 740}, {198, 911}, {199, 683}, {200, 626}, {201, 626}, {202, 626}, {203, 626}, {204, 341}, {205, 341},
    {206, 341}, {207, 341}, {208, 740}, {209, 740}, {210, 740}, {211, 740}, {212, 740}, {213, 740}, {214, 740},
    {215, 578}, {216, 740}, {217, 740}, {218, 740}, {219, 740}, {220, 740}, {221, 740}, {222, 570}, {223, 512},
    {224, 455}, {225, 455}, {226, 455}, {227, 455}, {228, 455}, {229, 455}, {230, 683}, {231, 455}, {232, 455},
    {233, 455}, {234, 455}, {235, 455}, {236, 285}, {237, 285}, {238, 285}, {239, 285}, {240, 512}, {241, 512},
    {242, 512}, {243, 512}, {244, 512}, {245, 512}, {246, 512}, {248, 512}, {249, 512}, {250, 512}, {251, 512},
    {252, 512}, {253, 512}, {254, 512}, {255, 512}, {260, 740}, {261, 455}, {262, 683}, {263, 455}, {268, 683},
    {269, 455}, {270, 740}, {271, 662}, {272, 740}, {280, 626}, {281, 455}, {282, 626}, {283, 455}, {321, 626},
    {322, 285}, {323, 740}, {324, 512}, {327, 740}, {328, 512}, {333, 512}, {335, 512}, {337, 512}, {338, 911},
    {339, 740}, {344, 683}, {345, 341}, {346, 570}, {347, 399}, {352, 570}, {353, 399}, {356, 626}, {357, 438},
    {366, 740}, {367, 512}, {377, 626}, {378, 455}, {379, 626}, {380, 455}, {381, 626}, {382, 455}, {956, 549},
    {1025, 626}, {1040, 740}, {1041, 588}, {1042, 683}, {1043, 592}, {1044, 699}, {1045, 626}, {1046, 918},
    {1047, 513}, {1048, 740}, {1049, 740}, {1050, 683}, {1051, 695}, {1052, 911}, {1053, 740}, {1054, 740},
    {1055, 740}, {1056, 570}, {1057, 683}, {1058, 626}, {1059, 725}, {1060, 809}, {1061, 740}, {1062, 740},
    {1063, 666}, {1064, 1033}, {1065, 1033}, {1066, 723}, {1067, 893}, {1068, 588}, {1069, 676}, {1070, 1053},
    {1071, 683}, {1072, 455}, {1073, 521}, {1074, 484}, {1075, 420}, {1076, 521}, {1077, 455}, {1078, 708},
    {1079, 405}, {1080, 548}, {1081, 548}, {1082, 498}, {1083, 511}, {1084, 648}, {1085, 548}, {1086, 512},
    {1087, 548}, {1088, 512}, {1089, 455}, {1090, 448}, {1091, 512}, {1092, 664}, {1093, 512}, {1094, 548},
    {1095, 515}, {1096, 789}, {1097, 789}, {1098, 530}, {1099, 688}, {1100, 467}, {1101, 440}, {1102, 765},
    {1103, 471}, {1105, 455}, {8211, 512}, {8216, 341}, {8217, 341}, {8218, 341}, {8220, 455}, {8221, 455},
    {8222, 455}, {8230, 1024}, {8364, 512}, {8482, 1004},
};
// A glyph the font lacks (the game draws a fallback): half an em.
constexpr uint16_t kMissingAdvance = 512;

inline uint16_t Advance(uint32_t code) {
    size_t lo = 0, hi = std::size(kAdvances);
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (kAdvances[mid].code < code) lo = mid + 1;
        else hi = mid;
    }
    return lo < std::size(kAdvances) && kAdvances[lo].code == code ? kAdvances[lo].advance : kMissingAdvance;
}

// Next code point of UTF-8 text at `i` (moved past it); a broken byte counts as itself.
inline uint32_t NextCode(const std::string& s, size_t& i) {
    unsigned char c = static_cast<unsigned char>(s[i++]);
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t code = more == 3 ? c & 0x07u : more == 2 ? c & 0x0Fu : more == 1 ? c & 0x1Fu : c;
    for (int k = 0; k < more && i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80; ++k)
        code = (code << 6) | (static_cast<unsigned char>(s[i++]) & 0x3Fu);
    return code;
}

// The text's width in px at `size` in $MenuFontLarge, as the game's TextField.textWidth gives it.
inline double TextWidth(const std::string& text, double size) {
    double units = 0;
    for (size_t i = 0; i < text.size();) units += Advance(NextCode(text, i));
    return units * size / kUnitsPerEm;
}

// The room a field gives its text: its width less the gutters.
constexpr double Room(double fieldWidth) { return fieldWidth - kGutters; }

struct Field {
    const char* name;
    double width;  // px, at the movie's scale (the field's own _width)
    double size;   // the game's font size
};
constexpr Field kRow = {"list row", 460, 22};
constexpr Field kHeader = {"item header", 532.65, 20};
constexpr int kRows = 4;  // m_Renderer1..4
// The tome's item header (Share view): the inventory header's Label, read back in game at 382.95 px.
constexpr Field kTomeHeader = {"tome item header", 382.95, 24};
// The inventory's item header, for comparison (379 units of room at 24: the room logged by the inventory's fit).
constexpr Field kInventoryHeader = {"inventory header", 383, 24};

// The size a name is shown at in a field: the game's when it fits, else the one that fits (at least 60 %).
inline double ShownSize(const std::string& text, const Field& f) {
    return itemhelplogic::FitSize(f.size, TextWidth(text, f.size), Room(f.width));
}
inline bool Fits(const std::string& text, const Field& f) { return TextWidth(text, f.size) <= Room(f.width); }

}  // namespace shopnamelogic
