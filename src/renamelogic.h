#pragma once
// Weapon renaming rules (fixes/rename.cpp), without game access: which characters a name may hold, its limits, and
// when the name editor opens. Unit-tested (tests/test_rename.cpp).
//
// The name goes into the item's own UserCustomName (saved per item by the game). Limits:
// - at most kMaxChars characters and kMaxBytes bytes of UTF-8: the save writes the string with a 2-byte length and
//   reads a length >= 256 as an index into its string table (a broken load), so the cap stays far below that;
// - only characters the menu font draws (font_default.swf, 'Ascender Serif' / 'Ascender Sans': the same 290 glyphs);
// - no '<', '>', '&' (the sacrifice screen shows item names as htmlText: they would be markup), no '$' first (a
//   leading '$' makes Scaleform and the game read the text as a localization key), no space first (leading and
//   trailing spaces are trimmed on accept), no non-breaking space;
// - the editor also stops at the item header's room (measured in the game, not here; rename.cpp MeasureRoom).
#include <cstddef>
#include <cstdint>
#include <string>

namespace renamelogic {

inline constexpr size_t kMaxChars = 32;
inline constexpr size_t kMaxBytes = 40;
// The save's string reader takes a 2-byte length below this as text; at or above it, an index (see above).
inline constexpr size_t kSaveStringLimit = 256;
static_assert(kMaxBytes < kSaveStringLimit);

// The glyphs font_default.swf embeds (both fonts, 290 code points), as inclusive ranges.
struct Range {
    char16_t lo, hi;
};
inline constexpr Range kGlyphs[] = {
    {0x0020, 0x007E}, {0x00A0, 0x00A3}, {0x00A5, 0x00A5}, {0x00A9, 0x00AB}, {0x00AE, 0x00AE}, {0x00B0, 0x00B0},
    {0x00B4, 0x00B5}, {0x00BA, 0x00BB}, {0x00BF, 0x00F6}, {0x00F8, 0x00FF}, {0x0104, 0x0107}, {0x010C, 0x0110},
    {0x0118, 0x011B}, {0x0141, 0x0144}, {0x0147, 0x0148}, {0x014D, 0x014D}, {0x014F, 0x014F}, {0x0151, 0x0153},
    {0x0158, 0x015B}, {0x0160, 0x0161}, {0x0164, 0x0165}, {0x016E, 0x016F}, {0x0179, 0x017E}, {0x03BC, 0x03BC},
    {0x0401, 0x0401}, {0x0410, 0x044F}, {0x0451, 0x0451}, {0x2013, 0x2013}, {0x2018, 0x201A}, {0x201C, 0x201E},
    {0x2026, 0x2026}, {0x20AC, 0x20AC}, {0x2122, 0x2122},
};

inline size_t GlyphCount() {
    size_t n = 0;
    for (const Range& r : kGlyphs) n += static_cast<size_t>(r.hi - r.lo) + 1;
    return n;
}

// The menu font has a glyph for c.
inline bool Drawable(char32_t c) {
    for (const Range& r : kGlyphs)
        if (c >= r.lo && c <= r.hi) return true;
    return false;
}

// UTF-8 bytes of one code point (BMP and beyond).
inline size_t Utf8Len(char32_t c) { return c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4; }

inline void AppendUtf8(std::string& out, char32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

inline std::string ToUtf8(const std::u16string& s) {
    std::string out;
    for (char16_t c : s) AppendUtf8(out, c);  // only BMP characters ever get into a name (Drawable)
    return out;
}

inline size_t Utf8Bytes(const std::u16string& s) {
    size_t n = 0;
    for (char16_t c : s) n += Utf8Len(c);
    return n;
}

// UTF-8 to UTF-16 (BMP); a malformed byte or a code point beyond the BMP becomes U+FFFD (which no rule accepts).
inline std::u16string FromUtf8(const std::string& s) {
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        auto b = static_cast<unsigned char>(s[i]);
        char32_t c = 0xFFFD;
        size_t len = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
        if (len == 0 || i + len > s.size()) {
            ++i;
        } else {
            c = len == 1 ? b : len == 2 ? (b & 0x1F) : len == 3 ? (b & 0x0F) : (b & 0x07);
            bool ok = true;
            for (size_t k = 1; k < len; ++k) {
                auto cb = static_cast<unsigned char>(s[i + k]);
                if ((cb & 0xC0) != 0x80) ok = false;
                c = (c << 6) | (cb & 0x3F);
            }
            i += ok ? len : 1;
            if (!ok) c = 0xFFFD;
        }
        out += c < 0x10000 ? static_cast<char16_t>(c) : u'\xFFFD';
    }
    return out;
}

enum class Refuse { None, Glyph, Markup, Leading, TooManyChars, TooManyBytes };

inline const char* RefuseText(Refuse r) {
    switch (r) {
        case Refuse::None: return "ok";
        case Refuse::Glyph: return "no glyph in the menu font";
        case Refuse::Markup: return "markup character";
        case Refuse::Leading: return "not allowed first";
        case Refuse::TooManyChars: return "too many characters";
        case Refuse::TooManyBytes: return "too many bytes";
    }
    return "?";
}

// Whether c may be appended to `name` (the text typed so far).
inline Refuse CanAppend(const std::u16string& name, char32_t c) {
    if (c == u'<' || c == u'>' || c == u'&') return Refuse::Markup;
    if (c == 0xA0 || !Drawable(c)) return Refuse::Glyph;
    if (name.empty() && (c == u'$' || c == u' ')) return Refuse::Leading;
    if (name.size() + 1 > kMaxChars) return Refuse::TooManyChars;
    if (Utf8Bytes(name) + Utf8Len(c) > kMaxBytes) return Refuse::TooManyBytes;
    return Refuse::None;
}

// Leading and trailing spaces off (the name the editor accepts). An empty result clears the name.
inline std::u16string Trim(const std::u16string& s) {
    size_t a = 0, b = s.size();
    while (a < b && s[a] == u' ') ++a;
    while (b > a && s[b - 1] == u' ') --b;
    return s.substr(a, b - a);
}

// Text from outside the editor (Steam's on-screen keyboard): every character the rules refuse is dropped, the rest
// kept up to the limits, then trimmed.
inline std::u16string Sanitize(const std::u16string& in) {
    std::u16string out;
    for (char16_t c : in) {
        Refuse r = CanAppend(out, c);
        if (r == Refuse::TooManyChars || r == Refuse::TooManyBytes) break;
        if (r == Refuse::None) out += c;
    }
    return Trim(out);
}

// A name that passes every rule (what DS2Fix writes into the item; a last check before the write).
inline bool Valid(const std::u16string& name) {
    if (name.empty()) return true;  // clears the name
    if (Trim(name) != name) return false;
    std::u16string built;
    for (char16_t c : name) {
        if (CanAppend(built, c) != Refuse::None) return false;
        built += c;
    }
    return true;
}

// The item popup offers "Change Name" for a possessed weapon at its level cap (the movie's own test for the greyed
// Upgrade row: possessedLevel < possessedLevelCap is upgradable).
inline bool OfferRename(bool possessed, int level, int cap) { return possessed && cap > 0 && level >= cap; }

// The popup's greyed Upgrade row (id "upgradefail", the movie's own row for a possessed weapon at its cap) on a
// possessed weapon at its level cap: Rename = it becomes "Change Name" (no name yet), Remove = it goes (named: naming
// is once, and a greyed row that only plays the error sound tells nothing), Keep = not a maxed possessed weapon (left
// as the game built it). `hide`: the F2 switch "Rename: no greyed Upgrade on a maxed weapon" (off = the row stays).
enum class UpgradeRow { Keep, Rename, Remove };
inline UpgradeRow UpgradeFailRow(bool possessed, int level, int cap, bool named, bool hide = true) {
    if (!OfferRename(possessed, level, cap)) return UpgradeRow::Keep;
    if (!named) return UpgradeRow::Rename;
    return hide ? UpgradeRow::Remove : UpgradeRow::Keep;
}

// The movie asks for a name (parent.nameWeapon) after every level-up of an unnamed possessed weapon. The editor opens
// only when that level-up made the weapon maxed and it still has no name. `fromLevelUp`: the call came right after
// the level-up choice (parent.selectPossessedOption for the same item); otherwise it is the popup row (only shown on
// a maxed weapon). A weapon is named once: with a name, neither opens the editor again.
inline bool OpenEditor(bool fromLevelUp, int levelBefore, int capBefore, int levelAfter, int capAfter, bool named) {
    if (!fromLevelUp) return !named && OfferRename(true, levelAfter, capAfter);
    return !named && levelBefore < capBefore && OfferRename(true, levelAfter, capAfter);
}

// The menu's bottom button bar while the editor is open (fixes/navbar.cpp shows only these prompts, the game's own
// come back when it closes). Slots are the bar's prompt names (navprompts.h), laid out in the bar's own order:
// accept, cancel, ..., r3. Keyboard: the accept slot wears the context1 glyph (Enter), so it reads "Enter Accept",
// "Esc Cancel"; pad: the slots' own glyphs (A / B, as the game shows them). A click sends `vk` (the editor's keys).
// The note has no glyph and no key. Steam's keyboard takes the typing: only Cancel (Esc / B) is left in the bar.
enum class BarLabel { Accept, Cancel, Note };
struct BarPrompt {
    const char* slot;
    const char* glyph;  // the frame of the glyph clip: nullptr = the slot's own, "" = no glyph
    int vk;             // key a click sends (0 none)
    BarLabel label;
};
inline constexpr int kVkReturn = 0x0D, kVkEscape = 0x1B;
inline int BarPrompts(bool pad, bool steam, BarPrompt* out) {
    int n = 0;
    if (!steam) out[n++] = {"accept", pad ? nullptr : "context1", kVkReturn, BarLabel::Accept};
    out[n++] = {"cancel", nullptr, kVkEscape, BarLabel::Cancel};
    if (!steam) out[n++] = {"r3", "", 0, BarLabel::Note};
    return n;
}

// The bar's words: the first localization key the language table has, else English (`has` = the table has a text).
template <class Has>
const char* BarText(BarLabel l, Has&& has) {
    static const char* const kAccept[] = {"$UI.GenericPopup.Accept"};
    static const char* const kCancel[] = {"$UI.Character.Navigation.Popup.Cancel", "$UI.GenericPopup.Cancel"};
    if (l == BarLabel::Accept) {
        for (const char* k : kAccept)
            if (has(k)) return k;
        return "Accept";
    }
    if (l == BarLabel::Cancel) {
        for (const char* k : kCancel)
            if (has(k)) return k;
        return "Cancel";
    }
    return "Empty: original name";
}

// The editor's caret blinks: shown for the first half of every period.
inline bool CaretOn(double secondsSinceStart, double period = 1.0) {
    if (secondsSinceStart < 0 || period <= 0) return true;
    double phase = secondsSinceStart - period * static_cast<double>(static_cast<long long>(secondsSinceStart / period));
    return phase < period * 0.5;
}
}  // namespace renamelogic
