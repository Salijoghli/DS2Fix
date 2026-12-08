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
// and variant letter. Only speakers DS2Fix is sure of are listed; anything else gets no name.
struct Speaker {
    const char* token;  // the event name's part (lower case)
    const char* name;   // shown
};
inline constexpr Speaker kSpeakers[] = {
    {"death", "Death"},         {"ostegoth", "Ostegoth"},     {"vulgrim", "Vulgrim"},
    {"uriel", "Uriel"},         {"crowfather", "Crowfather"}, {"crow_father", "Crowfather"},
    {"maker_eld", "Eideard"},   {"elder", "Eideard"},         {"maker_sha", "Muria"},
    {"forge_sis", "Alya"},      {"forge_sister", "Alya"},     {"forge_bro", "Valus"},
    {"forge_brother", "Valus"}, {"lilith", "Lilith"},         {"absalom", "Absalom"},
    {"archon", "Archon"},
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

// The speaker's name for a voice event, nullptr if not known.
inline const char* SpeakerOf(std::string_view event) {
    if (!IsVoice(event)) return nullptr;
    std::string e = Lower(event);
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
    stripTail(true);
    const Speaker* best = nullptr;
    size_t bestLen = 0;
    for (auto& s : kSpeakers) {
        std::string_view t(s.token);
        if (e.size() <= t.size() || e.compare(e.size() - t.size(), t.size(), t) != 0) continue;
        if (e[e.size() - t.size() - 1] != '_') continue;  // a whole part ("_death"), not "...xdeath"
        if (t.size() > bestLen) best = &s, bestLen = t.size();
    }
    return best ? best->name : nullptr;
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

// Whether plain subtitle text already starts with a speaker name ("Name: ").
inline bool HasSpeaker(std::string_view text, std::string_view name) {
    return !name.empty() && text.size() > name.size() + 1 && text.substr(0, name.size()) == name &&
           text[name.size()] == ':';
}
}  // namespace subtitlelogic
