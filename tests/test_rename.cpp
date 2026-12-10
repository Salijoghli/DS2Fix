#include <doctest/doctest.h>

#include <string>

#include "renamelogic.h"

using namespace renamelogic;

TEST_CASE("rename: the glyph table is font_default.swf's 290 glyphs") {
    CHECK(GlyphCount() == 290);
    CHECK(Drawable(u'A'));
    CHECK(Drawable(u'~'));
    CHECK(Drawable(0x00E9));   // e acute
    CHECK(Drawable(0x0142));   // l stroke (Polish)
    CHECK(Drawable(0x0416));   // Cyrillic Zhe
    CHECK(Drawable(0x20AC));   // euro
    CHECK_FALSE(Drawable(0x001F));
    CHECK_FALSE(Drawable(0x007F));
    CHECK_FALSE(Drawable(0x00F7));  // division sign: not in the font
    CHECK_FALSE(Drawable(0x0103));
    CHECK_FALSE(Drawable(0x3042));  // Hiragana
    CHECK_FALSE(Drawable(0x1F600));
}

TEST_CASE("rename: characters the rules refuse") {
    CHECK(CanAppend(u"", u'G') == Refuse::None);
    CHECK(CanAppend(u"a", u'<') == Refuse::Markup);
    CHECK(CanAppend(u"a", u'>') == Refuse::Markup);
    CHECK(CanAppend(u"a", u'&') == Refuse::Markup);
    CHECK(CanAppend(u"", u'$') == Refuse::Leading);
    CHECK(CanAppend(u"a", u'$') == Refuse::None);  // only a leading '$' is a localization key
    CHECK(CanAppend(u"", u' ') == Refuse::Leading);
    CHECK(CanAppend(u"a", u' ') == Refuse::None);
    CHECK(CanAppend(u"a", 0x00A0) == Refuse::Glyph);
    CHECK(CanAppend(u"a", 0x4E00) == Refuse::Glyph);
    CHECK(CanAppend(u"a", u'\t') == Refuse::Glyph);
}

TEST_CASE("rename: at most 32 characters and 40 bytes, far below the save's 256") {
    std::u16string s;
    for (int i = 0; i < 32; ++i) {
        REQUIRE(CanAppend(s, u'W') == Refuse::None);
        s += u'W';
    }
    CHECK(CanAppend(s, u'W') == Refuse::TooManyChars);
    // two-byte characters: 20 fit (40 bytes), the 21st doesn't
    std::u16string c;
    for (int i = 0; i < 20; ++i) {
        REQUIRE(CanAppend(c, 0x0416) == Refuse::None);
        c += char16_t(0x0416);
    }
    CHECK(Utf8Bytes(c) == 40);
    CHECK(CanAppend(c, 0x0416) == Refuse::TooManyBytes);
    CHECK(CanAppend(c, u'a') == Refuse::TooManyBytes);
    // three-byte characters: 13 fit (39 bytes)
    std::u16string e;
    while (CanAppend(e, 0x20AC) == Refuse::None) e += char16_t(0x20AC);
    CHECK(e.size() == 13);
    CHECK(Utf8Bytes(e) == 39);
    CHECK(kMaxBytes < kSaveStringLimit);
}

TEST_CASE("rename: UTF-8 both ways") {
    std::u16string s = u"Gr\u00FCn \u0416 \u20AC";
    std::string u = ToUtf8(s);
    CHECK(u == "Gr\xC3\xBCn \xD0\x96 \xE2\x82\xAC");
    CHECK(u.size() == Utf8Bytes(s));
    CHECK(FromUtf8(u) == s);
    CHECK(FromUtf8("a\xFF" "b") == u"a\uFFFDb");          // a stray byte
    CHECK(FromUtf8("\xF0\x9F\x98\x80") == u"\uFFFD");     // beyond the BMP
    CHECK(FromUtf8("\xE2\x82") == u"\uFFFD\uFFFD");       // cut short
}

TEST_CASE("rename: trimming, sanitizing and the final check") {
    CHECK(Trim(u"  Reaper  ") == u"Reaper");
    CHECK(Trim(u"   ").empty());
    CHECK(Sanitize(u"  <b>Fang & Claw</b>") == u"bFang  Claw/b");
    CHECK(Sanitize(u"$Item.Name") == u"Item.Name");  // the '$' is refused first, then 'I' is first
    CHECK(Sanitize(u"\u3042\u3044") == u"");
    std::u16string longName(50, u'x');
    CHECK(Sanitize(longName).size() == kMaxChars);
    CHECK(Valid(u""));
    CHECK(Valid(u"Harvester of Souls"));
    CHECK_FALSE(Valid(u" lead"));
    CHECK_FALSE(Valid(u"trail "));
    CHECK_FALSE(Valid(u"$key"));
    CHECK_FALSE(Valid(u"a<b"));
    CHECK_FALSE(Valid(std::u16string(33, u'x')));
}

TEST_CASE("rename: the row shows on maxed possessed weapons only") {
    CHECK(OfferRename(true, 30, 30));
    CHECK(OfferRename(true, 31, 30));  // past the cap (an old save, the pickup exploit)
    CHECK_FALSE(OfferRename(true, 29, 30));
    CHECK_FALSE(OfferRename(false, 30, 30));
    CHECK_FALSE(OfferRename(true, 0, 0));  // unreadable component
}

TEST_CASE("rename: the greyed Upgrade row on a maxed weapon becomes Change Name, or goes once it is named") {
    CHECK(UpgradeFailRow(true, 30, 30, false) == UpgradeRow::Rename);
    CHECK(UpgradeFailRow(true, 30, 30, true) == UpgradeRow::Remove);
    CHECK(UpgradeFailRow(true, 31, 30, true) == UpgradeRow::Remove);       // past the cap
    CHECK(UpgradeFailRow(true, 30, 30, true, false) == UpgradeRow::Keep);  // F2 switch off: the game's row
    CHECK(UpgradeFailRow(true, 30, 30, false, false) == UpgradeRow::Rename);
    // Not a maxed possessed weapon (or unreadable): the game's row stays.
    CHECK(UpgradeFailRow(true, 29, 30, true) == UpgradeRow::Keep);
    CHECK(UpgradeFailRow(false, 30, 30, true) == UpgradeRow::Keep);
    CHECK(UpgradeFailRow(true, 0, 0, true) == UpgradeRow::Keep);
}

TEST_CASE("rename: the editor opens after the level-up that maxes an unnamed weapon only") {
    // level-up path
    CHECK(OpenEditor(true, 29, 30, 30, 30, false));       // the last level
    CHECK_FALSE(OpenEditor(true, 27, 30, 28, 30, false)); // an ordinary level-up: today's PC behaviour, nothing
    CHECK_FALSE(OpenEditor(true, 29, 30, 30, 30, true));  // already named
    CHECK_FALSE(OpenEditor(true, 30, 30, 30, 30, false)); // was maxed before (no level gained)
    // popup row path
    CHECK(OpenEditor(false, 0, 0, 30, 30, false));
    CHECK_FALSE(OpenEditor(false, 0, 0, 30, 30, true));  // named once: no renaming again
    CHECK_FALSE(OpenEditor(false, 0, 0, 28, 30, false));
}

TEST_CASE("rename: caret blink") {
    CHECK(CaretOn(0.0));
    CHECK(CaretOn(0.4));
    CHECK_FALSE(CaretOn(0.6));
    CHECK(CaretOn(1.2));
    CHECK(CaretOn(-1.0));
}

TEST_CASE("rename: the button bar while the editor is open") {
    BarPrompt p[4];
    int n = BarPrompts(false, false, p);  // keyboard: Enter Accept, Esc Cancel, the note
    REQUIRE(n == 3);
    CHECK(std::string(p[0].slot) == "accept");
    CHECK(std::string(p[0].glyph) == "context1");
    CHECK(p[0].vk == kVkReturn);
    CHECK(std::string(p[1].slot) == "cancel");
    CHECK(p[1].glyph == nullptr);
    CHECK(p[1].vk == kVkEscape);
    CHECK(std::string(p[2].slot) == "r3");
    CHECK(std::string(p[2].glyph).empty());
    CHECK(p[2].vk == 0);
    CHECK(p[2].label == BarLabel::Note);

    n = BarPrompts(true, false, p);  // pad: the slots' own A / B glyphs; a click still sends the editor's keys
    REQUIRE(n == 3);
    CHECK(p[0].glyph == nullptr);
    CHECK(p[0].vk == kVkReturn);
    CHECK(p[1].vk == kVkEscape);

    n = BarPrompts(true, true, p);  // Steam's keyboard: only Cancel
    REQUIRE(n == 1);
    CHECK(std::string(p[0].slot) == "cancel");
    CHECK(p[0].label == BarLabel::Cancel);
}

TEST_CASE("rename: the bar's words come from the language table when it has them") {
    auto all = [](const char*) { return true; };
    auto none = [](const char*) { return false; };
    auto generic = [](const char* k) { return std::string(k).find("GenericPopup") != std::string::npos; };
    CHECK(std::string(BarText(BarLabel::Accept, all)) == "$UI.GenericPopup.Accept");
    CHECK(std::string(BarText(BarLabel::Cancel, all)) == "$UI.Character.Navigation.Popup.Cancel");
    CHECK(std::string(BarText(BarLabel::Cancel, generic)) == "$UI.GenericPopup.Cancel");
    CHECK(std::string(BarText(BarLabel::Accept, none)) == "Accept");
    CHECK(std::string(BarText(BarLabel::Cancel, none)) == "Cancel");
    CHECK(std::string(BarText(BarLabel::Note, all)) == "Empty: original name");
}
