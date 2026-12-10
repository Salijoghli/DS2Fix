#pragma once
// Pure helpers for fixes/itemhelp.cpp (no game access; unit tested in tests/test_itemhelp.cpp):
//   - items that keep scaling with Death's level (the generated class list, fixes/scalingitems_list.h) and the line
//     DS2Fix adds for them;
//   - joining the help paragraphs (special ability, scaling);
//   - for item panels found at run time (merchant and other screens whose movie DS2Fix has no dump of): which clip
//     holds the property rows, and where the help text goes under them.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/scalingitems_list.h"

namespace itemhelplogic {

// ---- Special ability explanations --------------------------------------------------------------------------------------------
// Named special abilities ($Item.Attributes.Legendary.<Name>). Numbers are from the item and enhancement data in
// scripts.obsp; what the item scripts do was read from their bytecode strings. See the doc for sources and for
// the parts that are inferred.
struct Ability {
    const char* name;  // key suffix
    const char* text;
};
constexpr Ability kAbilities[] = {
    {"BheithirsFire", "Adds Fire damage to every hit. 10% chance per hit, and every critical hit, to set the enemy "
                      "on fire (burns for 5s)."},
    {"Demonfire", "Adds Fire damage to every hit. Critical hits set the enemy on fire (5s) and cause a fire burst "
                  "around it."},
    {"Lifebane", "Adds Ice damage. Each hit slows the enemy a little more (up to 70%), and it can end up frozen."},
    {"Absolution", "Adds Ice damage. 20% chance per hit to chill the enemy for 4s: slowed, and hit for extra Ice "
                   "damage."},
    {"DarkTalons", "Hits on a frozen enemy shatter it for extra damage. (Its Ice damage has a 15% chance per hit "
                   "to freeze.)"},
    {"Arcing", "Adds Lightning damage. 10-20% chance per hit to arc to 2 nearby enemies. Critical hits electrify "
               "the enemy for 4s."},
    {"StaticShock", "Adds Lightning damage. Critical hits electrify the enemy for 3s; the shock can jump to "
                    "another enemy."},
    {"LichLightning", "Adds Lightning damage. Critical hits strike extra lightning and raise your Arcane for 5s "
                      "(stacks up to 3)."},
    {"Shielding", "Critical hits raise your Defense and Resistance for 7s."},
    {"Defile", "Critical hits have a 50% chance to defile the enemy: it deals less damage for 10s."},
    {"Skeletal", "Critical hits heal you for part of the damage they deal."},
    {"SearingVenom", "Adds Fire damage. Critical hits heal you for part of the damage they deal."},
    {"Bloodlust", "Widens the weapon's damage range: hits vary more and can roll much higher."},
    {"Execution", "A maximum-damage hit makes your next hit a guaranteed critical (with a short cooldown)."},
    {"Fate", "Your Critical Chance rises with your current combo count."},
    {"MightOfSaron", "Each hit adds +3% Critical Chance for 5s, stacking. A critical hit uses up the stacks."},
    {"GazeOfSaron", "Critical hits unleash Saron's gaze: extra fire damage, stronger with more Might of Saron "
                    "stacks."},
    {"Gnomad", "Hits can trigger a random effect: burn, freeze, shock, or a double-damage knockback blast."},
    {"MidasTouch", "Hits on enemies can knock gilt out of them."},
    {"BlackenedHeart", "Your Wrath doesn't regenerate while equipped; it relies on Life Steal instead."},
    {"Mortis", "Hitting or guarding with it can fire a homing soul projectile."},
    {"Grim", "Changes how much Reaper energy you gain from hits, whatever weapon you use."},
    {"Demonheart", "Ordinary weapons you find can drop as Possessed weapons."},
    {"Hoardseeker", "Enemies you kill drop extra loot."},
    {"Blademaster", "While equipped, unlocks extra trainer combat moves."},
};

// Lowercase letters and digits only: "Bheithir's Fire" and "$Item.Attributes.Legendary.BheithirsFire" (after
// the last dot) both become "bheithirsfire".
inline std::string Norm(const char* s) {
    std::string out;
    for (; *s; ++s)
        if (std::isalnum(static_cast<unsigned char>(*s)))
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(*s)));
    return out;
}

// The explanation for a special ability key ($Item.Attributes.Legendary.<Name>) or name; nullptr if none.
inline const Ability* FindAbility(const char* value) {
    if (!value) return nullptr;
    const char* v = value;
    if (*v == '$') {
        const char* dot = std::strrchr(v, '.');
        if (dot) v = dot + 1;
    }
    std::string n = Norm(v);
    if (n.empty()) return nullptr;
    for (auto& a : kAbilities)
        if (Norm(a.name) == n) return &a;
    return nullptr;
}

// ---- Items that scale with Death's level ---------------------------------------------------------------------------
// The class list entry for a script class name ("weapons/weapon_scythe_chaos_fang"), case-insensitive; nullptr when
// the item is levelled once (dropped / bought / picked up at a level and kept).
inline const fixes::scalingitems::ScalingClass* FindScalingClass(const char* cls) {
    if (!cls || !*cls) return nullptr;
    for (const auto& c : fixes::scalingitems::kScalingClasses) {
        const char* a = c.name;
        const char* b = cls;
        while (*a && *b && std::tolower(static_cast<unsigned char>(*a)) == std::tolower(static_cast<unsigned char>(*b))) {
            ++a;
            ++b;
        }
        if (!*a && !*b) return &c;
    }
    return nullptr;
}

constexpr const char* kScalingLabel = "Scales with Death's level";

// The note after the label for a scaling item. onLevelUp: the class also re-levels the item in a level-up handler
// (Abyssal armor); else only its onAttach does, which runs when the item is set up: picked up / given, and on every
// save load.
// "Scales with Death's level" already says it follows level-ups, so that case gets no note (2026-12-02).
// No note either way: "Scales with Death's level." says enough (2026-12-02).
inline const char* ScalingNote(bool) { return ""; }

// The plain line: "Scales with Death's level."
inline std::string ScalingText(bool onLevelUp) { return std::string(kScalingLabel) + ScalingNote(onLevelUp) + "."; }

// The item's special ability keys in the item's order with repeats dropped (keys naming the same ability count once):
// legendaries can have two (Fists of Elhazar: Elhazar's Glare = GazeOfSaron and Elhazar's Might = MightOfSaron), a
// possessed weapon one per carried-over ability.
inline std::vector<std::string> UniqueAbilityKeys(const std::vector<std::string>& keys) {
    std::vector<std::string> out;
    std::vector<const Ability*> seen;
    for (const auto& k : keys) {
        if (k.empty()) continue;
        const Ability* a = FindAbility(k.c_str());
        bool dup = false;
        for (const auto& o : out) dup |= o == k;
        if (a)
            for (const Ability* s : seen) dup |= s == a;
        if (dup) continue;
        out.push_back(k);
        if (a) seen.push_back(a);
    }
    return out;
}

// Paragraphs joined one per line, empty ones left out.
inline std::string JoinLines(const std::vector<std::string>& paragraphs) {
    std::string out;
    for (const auto& p : paragraphs) {
        if (p.empty()) continue;
        if (!out.empty()) out += "\n";
        out += p;
    }
    return out;
}

// The help text: the paragraphs that are not empty, one per line.
inline std::string JoinHelp(const std::string& ability, const std::string& scaling) {
    if (ability.empty()) return scaling;
    if (scaling.empty()) return ability;
    return ability + "\n" + scaling;
}

// The item's description with the help appended after a blank line (trailing spaces / newlines of the description
// dropped first). Empty help: the description unchanged.
inline std::string AppendHelp(std::string desc, const std::string& help) {
    if (help.empty()) return desc;
    while (!desc.empty() && (desc.back() == ' ' || desc.back() == '\n' || desc.back() == '\r')) desc.pop_back();
    if (!desc.empty()) desc += "\n\n";
    return desc + help;
}

// ---- Formatting (Scaleform htmlText) ---------------------------------------------------------------------------------
// The panel text field DS2Fix creates and the More Info description (ScrollingTextBox: m_Text.htmlText = text) both
// show html, so the help is html: the ability name in the gold of legendary item names, the scaling label in the row
// label colour, element damage in its element's colour, numbers / chances / durations in the green of the stat arrows
// (softened), key terms in a light accent of the label colour. The rest keeps the field's own colour.
constexpr const char* kGold = "#EDE27C";    // legendary item names (measured in the inventory and merchant panels)
constexpr const char* kLabel = "#8B88B9";   // property row labels (0x8b88b9, the panel's TextFormat)
constexpr const char* kNumber = "#8CF08C";  // the stat arrows' green (#00FF00), softened for text
constexpr const char* kTerm = "#BEBBEA";    // light accent of the label colour
constexpr unsigned kGoldRgb = 0xEDE27C;

struct ColorWord {
    const char* word;
    const char* color;
    bool caseSensitive;
};
// Longest first where one is the start of another ("critical hits" before "critical hit").
constexpr ColorWord kColorWords[] = {
    {"Fire damage", "#FF9A4D", true},   {"Ice damage", "#9EE6FF", true},  {"Lightning damage", "#8FB4FF", true},
    {"Fire", "#FF9A4D", true},          {"Ice", "#9EE6FF", true},         {"Lightning", "#8FB4FF", true},
    {"Arcane", "#C99BFF", true},        {"frozen", "#9EE6FF", true},      {"freeze", "#9EE6FF", true},
    {"burns", "#FF9A4D", true},         {"on fire", "#FF9A4D", true},     {"Critical Chance", kTerm, false},
    {"critical hits", kTerm, false},    {"critical hit", kTerm, false},   {"maximum-damage hit", kTerm, false},
    {"Life Steal", kTerm, false},       {"Wrath", kTerm, false},          {"Defense", kTerm, false},
    {"Resistance", kTerm, false},       {"Reaper energy", kTerm, false},  {"heal", kTerm, false},
    {"kill", kTerm, false},             {"gilt", kTerm, false},           {"combo count", kTerm, false},
    {"loot", kTerm, false},             {"Possessed", kTerm, false},
};

inline bool IsWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '\''; }
inline bool IsDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }

inline void AppendEscaped(std::string& out, char c) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else out += c;
}

inline std::string Escape(const std::string& s) {
    std::string out;
    for (char c : s) AppendEscaped(out, c);
    return out;
}

inline std::string Font(const char* color, const std::string& inner) {
    return std::string("<font color=\"") + color + "\">" + inner + "</font>";
}

// Plain text -> html with the colours above. Numbers: an optional sign, digits with '.' or '-' ranges, then '%', 's'
// or 'x' when that letter ends the word ("10%", "10-20%", "+3%", "5s").
inline std::string Colorize(const std::string& s) {
    std::string out;
    size_t i = 0, n = s.size();
    while (i < n) {
        bool start = i == 0 || !IsWordChar(s[i - 1]);
        if (start) {
            size_t j = i;
            if ((s[j] == '+' || s[j] == '-') && j + 1 < n && IsDigit(s[j + 1])) ++j;
            if (j < n && IsDigit(s[j])) {
                while (j < n && (IsDigit(s[j]) || ((s[j] == '.' || s[j] == '-') && j + 1 < n && IsDigit(s[j + 1])))) ++j;
                if (j < n && (s[j] == '%' || s[j] == 's' || s[j] == 'x') && (j + 1 >= n || !IsWordChar(s[j + 1]))) ++j;
                if (j >= n || !std::isalpha(static_cast<unsigned char>(s[j]))) {
                    out += Font(kNumber, Escape(s.substr(i, j - i)));
                    i = j;
                    continue;
                }
            }
            bool hit = false;
            for (const auto& w : kColorWords) {
                size_t len = std::strlen(w.word);
                if (i + len > n || (i + len < n && IsWordChar(s[i + len]))) continue;
                bool eq = true;
                for (size_t k = 0; k < len && eq; ++k) {
                    char a = s[i + k], b = w.word[k];
                    eq = w.caseSensitive ? a == b
                                         : std::tolower(static_cast<unsigned char>(a)) ==
                                               std::tolower(static_cast<unsigned char>(b));
                }
                if (!eq) continue;
                out += Font(w.color, Escape(s.substr(i, len)));
                i += len;
                hit = true;
                break;
            }
            if (hit) continue;
        }
        AppendEscaped(out, s[i]);
        ++i;
    }
    return out;
}

// "<gold>Execution</gold>: <coloured explanation>".
inline std::string AbilityParagraph(const std::string& name, const char* text) {
    return Font(kGold, Escape(name)) + ": " + Colorize(text);
}

// "<label>Scales with Death's level</label>."
inline std::string ScalingParagraph(bool onLevelUp) {
    return Font(kLabel, Escape(kScalingLabel)) + Colorize(std::string(ScalingNote(onLevelUp)) + ".");
}

// The visible text of html (tags dropped, the three entities decoded).
inline std::string StripTags(const std::string& html) {
    std::string out;
    for (size_t i = 0; i < html.size(); ++i) {
        if (html[i] == '<') {
            size_t e = html.find('>', i);
            if (e == std::string::npos) break;
            i = e;
        } else if (html.compare(i, 5, "&amp;") == 0) {
            out += '&';
            i += 4;
        } else if (html.compare(i, 4, "&lt;") == 0) {
            out += '<';
            i += 3;
        } else if (html.compare(i, 4, "&gt;") == 0) {
            out += '>';
            i += 3;
        } else {
            out += html[i];
        }
    }
    return out;
}

// ---- Plain text + colour spans (DS2Fix's own panel fields) ----------------------------------------------------------
// The panel fields DS2Fix creates (createTextField) are filled as plain text with the row label's TextFormat, then
// coloured span by span with setTextFormat(begin, end, format). Not htmlText: Scaleform's html parser starts from the
// field's creation defaults (not the format given with setNewTextFormat), i.e. a font the movie doesn't embed in a
// black colour, so the uncoloured text was invisible and the coloured words drew as boxes (v0.5.0-94).
struct ColorSpan {
    size_t begin = 0, end = 0;  // character positions in the plain text, end exclusive
    unsigned rgb = 0;
};

inline bool ParseColor(const std::string& s, unsigned& rgb) {
    if (s.size() != 7 || s[0] != '#') return false;
    unsigned v = 0;
    for (size_t i = 1; i < 7; ++i) {
        char c = s[i];
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v * 16 + static_cast<unsigned>(d);
    }
    rgb = v;
    return true;
}

// The html DS2Fix builds (Font(): <font color="#RRGGBB">, nesting allowed, &amp; &lt; &gt;) as plain text plus the
// coloured spans in it (innermost colour wins: spans are listed outer first, so applying them in order is right).
// Other tags are dropped; a '<' without '>' ends the text.
inline std::string HtmlToSpans(const std::string& html, std::vector<ColorSpan>& spans) {
    spans.clear();
    std::string out;
    std::vector<size_t> open;  // indexes into spans of the open <font color> tags (-1 = a <font> without colour)
    for (size_t i = 0; i < html.size(); ++i) {
        char c = html[i];
        if (c == '<') {
            size_t e = html.find('>', i);
            if (e == std::string::npos) break;
            std::string tag = html.substr(i + 1, e - i - 1);
            i = e;
            if (tag.compare(0, 5, "font ") == 0 || tag == "font") {
                size_t q = tag.find("color=");
                unsigned rgb = 0;
                bool ok = false;
                if (q != std::string::npos && q + 6 < tag.size()) {
                    char quote = tag[q + 6];
                    size_t vb = q + 7, ve = tag.find(quote, vb);
                    if ((quote == '"' || quote == '\'') && ve != std::string::npos) ok = ParseColor(tag.substr(vb, ve - vb), rgb);
                }
                if (ok) {
                    ColorSpan s;
                    s.begin = out.size();
                    s.rgb = rgb;
                    spans.push_back(s);
                    open.push_back(spans.size() - 1);
                } else {
                    open.push_back(static_cast<size_t>(-1));
                }
            } else if (tag == "/font" && !open.empty()) {
                if (open.back() != static_cast<size_t>(-1)) spans[open.back()].end = out.size();
                open.pop_back();
            }
        } else if (html.compare(i, 5, "&amp;") == 0) {
            out += '&';
            i += 4;
        } else if (html.compare(i, 4, "&lt;") == 0) {
            out += '<';
            i += 3;
        } else if (html.compare(i, 4, "&gt;") == 0) {
            out += '>';
            i += 3;
        } else {
            out += c;
        }
    }
    for (size_t k : open)
        if (k != static_cast<size_t>(-1)) spans[k].end = out.size();
    spans.erase(std::remove_if(spans.begin(), spans.end(), [](const ColorSpan& s) { return s.end <= s.begin; }),
                spans.end());
    return out;
}

// ---- Text checks (DS2Fix_itemtexttest) -------------------------------------------------------------------------------
// What is wrong with a text as a panel field holds it (UTF-8), "" if nothing: empty, html shown as text, characters the
// menu fonts lack (anything outside printable ASCII and Latin-1 letters / punctuation: bullets, arrows, thin and
// zero-width spaces, the replacement character, control characters other than newlines / tabs).
inline std::string TextIssue(const std::string& text, bool mayBeEmpty = false) {
    size_t n = 0;
    for (char c : text)
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t') ++n;
    if (n == 0) return mayBeEmpty ? std::string() : std::string("empty");
    if (text.find("<font") != std::string::npos || text.find("</") != std::string::npos ||
        text.find("&lt;") != std::string::npos || text.find("&amp;") != std::string::npos)
        return "markup shown as text";
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x20) {
            if (c == '\n' || c == '\r' || c == '\t') continue;
            return "control character " + std::to_string(c);
        }
        if (c < 0x7F) continue;
        if (c == 0x7F) return "control character 127";
        unsigned cp = 0;
        int more = 0;
        if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; more = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; more = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; more = 3; }
        else return "invalid UTF-8";
        if (i + more >= text.size()) return "invalid UTF-8";
        for (int k = 1; k <= more; ++k) {
            unsigned char d = static_cast<unsigned char>(text[i + k]);
            if ((d & 0xC0) != 0x80) return "invalid UTF-8";
            cp = (cp << 6) | (d & 0x3F);
        }
        i += more;
        bool latin1 = cp >= 0xA1 && cp <= 0xFF && cp != 0xAD;  // letters, accents, punctuation (not the soft hyphen)
        bool typo = cp == 0x2013 || cp == 0x2014 || cp == 0x2018 || cp == 0x2019 || cp == 0x201C || cp == 0x201D ||
                    cp == 0x2026;  // dashes, curly quotes, ellipsis: in the game's own strings
        if (!latin1 && !typo) {
            char buf[16];
            std::snprintf(buf, sizeof buf, "U+%04X", cp);
            return std::string("character the menu font may lack: ") + buf;
        }
    }
    return {};
}

// Lines a word-wrapping field needs for `text` at `perLine` characters (greedy, as the field wraps; newlines break).
inline int WrappedLines(const std::string& text, int perLine) {
    int lines = 0;
    size_t p = 0;
    for (;;) {
        size_t e = text.find('\n', p);
        std::string para = text.substr(p, e == std::string::npos ? std::string::npos : e - p);
        int len = 0;
        ++lines;
        size_t q = 0;
        while (q < para.size()) {
            while (q < para.size() && para[q] == ' ') ++q;
            size_t w = q;
            while (w < para.size() && para[w] != ' ') ++w;
            int wl = static_cast<int>(w - q);
            if (wl == 0) break;
            if (len == 0) {
                len = wl;
            } else if (len + 1 + wl <= perLine) {
                len += 1 + wl;
            } else {
                ++lines;
                len = wl;
            }
            while (len > perLine) {  // a word longer than a line breaks
                ++lines;
                len -= perLine;
            }
            q = w;
        }
        if (e == std::string::npos) break;
        p = e + 1;
    }
    return lines;
}

// Right edge for DS2Fix's text in the inventory panel (m_ItemSelection units). The panel's background shape reaches
// x 452 (SWF), but its ragged frame covers the outer part: in an in-game screenshot (Guillotine, 1.0 px per unit
// measured from the rows) the dark inner area ends near x 423 and the game's own "Level: 19" ends at x 411. Text
// wrapped at the row cell's right edge (433.9) touched the frame ("rises with" on it), so DS2Fix's text ends where
// the level text does: the same inner padding as the panel's left side.
constexpr double kInventoryTextRight = 411;
// The same inset for other panels whose background bounds come from a SWF shape with that frame (the sacrifice panel:
// x 488..1038): the frame's 29 units plus the 12 units of padding.
constexpr double kFrameTextInset = 452 - kInventoryTextRight;  // 41

// Bottom limit for DS2Fix's text in the inventory panel. The background shape ends at y 566 (SWF) but its frame covers
// the lowest ~20 units: in an in-game screenshot (Possessed Double Scythes, 2 px per unit measured from the rows) the
// dark inner area ends near y 546, and the second line of a text placed under five rows (531..566) was cut there.
// 4 units of padding above it.
constexpr double kInventoryTextBottom = 542;
// The same frame strip for other panels from that SWF family (the sacrifice panel, bottom 652): 20 + 4 units.
constexpr double kFrameBottomInset = 566 - kInventoryTextBottom;  // 24

// Width of a text column that starts at x, at most the row cell's width and never past textRight. 0 if no room.
inline double ColumnWidth(double x, double cellWidth, double textRight) {
    double w = std::min(cellWidth, textRight - x);
    return w > 0 ? w : 0;
}

// The inventory panel's text area for up to 4 rows (the free right column, from row 5 at x 201.3 / y 439.4 to
// kInventoryTextRight / kInventoryTextBottom: 209.7 x 102.6 at the row label's font, $MenuFontSmall 14 px, about
// 17.7 px per line). Conservative: 7 px per character on average (measured: about 6 in the Guillotine screenshot).
constexpr int kPanelCharsPerLine = static_cast<int>((kInventoryTextRight - 201.3) / 7);  // 29
constexpr int kPanelLines = 5;       // 102.6 / 17.7 at the full size
constexpr int kPanelLinesSmall = 7;  // 102.6 / (17.7 * 0.75): after the step down to 75 %
constexpr int kPanelCharsPerLineSmall = kPanelCharsPerLine * 4 / 3;  // 38: the same width at 75 %

// Where DS2Fix's text can go in the inventory panel, best first. rows[0..7] = m_ItemStat1..8 (rows 1-4 the left
// column, 5-8 the right; the movie fills them in order; visible = shown, w <= 0 = unreadable).
//   1. The right column's free part (fewer than 8 rows shown): from row 5's top when no right row is shown, else under
//      the lowest shown right row, at row 5's x, up to textRight.
//   2. Under all shown rows, across both columns, up to textRight.
// Both down to textBottom (h <= 0 when there is no room). The caller takes the first the text fits in (stepping the
// font down to 75 %), else the last one with the panel's backing extended under the text.
struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    bool visible = true;
};

struct TextArea {
    Box box;
    bool column = false;  // the right column (else under the rows)
};
inline std::vector<TextArea> InventoryAreas(const Box (&rows)[8], double textRight, double textBottom, double gap) {
    std::vector<TextArea> out;
    double minX = 1e9, maxR = -1e9, bottomAll = -1e9, bottomRight = -1e9;
    int shownRight = 0, shown = 0;
    for (int i = 0; i < 8; ++i) {
        const Box& r = rows[i];
        if (r.w <= 0) continue;
        minX = std::min(minX, r.x);
        maxR = std::max(maxR, r.x + r.w);
        if (!r.visible) continue;
        ++shown;
        bottomAll = std::max(bottomAll, r.y + r.h);
        if (i >= 4) {
            ++shownRight;
            bottomRight = std::max(bottomRight, r.y + r.h);
        }
    }
    const Box& r5 = rows[4];
    if (shownRight < 4 && r5.w > 0) {
        TextArea a;
        a.column = true;
        a.box.x = r5.x;
        a.box.y = shownRight == 0 ? r5.y : bottomRight + gap;
        a.box.w = ColumnWidth(r5.x, r5.w, textRight);
        a.box.h = textBottom - a.box.y;
        if (a.box.w > 0) out.push_back(a);
    }
    if (maxR > minX) {
        TextArea a;
        a.box.x = minX;
        a.box.y = (shown ? bottomAll : rows[0].y) + gap;
        a.box.w = std::min(maxR, textRight) - minX;
        a.box.h = textBottom - a.box.y;
        if (a.box.w > 0) out.push_back(a);
    }
    return out;
}

// ---- Item panels found at run time -----------------------------------------------------------------------------------
// A property row clip (the shared SubHeader component: m_TextField = label, m_SubTextField = value), by path.
struct RowClip {
    std::string path;
    std::string parent;  // the path without its last segment
    bool matches = false;  // its label is one of the rows the game just sent for the highlighted item
};

inline std::string ParentPath(const std::string& path) {
    size_t dot = path.rfind('.');
    return dot == std::string::npos ? std::string() : path.substr(0, dot);
}

// The clip that holds the panel's rows: the parent with the most rows whose label matches the item's rows (ties: the
// one with more rows; then the first seen). "" when no row matches (lists of other SubHeaders, e.g. the merchant's
// category headers, are not the panel).
inline std::string PickRowParent(const std::vector<RowClip>& rows) {
    std::string best;
    int bestMatch = 0, bestCount = 0;
    std::vector<std::string> seen;
    for (const auto& r : rows) {
        if (std::find(seen.begin(), seen.end(), r.parent) != seen.end()) continue;
        seen.push_back(r.parent);
        int match = 0, count = 0;
        for (const auto& s : rows) {
            if (s.parent != r.parent) continue;
            ++count;
            match += s.matches;
        }
        if (match > bestMatch || (match == bestMatch && match > 0 && count > bestCount)) {
            best = r.parent;
            bestMatch = match;
            bestCount = count;
        }
    }
    return bestMatch > 0 ? best : std::string();
}

// Does a row label (as the movie holds it: the key "$Item.Attributes.X" or its translation) name one of the rows sent?
inline bool LabelMatches(const std::string& label, const std::vector<std::string>& sent) {
    if (label.empty()) return false;
    return std::find(sent.begin(), sent.end(), label) != sent.end();
}

// Where the help text goes in a run-time panel: under the lowest shown row (+gap), as wide as all the rows together
// (both columns), down to the panel's bottom (- margin) when it is known and below that point (else 0 height: the
// caller keeps the text's own height). w <= 0 if no row is shown.
inline Box AreaBelowRows(const std::vector<Box>& rows, double panelBottom, double gap, double margin) {
    Box a;
    double minX = 1e9, maxR = -1e9, maxB = -1e9;
    bool any = false;
    for (const auto& r : rows) {
        minX = std::min(minX, r.x);
        maxR = std::max(maxR, r.x + r.w);
        if (r.visible) {
            maxB = std::max(maxB, r.y + r.h);
            any = true;
        }
    }
    if (!any || maxR <= minX) {
        a.w = 0;
        return a;
    }
    a.x = minX;
    a.y = maxB + gap;
    a.w = maxR - minX;
    a.h = panelBottom - margin > a.y ? panelBottom - margin - a.y : 0;
    return a;
}

// Do two boxes overlap (both with a size)?
inline bool Overlap(const Box& a, const Box& b) {
    return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
           b.y < a.y + a.h;
}

// ---- Rarity word and "level too high" after an item's name (Accessibility > Text, [ItemPanel])
// The item's rarity as the list entry builder sets the entry's `rarity` (item+0x308, else its description's Rarity;
// index into RarityLevels): 0..3 are the loot tiers the item generator calls Common, Enchanted, Rare and Elite
// (shown as Uncommon and Epic for tiers 1 and 3: the players' words, user's choice 2026-12-09)
// (LevelRange_Rarity_* in scripts.obsp), 4 the legendaries (Rarity = 4 in every legendary's data), 5 the possessed
// weapons (their RarityLevels[5] carries the "Possessed" pickup title). nullptr for anything else.
inline const char* RarityWord(int rarity) {
    static const char* const kWords[] = {"Common", "Uncommon", "Rare", "Epic", "Legendary", "Possessed"};
    return rarity >= 0 && rarity < 6 ? kWords[rarity] : nullptr;
}

// Whether an item's container (the list entry's `container`: the item description's Container in scripts.obsp) is one
// whose items have a rarity worth naming: weapons, armor and talismans. Gear (Redemption, Deathgrip, Soul Splitter,
// ...) is equipment too but always rarity 0 ("Common" on them: 2026-12-06 session); consumables, quest items: no.
inline bool RarityContainer(const char* container) {
    if (!container) return false;
    static const char* const kNames[] = {"PrimaryWeapon", "SecondaryWeapon", "BodyArmor", "Boot",
                                         "Gauntlet",      "Shoulder",        "Talisman"};
    for (const char* n : kNames) {
        size_t i = 0;
        while (n[i] && container[i] && std::tolower(static_cast<unsigned char>(n[i])) ==
                                           std::tolower(static_cast<unsigned char>(container[i])))
            ++i;
        if (!n[i] && !container[i]) return true;
    }
    return false;
}

// "Level too high": the item needs a level (> 0) above Death's; Death's level unknown (<= 0) marks nothing.
inline bool LevelTooHigh(double required, int deathLevel) { return deathLevel > 0 && required > 0 && required > deathLevel; }

// The game names some items after their rarity ("Possessed Double Scythes"): with the rarity word after the name the
// word in front is dropped ("Double Scythes (Possessed)"). Only the same word as the tag (any case), as a whole word
// followed by a space, with something left after it; `rarity` < 0 or an unknown one: the name as it is. Never for a
// name the player gave (the caller passes no rarity then).
inline std::string DropRarityPrefix(const std::string& name, int rarity) {
    const char* w = RarityWord(rarity);
    if (!w) return name;
    size_t n = std::strlen(w);
    if (name.size() <= n + 1 || name[n] != ' ') return name;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(name[i])) != std::tolower(static_cast<unsigned char>(w[i])))
            return name;
    size_t rest = name.find_first_not_of(' ', n);
    return rest == std::string::npos ? name : name.substr(rest);
}

// The name with the tags in parentheses: "Mace of Ruin (Legendary, level too high)". `rarity` < 0: no rarity word;
// tooHigh: the level marker. A name that already ends in the same tags (an entry built twice) is returned unchanged.
inline std::string NameWithTags(const std::string& name, int rarity, bool tooHigh) {
    std::string tags;
    if (const char* w = RarityWord(rarity)) tags = w;
    if (tooHigh) tags += std::string(tags.empty() ? "" : ", ") + "level too high";
    if (tags.empty() || name.empty()) return name;
    std::string suffix = " (" + tags + ")";
    if (name.size() >= suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
        return name;
    return name + suffix;
}

// A name with its tags is longer than the game's name fields were made for (the inventory header: 379 units at size
// 24, the sacrifice screen's 333): the font size that makes `textWidth` (measured at `base`) fit into `room`, rounded
// down to a whole size, at least kMinFitScale x base (a shorter text would clip a little rather than be unreadable).
// `base` when it fits or nothing can be measured.
constexpr double kMinFitScale = 0.6;
inline double FitSize(double base, double textWidth, double room) {
    if (base <= 0 || textWidth <= 0 || room <= 0 || textWidth <= room) return base;
    double size = std::floor(base * room / textWidth);
    double low = std::ceil(base * kMinFitScale);
    return size < low ? low : size;
}

// ---- Possessed names in the possessed red (F2 Dev > Testing "Possessed names in red")
// The game colours item names from ActorGlobals.ItemNameRarityColors (scripts.obsp): possessed (index 5) is
// (1.0, 0.89, 0.63), next to legendary's (0.93, 0.89, 0.49), so both read as the same cream gold. The red of a
// possessed item is its ItemEdgeRarityColors[5] = (1.5, 0.25, 0.25) (the outline of the item on the ground), clamped
// to 1 and written as the game writes a name colour (0x%02x%02x%02x of value x 255, truncated): "0xff3f3f".
inline std::string NameColour(double r, double g, double b) {
    auto c = [](double v) { return static_cast<int>((v < 0 ? 0 : v > 1 ? 1 : v) * 255.0f); };
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%02x%02x%02x", c(r), c(g), c(b));
    return buf;
}
inline std::string PossessedNameColour() { return NameColour(1.5, 0.25, 0.25); }
// The colour a list entry's name gets: the possessed red for rarity 5 with the switch on, else "" (the game's).
inline std::string EntryNameColour(int rarity, bool redOn) { return redOn && rarity == 5 ? PossessedNameColour() : ""; }

}  // namespace itemhelplogic
