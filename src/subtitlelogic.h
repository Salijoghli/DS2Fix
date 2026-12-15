#pragma once
// Subtitle size, background box and speaker names (fixes/subtitles.cpp): the layout maths and the speaker table. Pure,
// unit tested (tests/test_subtitles.cpp).
//
// The subtitles are the movie ui_Subtitles (SWF "subtitles", stage 1280 x 150; decompiled AS in <dumps>\as2\subtitles,
// docs/development.md "How the subtitle options work"): _root.subtitleText (sprite 8, at (144.95, 33.8), scale 1.0 x
// 0.9577) holds allTxt (fades in / out on the turnon / turnoff labels) > mainTxt > txtFld, a multi-line, word-wrapping,
// centred html text field ($MenuFontMedium 22 px, #CCCCCC, a drop shadow). Its box, in subtitleText units, is x 0..1000
// and y 8.7..112.45; the text starts 2 px inside it. The movie's own background clip `bg` (sprite 3) has no shapes in
// this build, so the game's showBG draws nothing. The AS also writes txt1..txt16 (outline copies); this SWF has none.
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace subtitlelogic {
// The movie's stage and its text box (SWF constants, see above).
constexpr double kStageW = 1280, kStageH = 150;
constexpr double kClipX = 144.95, kClipY = 33.8, kClipXScale = 0.99998, kClipYScale = 0.9577;
constexpr double kBoxW = 1000, kBoxTop = 8.7, kBoxH = 103.75;  // in subtitleText units; the box's left edge is at 0
constexpr double kGutter = 2;                                   // the text field's inner margin
constexpr double kMargin = 6;                                   // kept free inside the visible area (stage units)

struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
    double w() const { return r - l; }
    double h() const { return b - t; }
};

// The visible part of the movie (Stage.visibleRect when readable, else the stage).
inline Rect Visible(bool known, double x, double y, double w, double h) {
    if (!known || w <= 0 || h <= 0) return {0, 0, kStageW, kStageH};
    return {x, y, x + w, y + h};
}

// The part of the visible area that is on the screen: the subtitle movie's viewport (vpL, vpT, vpW x vpH pixels,
// showing `vis`) can reach past the back buffer (bufW x bufH): at 2560x1440 it runs from y ~1192 to ~1491, so a block
// that fit Stage.visibleRect still lost its last line below the screen (session 2026-12-08-4, size 200 %).
inline Rect OnScreen(const Rect& vis, double vpL, double vpT, double vpW, double vpH, double bufW, double bufH) {
    if (vis.w() <= 0 || vis.h() <= 0 || vpW <= 0 || vpH <= 0 || bufW <= 0 || bufH <= 0) return vis;
    double kx = vis.w() / vpW, ky = vis.h() / vpH;  // stage units per pixel
    Rect r{std::max(vis.l, vis.l + (0 - vpL) * kx), std::max(vis.t, vis.t + (0 - vpT) * ky),
           std::min(vis.r, vis.l + (bufW - vpL) * kx), std::min(vis.b, vis.t + (bufH - vpT) * ky)};
    return r.w() > 0 && r.h() > 0 ? r : vis;
}

// The field width (subtitleText units) for size factor k: the game's 1000, narrower when k times it wouldn't fit the
// visible width, so a larger text wraps into more lines instead of running off the screen.
inline double FieldWidth(const Rect& vis, double k) {
    double room = (vis.w() - 2 * kMargin) / (k * kClipXScale);
    return std::clamp(room, 100.0, kBoxW);
}

struct Placement {
    double k = 1;          // size factor used (the asked one, or smaller when the text doesn't fit the height)
    double x = 0, y = 0;   // subtitleText's _x / _y
    double xscale = 100, yscale = 100;  // its _xscale / _yscale
    double fieldW = kBoxW;  // txtFld._width
    double fieldH = kBoxH;  // txtFld._height (tall enough for every line)
    Rect text;              // where the text block is drawn (stage units)
};

// Places the subtitle for size factor `k` (1 = the game's) and a text `textH` tall (txtFld.textHeight, field units, at
// the width FieldWidth gave): centred, the first line where the game puts it while the block fits, else moved up so
// its bottom stays inside the visible area; when even that doesn't fit, k is lowered until it does (never below 1).
// At k = 1 with a text the game's box holds, everything is exactly the game's.
inline Placement Place(const Rect& vis, double k, double fieldW, double textH) {
    Placement p;
    k = std::max(1.0, k);
    double room = vis.h() - 2 * kMargin;
    double blockUnits = textH + 2 * kGutter;
    if (blockUnits * k * kClipYScale > room && k > 1) k = std::max(1.0, room / (blockUnits * kClipYScale));
    p.k = k;
    p.fieldW = fieldW;
    p.fieldH = std::max(kBoxH, textH + 2 * kGutter + 4);
    p.xscale = 100 * k * kClipXScale;
    p.yscale = 100 * k * kClipYScale;
    double w = fieldW * k * kClipXScale;
    double cx = k == 1 && fieldW >= kBoxW ? kClipX + kBoxW * kClipXScale / 2 : (vis.l + vis.r) / 2;
    p.x = cx - w / 2;
    // The game's first line: its top at kClipY + (kBoxTop + kGutter) * kClipYScale.
    double top = kClipY + (kBoxTop + kGutter) * kClipYScale;
    double h = textH * k * kClipYScale;
    top = std::min(top, vis.b - kMargin - h);
    top = std::max(top, vis.t + kMargin);
    p.y = top - (kBoxTop + kGutter) * k * kClipYScale;
    p.text = {cx - w / 2, top, cx + w / 2, top + h};
    return p;
}

// The background box around a text block of `textW` x `textH` (field units, centred in a field `fieldW` wide), in the
// units of the clip the field's box is drawn in (allTxt: the box's left edge at `boxL`, its top at `boxT`). `pad` around.
inline Rect BackgroundBox(double fieldW, double textW, double textH, double boxL, double boxT, double pad) {
    double cx = boxL + fieldW / 2;
    double half = std::min(fieldW, textW + 2 * kGutter) / 2 + pad;
    return {cx - half, boxT + kGutter - pad, cx + half, boxT + kGutter + textH + pad};
}

// ---- Where the line is on screen (fixes/hud.cpp keeps the button prompts off it)
// One clip's transform in its parent (_x, _y, _xscale, _yscale).
struct Xform {
    double x = 0, y = 0, sx = 100, sy = 100;
};

// The text of a line on the movie's stage: the field (`fieldW` wide, its text `textW` x `textH`, centred, kGutter
// inside its box) through its clips' transforms, `chain` innermost first (txtFld, mainTxt, allTxt, subtitleText).
inline Rect TextOnStage(const Xform* chain, int n, double fieldW, double textW, double textH) {
    double half = std::min(fieldW, textW + 2 * kGutter) / 2;
    double l = fieldW / 2 - half, r = fieldW / 2 + half, t = 0, b = textH + 2 * kGutter;
    for (int i = 0; i < n; ++i) {
        const Xform& c = chain[i];
        double kx = c.sx / 100, ky = c.sy / 100;
        double l2 = c.x + kx * l, r2 = c.x + kx * r, t2 = c.y + ky * t, b2 = c.y + ky * b;
        l = std::min(l2, r2), r = std::max(l2, r2), t = std::min(t2, b2), b = std::max(t2, b2);
    }
    return {l, t, r, b};
}

// A stage rect in pixels: the visible area `vis` (Stage.visibleRect) is what the movie shows in its viewport.
inline Rect StageToPixels(const Rect& r, const Rect& vis, double vpL, double vpT, double vpW, double vpH) {
    if (vis.w() <= 0 || vis.h() <= 0) return {};
    double kx = vpW / vis.w(), ky = vpH / vis.h();
    return {vpL + (r.l - vis.l) * kx, vpT + (r.t - vis.t) * ky, vpL + (r.r - vis.l) * kx, vpT + (r.b - vis.t) * ky};
}

// ---- Speaker names
// A dialogue line's voice event is named after the line ("vo_z1_mq1_dlg04_line02_maker_eld", "vo_z1_mq1_pri_death_03",
// "Vo_Cut_9a_Death_02", "vo_greet_uriel_01_b"): the speaker is the name's last part, before an optional take number
// and variant letter. The table covers every speaker part of the game's voice events (scripts.obsp) that belongs to one
// character; anything else gets no name. `key` is the game's own text key for the name (the NPC's `Label` in its
// description, e.g. the Maker warrior's `$Character.Thane.Name`, or a boss's `BossTitle`, the boss bar's name): when
// the game translates it, that text is shown (the player's language); `name` is the English name used when it doesn't.
// An entry without a name marks a bark the game gives to two characters (`shared`: the Mad Smith reuses Thane's shop
// lines, the Hunter Absalom's fight lines): each of the two is placed in its own worlds only (worlds.bin), so the world
// Death is in tells which one speaks (kSharedWorlds, SpeakerIn); elsewhere no name.
// docs/development.md, "How the subtitle options work", lists the evidence for each name.
struct Speaker {
    const char* token;  // the event name's part (lower case)
    const char* name;   // shown (English); nullptr: no name
    const char* key;    // the game's text key for the name, nullptr if it has none
    const char* shared = nullptr;  // a bark two characters share: the group in kSharedWorlds
};
inline constexpr Speaker kSpeakers[] = {
    {"death", "Death", nullptr},
    {"deathbod", "Death", nullptr},
    {"ostegoth", "Ostegoth", "$Merchant.Ostegoth.Name"},
    {"vulgrim", "Vulgrim", "$Merchant.Vulgrim.Name"},
    {"uriel", "Uriel", "$Merchant.UrielDLC90.Name"},
    {"crowfather", "Crowfather", "$Boss.Z0_Crowfather.Name"},
    {"crow_father", "Crowfather", "$Boss.Z0_Crowfather.Name"},
    {"maker_eld", "Eideard", nullptr},
    {"elder", "Eideard", nullptr},
    {"maker_elder", "Eideard", nullptr},
    {"maker_sha", "Muria", "$Merchant.Muria.Name"},
    {"bag_full_sha", "Muria", "$Merchant.Muria.Name"},  // in her sound list beside vo_bag_full_maker_sha
    {"forge_sis", "Alya", "$Merchant.Alya.Name"},
    {"forge_sister", "Alya", "$Merchant.Alya.Name"},
    {"forge_bro", "Valus", nullptr},
    {"forge_brother", "Valus", nullptr},
    {"maker_war", "Thane", "$Character.Thane.Name"},
    {"maker_warrior", "Thane", "$Character.Thane.Name"},
    {"warrior", "Thane", "$Character.Thane.Name"},
    {"player_maker", "Thane", "$Character.Thane.Name"},  // his Emotes (vo_player_maker_01_a ...)
    {"attention_warrior", nullptr, nullptr, "thane_madsmith"},  // also the Mad Smith's
    {"no_info_warrior", nullptr, nullptr, "thane_madsmith"},
    {"buy_maker_warrior", nullptr, nullptr, "thane_madsmith"},
    {"buy_upgrade_maker_warrior", nullptr, nullptr, "thane_madsmith"},
    {"maker_you", "Karn", "$UI.Karn"},
    {"youngin", "Karn", "$UI.Karn"},
    {"youning", "Karn", "$UI.Karn"},
    {"angel_guard", "Nathaniel", "$Merchant.Nathaniel.Name"},
    {"blade_mas", "Draven", "$Merchant.Draven.Name"},
    {"blade_master", "Draven", "$Merchant.Draven.Name"},
    {"crunch", "Blackroot", "$Creature.Blackroot.Name"},
    {"mad_smith", "Mad Smith", "$Creature.MadSmith.Name"},
    {"hunter", "Hunter", "$Creature.Hunter.Name"},
    {"crucible_champion", "Kargon", "$Creature.Kargon.Name"},
    {"defeat_champion", "Kargon", "$Creature.Kargon.Name"},
    {"complete_stage", "Kargon", "$Creature.Kargon.Name"},
    {"archon", "Archon", "$Boss.Z3_AO_Archon.Name"},
    {"scribe", "Scribe", "$Boss.Z3_LD_Scribe.Name"},
    {"samael", "Samael", "$Boss.Z4_LD_Samael.Name"},
    {"phariseer", "Phariseer", "$Boss.Z2_MD2_DeadLord.Name"},
    {"judicator", "Judicator", "$Boss.Z2_MD3_DeadLord.Name"},
    {"absalom", "Absalom", "$Boss.Z5_WS_Absolom.Name"},
    {"combat_absalom", nullptr, nullptr, "absalom_hunter"},  // also the Hunter's
    {"low_health_absalom", nullptr, nullptr, "absalom_hunter"},
    {"player_death_absalom", nullptr, nullptr, "absalom_hunter"},
    {"player_ko_absalom", nullptr, nullptr, "absalom_hunter"},
    {"reaper_form_absalom", nullptr, nullptr, "absalom_hunter"},
    // Bosses' fight barks, each in one boss's description only; the key is its BossTitle (the boss bar's name).
    {"wicked_killington", "Wicked K", "$Creature.WickedKillington.Name"},
    {"belial", "Belial", "$Creature.Belial.Name"},
    {"ghorn", "Ghorn", "$Boss.Z1_SD2_ConstructChampionGhorn.Name"},
    {"construct_boss", "The Guardian", "$Boss.Z1_OS3_ConstructBoss.Name"},
    {"cotd_boss", "The Wailing Host", "$Boss.Z2_LD_WailingHost.Name"},
    {"dragon", "Ice Dragon", "$CreatureDLC.IceDragon"},
    {"lilith", "Lilith", nullptr},
    {"chancellor", "Chancellor", nullptr},
    {"dead_king", "Dead King", nullptr},
    {"throne_gua", "Throne Guard", nullptr},
    {"throne_guard_1", "Throne Guard", nullptr},
    {"throne_guard_2", "Throne Guard", nullptr},
    {"sleep_war", "Warden", nullptr},
    {"sleeping_war", "Warden", nullptr},
    {"sleeping_warden", "Warden", nullptr},
    {"shattered_con", "Shattered Guardian", nullptr},
    {"forge", "Forge", nullptr},
};

inline std::string Lower(std::string_view s) {
    std::string o(s);
    for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

// Whether a sound event is a voice line ("vo_..." or "Play_vo_...").
inline bool IsVoice(std::string_view event) {
    std::string e = Lower(event);
    return e.rfind("vo_", 0) == 0 || e.find("_vo_") != std::string::npos;
}

// The table entry for a token, nullptr if none.
inline const Speaker* ByToken(std::string_view token) {
    for (auto& s : kSpeakers)
        if (token == s.token) return &s;
    return nullptr;
}

// Events named after the speaker at the front, not the end: Vulgrim's lines about the bosses and relics
// ("vo_vulgrim_samael_01", "Vo_Vulgrim_Artifact_Return_02": one list of his), the Crucible's Kargon and Wicked K lines
// ("CR_kargon_vo_prize" in the Crucible's talk script, "CR_Killington_VO_TeaTime" with the wicked_k classes).
struct SpeakerPrefix {
    const char* prefix;  // lower case
    const char* token;   // its kSpeakers entry
};
inline constexpr SpeakerPrefix kPrefixes[] = {
    {"vo_vulgrim_", "vulgrim"},
    {"cr_kargon_vo_", "crucible_champion"},
    {"cr_killington_vo_", "wicked_killington"},
};

// Where each of two characters who share barks is placed (worlds.bin; the world's script name, as WhereNow gives it):
// the Hunter only in the Demon Lord Belial DLC's world, Absalom in World (his scenes), Z5_World (his fight) and Z7_World
// (the Crucible's floor 100); the Mad Smith only in the Abyssal Forge DLC's world, Thane only in World.
struct SharedWorld {
    const char* group;
    const char* world;
    const char* token;  // the kSpeakers entry who speaks there
};
inline constexpr SharedWorld kSharedWorlds[] = {
    {"absalom_hunter", "DLC3_World", "hunter"},
    {"absalom_hunter", "World", "absalom"},
    {"absalom_hunter", "Z5_World", "absalom"},
    {"absalom_hunter", "Z7_World", "absalom"},
    {"thane_madsmith", "DLC2_World", "mad_smith"},
    {"thane_madsmith", "World", "warrior"},
};

// The table entry for a voice event's speaker part, nullptr if none matches.
inline const Speaker* FindSpeaker(std::string_view event) {
    if (!IsVoice(event)) return nullptr;
    std::string e = Lower(event);
    for (auto& p : kPrefixes)
        if (e.rfind(p.prefix, 0) == 0) return ByToken(p.token);
    // Strip the variant letters ("_b", "_ap") and the take number ("_03") at the end.
    auto stripTail = [&](bool digits) {
        size_t u = e.rfind('_');
        if (u == std::string::npos || u + 1 >= e.size()) return false;
        std::string_view tail(e.c_str() + u + 1);
        bool ok = tail.size() <= (digits ? 3 : 2);
        for (char c : tail) ok = ok && (digits ? std::isdigit(static_cast<unsigned char>(c)) != 0 : std::isalpha(static_cast<unsigned char>(c)) != 0);
        if (ok) e.resize(u);
        return ok;
    };
    stripTail(false);
    if (!stripTail(true)) {  // a take number with a letter on it ("Vo_Cut_03_Death_10a")
        size_t u = e.rfind('_');
        size_t n = u == std::string::npos ? 0 : e.size() - u - 1;
        if (n >= 2 && n <= 4 && std::isalpha(static_cast<unsigned char>(e.back())) &&
            std::all_of(e.begin() + static_cast<std::ptrdiff_t>(u) + 1, e.end() - 1,
                        [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
            e.resize(u);
    }
    const Speaker* best = nullptr;
    size_t bestLen = 0;
    for (auto& s : kSpeakers) {
        std::string_view t(s.token);
        if (e.size() <= t.size() || e.compare(e.size() - t.size(), t.size(), t) != 0) continue;
        if (e[e.size() - t.size() - 1] != '_') continue;  // a whole part ("_death"), not "...xdeath"
        if (t.size() > bestLen) best = &s, bestLen = t.size();
    }
    return best;
}

// The speaker's (English) name for a voice event, nullptr if not known.
inline const char* SpeakerOf(std::string_view event) {
    const Speaker* s = FindSpeaker(event);
    return s ? s->name : nullptr;
}

inline bool SameText(std::string_view a, std::string_view b) {
    return a.size() == b.size() && Lower(a) == Lower(b);
}

// The entry for a voice event's speaker with Death in `world` (script name, "" not known): a bark two characters share
// is the one placed in that world (kSharedWorlds); nullptr when none is (or the world isn't known).
inline const Speaker* SpeakerIn(std::string_view event, std::string_view world) {
    const Speaker* s = FindSpeaker(event);
    if (!s || !s->shared) return s;
    for (auto& w : kSharedWorlds)
        if (std::string_view(w.group) == s->shared && SameText(w.world, world)) return ByToken(w.token);
    return nullptr;
}

// Whether a voice event is a scripted dialogue line ("..._dlg12_line02_maker_war", "..._line02a_..."), not one of the
// generic events the game posts around a line ("VO_Maker_Warrior_Start", "..._End", lip sync and animation markers).
inline bool IsLineEvent(std::string_view event) {
    std::string e = Lower(event);
    for (size_t at = e.find("_line"); at != std::string::npos; at = e.find("_line", at + 1))
        if (at + 5 < e.size() && std::isdigit(static_cast<unsigned char>(e[at + 5]))) return true;
    return false;
}

// A posted voice event (the newest few are kept).
struct VoiceEvent {
    std::string_view name;
    uint64_t ms = 0;   // when posted
    uint64_t seq = 0;  // post counter (1, 2, ...)
};

// Which of the voice events posted for a subtitle line gives its speaker: of the events not used yet (seq > consumed)
// posted at or after `fromMs`, a dialogue line event first, else one whose speaker is known, else the newest; among
// equals the newest. -1 if none. The game posts its start / end markers right after (and around) the line's own event.
inline int PickVoice(const VoiceEvent* events, size_t n, uint64_t consumed, uint64_t fromMs) {
    int best = -1, bestRank = -1;
    uint64_t bestSeq = 0;
    for (size_t i = 0; i < n; ++i) {
        const VoiceEvent& v = events[i];
        if (v.seq == 0 || v.seq <= consumed || v.ms < fromMs) continue;
        int rank = IsLineEvent(v.name) ? 2 : SpeakerOf(v.name) ? 1 : 0;
        if (rank > bestRank || (rank == bestRank && v.seq > bestSeq))
            best = static_cast<int>(i), bestRank = rank, bestSeq = v.seq;
    }
    return best;
}

// The subtitle's html with "<name>: " in front of its first word, inside its opening paragraph / font tags (so the name
// takes the line's font and stays on its first line), the name in `rgb`. Empty `name`: unchanged.
inline std::string WithSpeaker(const std::string& html, const std::string& name, unsigned rgb) {
    if (name.empty()) return html;
    size_t at = 0;
    while (at < html.size() && html[at] == '<') {
        size_t close = html.find('>', at);
        if (close == std::string::npos) break;
        if (at + 1 < html.size() && html[at + 1] == '/') break;  // a closing tag: the text is empty here
        at = close + 1;
    }
    char col[16];
    std::snprintf(col, sizeof col, "#%06X", rgb & 0xFFFFFF);
    std::string esc;
    for (char c : name) esc += c == '<' ? std::string("&lt;") : c == '>' ? std::string("&gt;") : c == '&' ? std::string("&amp;") : std::string(1, c);
    return html.substr(0, at) + "<font color=\"" + col + "\">" + esc + ":</font> " + html.substr(at);
}

// The game's dark shade over the bottom of the screen while a subtitle is up: the HUD control "CutsceneShadow" (a
// _UIControl drawing the material ui_tutorial_gradient), faded in and out by the DSSubtitles script's displayText.
// [Subtitles] HideShade keeps its visible flag (UIElement +0xF8 bit 0) cleared; once the setting is off, the flag
// DS2Fix cleared is given back. `weHid` = DS2Fix cleared it. Returns the flags to keep and whether to write them.
struct ShadeStep {
    uint32_t flags;
    bool weHid;
    bool write;
};
inline ShadeStep Shade(uint32_t flags, bool hide, bool weHid) {
    const bool visible = (flags & 1u) != 0;
    if (hide) return visible ? ShadeStep{flags & ~1u, true, true} : ShadeStep{flags, weHid, false};
    if (weHid && !visible) return {flags | 1u, false, true};
    return {flags, false, false};
}

// Whether plain subtitle text already starts with a speaker name ("Name: ").
inline bool HasSpeaker(std::string_view text, std::string_view name) {
    return !name.empty() && text.size() > name.size() + 1 && text.substr(0, name.size()) == name &&
           text[name.size()] == ':';
}
}  // namespace subtitlelogic
