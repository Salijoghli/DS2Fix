#pragma once
// Pure helpers for fixes/itemhelp.cpp (no game access; unit tested in tests/test_itemhelp.cpp):
//   - items that keep scaling with Death's level (the generated class list, fixes/scalingitems_list.h) and the line
//     DS2Fix adds for them;
//   - joining the help paragraphs (special ability, scaling);
//   - for item panels found at run time (merchant and other screens whose movie DS2Fix has no dump of): which clip
//     holds the property rows, and where the help text goes under them.
#include <algorithm>
#include <cctype>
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
inline const char* ScalingNote(bool onLevelUp) {
    return onLevelUp ? "(also at every level up)." : "(updated on every load).";
}

// The plain line: "Scales with Death's level (updated on every load)."
inline std::string ScalingText(bool onLevelUp) { return std::string(kScalingLabel) + " " + ScalingNote(onLevelUp); }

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

// "<label>Scales with Death's level</label> (updated on every load)."
inline std::string ScalingParagraph(bool onLevelUp) {
    return Font(kLabel, Escape(kScalingLabel)) + " " + Colorize(ScalingNote(onLevelUp));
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

// The inventory panel's text area for up to 4 rows (the free right column, measured in game: 232.6 x 120.6 at the
// row label's font, $MenuFontSmall 14 px, about 17.7 px per line). Conservative: 7 px per character on average.
constexpr int kPanelCharsPerLine = 232 / 7;  // 33
constexpr int kPanelLines = 6;               // 120.6 / 17.7, rounded down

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

struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    bool visible = true;
};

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

}  // namespace itemhelplogic
