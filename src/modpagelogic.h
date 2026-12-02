#pragma once
// Layout of the native Mod Settings page (src/menu/modpage.cpp): which column each row and section heading goes to,
// where the columns and the help box sit on the visible part of the screen,
// scrolling, and a check that everything shown is on screen and that nothing overlaps.
// Pure, unit tested (tests/test_modpage.cpp: the registry's tabs at 16:9, 16:10, 21:9 and 4:3, the movie shown whole
// or cropped); the page's test mode (ModMenuTest) runs the same check on the rects it reads back from the movie.
//
// Units: the Options movie's stage (CharacterMenu_Options, 1280 x 720; m_PageMC sits at 0,0 on it). The movie's own
// positions come from the SWF (sprite 69 = the Game pane, copied once per tab) and are constants here. The page must
// not read them back from its copies while it builds them: there a fresh duplicateMovieClip copy read _x / _y as 0
// (v0.6.0: the rows were put 203 px right of their headings, the third column ran off the screen, and the help box,
// placed relative to the pane, landed 320 / 419 px too far right and down).

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace modpagelogic {
constexpr double kStageW = 1280, kStageH = 720;
// The Game pane in m_PageMC and, in the pane, its rows' x and its Header's (the tab title, copied for the headings).
constexpr double kPaneX = 320, kPaneY = 419, kRowX = -203, kHeadingX = -212.5;
// The list area: from under the tab icons (y 189..253) to just above the button bar (its backing starts at y 610).
constexpr double kListTop = kPaneY - 160, kListBottom = kPaneY + 190;

enum class Kind { Heading, Toggle, Slider };

struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
    double w() const { return r - l; }
    double h() const { return b - t; }
};
inline Rect Offset(const Rect& a, double x, double y) { return {a.l + x, a.t + y, a.r + x, a.b + y}; }
inline bool Inside(const Rect& a, const Rect& in, double tol = 0.5) {
    return a.l >= in.l - tol && a.r <= in.r + tol && a.t >= in.t - tol && a.b <= in.b + tol;
}
inline bool Overlap(const Rect& a, const Rect& b, double tol = 0.5) {
    return a.l < b.r - tol && b.l < a.r - tol && a.t < b.b - tol && b.t < a.b - tol;
}
inline std::string Str(const Rect& a) { return std::format("x {:.0f}..{:.0f} y {:.0f}..{:.0f}", a.l, a.r, a.t, a.b); }

// Rows and headings line up in their column: every row's dark body (checkbox, slider, choice, key or button row) has
// the same left and right edge, and a heading's text starts at that left edge. Measured on in-game screenshots at
// 1280 x 720 and 2560 x 1440 (stage units, relative to the clip): a checkbox row's body is x 2..302, y 0..28 (the
// ClickableSubHeader backing, without its ragged edge), a slider row's x 1..314, y -7..41 (with the label above the
// bar; its pointed ends reach x -22..339 at mid-height), a heading's text starts 2.5 right of its clip. So checkbox
// rows are stretched to the slider body's width (_xscale kToggleScale: CLIK's scaled Constraints keep the label
// unstretched) and every clip is placed so that its body starts at the column's body edge.
constexpr Rect kToggleBody{2, 0, 302, 28}, kSliderBody{1, -7, 314, 41};
constexpr double kToggleScale = (kSliderBody.r - kSliderBody.l) / (kToggleBody.r - kToggleBody.l);
constexpr double kBodyL = kSliderBody.l, kBodyR = kSliderBody.r;  // relative to the column's x
constexpr double kHeadingTextX = 2.5, kHeadingH = 30;
// A heading text's width when the movie can't be asked (the probe reads textField.textWidth): an estimate.
inline double HeadingTextW(size_t chars) { return 12.0 * static_cast<double>(chars) + 4; }
// The visible box relative to the clip (checkbox rows: with their stretch).
inline Rect BoxOf(Kind k, double textW = 0) {
    switch (k) {
        case Kind::Heading: return {kHeadingTextX, 0, kHeadingTextX + textW, kHeadingH};
        case Kind::Slider: return kSliderBody;
        default: return {kToggleBody.l * kToggleScale, kToggleBody.t, kToggleBody.r * kToggleScale, kToggleBody.b};
    }
}
inline double ClipOffset(Kind k) { return -BoxOf(k).t; }  // the clip's y below its box's top
// The clip's x relative to the column's x (the column's x = where a slider row's clip sits).
inline double ClipDX(Kind k) { return kBodyL - BoxOf(k).l; }
inline double ClipScale(Kind k) { return k == Kind::Toggle ? kToggleScale : 1; }

// Columns, relative to a column's x: everything a row draws (a slider's pointed ends x -22..339) and the scroll
// indicator right of the last column. Columns kPitch apart, closer (down to kMinPitch: a slider row and a small gap)
// when the visible width needs it.
constexpr double kArtL = -22, kArtR = 339;
constexpr double kColLeft = kArtL, kBarDX = 343, kBarW = 5, kColRight = kBarDX + kBarW;
constexpr double kPitch = 385, kMinPitch = kArtR - kArtL + 6;
constexpr int kMaxCols = 3;
constexpr double kMargin = 16;  // kept from the edges of the visible stage
// The help box right of the tab icons (the title backing ends at x 571, the header text at y 120; the help box may
// start higher where it is clear of both), down to just above the list.
constexpr double kHelpX = 600, kHelpTop = 110, kHelpMinW = 300, kHelpMinH = 60, kHelpGap = 8;

// The visible part of the stage: Stage.visibleRect (movie units) clipped to the stage (outside it the page has no
// backdrop); the whole stage if the movie doesn't tell.
inline Rect VisibleStage(bool known, double vx, double vy, double vw, double vh) {
    Rect s{0, 0, kStageW, kStageH};
    if (!known || vw <= 0 || vh <= 0) return s;
    Rect v{std::max(s.l, vx), std::max(s.t, vy), std::min(s.r, vx + vw), std::min(s.b, vy + vh)};
    return v.w() > 0 && v.h() > 0 ? v : s;
}

// Stage.visibleRect of a w x h screen for the movie shown whole (showAll: letterboxed, the visible rect larger than the
// stage) or filling the screen (noBorder: the stage cropped). For the tests and the log.
inline Rect ScreenVisibleRect(double w, double h, bool cropped) {
    double s = cropped ? std::max(w / kStageW, h / kStageH) : std::min(w / kStageW, h / kStageH);
    double vw = w / s, vh = h / s;
    return {(kStageW - vw) / 2, (kStageH - vh) / 2, (kStageW + vw) / 2, (kStageH + vh) / 2};
}

struct Area {
    Rect vis{0, 0, kStageW, kStageH};  // the visible stage
    double x0 = kPaneX + kRowX;        // stage x of the first column's rows
    double pitch = kPitch;
    int cols = kMaxCols;               // columns that fit side by side
    double top = kListTop, bottom = kListBottom;
    bool help = false;
    Rect helpBox;
    double ColX(int c) const { return x0 + c * pitch; }
    double Room() const { return bottom - top; }
    Rect List() const { return {x0 + kColLeft, top, ColX(cols - 1) + kColRight, bottom}; }
};

inline Area Measure(const Rect& vis) {
    Area a;
    a.vis = vis;
    Rect in{vis.l + kMargin, vis.t + kMargin, vis.r - kMargin, vis.b - kMargin};
    a.x0 = std::max(kPaneX + kRowX, in.l - kColLeft);  // the game's place, moved in where the left is cropped
    a.top = std::max(kListTop, in.t);
    a.bottom = std::min(kListBottom, in.b);
    double span = in.r - kColRight - a.x0;  // room for the column x's after the first
    a.cols = 1;
    while (a.cols < kMaxCols && span >= a.cols * kMinPitch - 0.01) ++a.cols;
    a.pitch = a.cols > 1 ? std::min(kPitch, span / (a.cols - 1)) : kPitch;
    a.helpBox = {std::max(kHelpX, in.l), std::max(kHelpTop, in.t), in.r, a.top - kHelpGap};
    a.help = a.helpBox.w() >= kHelpMinW && a.helpBox.h() >= kHelpMinH;
    return a;
}

// Row spacing: the gap above a row, above a heading, and between a heading and its first row.
struct Spacing {
    double row, heading, afterHeading;
    const char* name;
};
// The same gaps for every kind of row (between visible boxes, which differ in height).
inline constexpr Spacing kNormal{10, 20, 6, "normal"}, kCompact{6, 12, 4, "compact"};

// A row or heading of a tab, in reading order (sections one after another). The caller sets kind, hidden (rows not
// shown right now: HUD layout part rows outside Custom) and focusable; the layout sets the rest (and hides headings
// whose section has no row shown).
struct Item {
    Kind kind = Kind::Toggle;
    bool hidden = false;
    bool focusable = false;
    int col = 0;
    double y = 0, h = 0, gap = 0;  // the box's top in its column (0 = the list's top), its height, the space above it
};

template <class T>
int NextShown(const std::vector<T>& v, int i) {
    for (int j = i + 1; j < static_cast<int>(v.size()); ++j)
        if (!v[j].hidden) return j;
    return -1;
}

template <class T>
void HideEmptyHeadings(std::vector<T>& v) {
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].kind != Kind::Heading) continue;
        bool any = false;
        for (size_t j = i + 1; j < v.size() && v[j].kind != Kind::Heading; ++j) any |= !v[j].hidden;
        v[i].hidden = !any;
    }
}

struct Flow {
    int cols = 1;
    double height = 0;  // the tallest column
};

// Puts the items into columns of `room` px (room <= 0: one column, any height); sets each one's col, y, h and gap.
// keepSections: a section that doesn't fit the rest of a column but fits a column of its own starts the next one.
// A heading never ends a column: it moves on with its first row.
template <class T>
Flow FlowItems(std::vector<T>& v, double room, bool keepSections, const Spacing& sp) {
    int n = static_cast<int>(v.size());
    int prev = -1;
    for (int i = 0; i < n; ++i) {
        T& r = v[i];
        r.h = BoxOf(r.kind).h();
        if (r.hidden) continue;
        r.gap = r.kind == Kind::Heading                              ? sp.heading
                : prev >= 0 && v[prev].kind == Kind::Heading ? sp.afterHeading
                                                              : sp.row;
        prev = i;
    }
    Flow f;
    int col = 0;
    double y = 0;
    bool empty = true;
    for (int i = 0; i < n; ++i) {
        T& r = v[i];
        if (r.hidden) {  // takes no room
            r.col = col;
            r.y = y;
            continue;
        }
        bool next = false;
        if (room > 0 && !empty) {
            double need = r.gap + r.h;
            int first = r.kind == Kind::Heading ? NextShown(v, i) : -1;
            if (first >= 0) need += v[first].gap + v[first].h;
            next = y + need > room + 0.5;
            if (!next && keepSections && r.kind == Kind::Heading) {
                double section = r.h;  // the section as the top of a column
                for (int j = i + 1; j < n && v[j].kind != Kind::Heading; ++j)
                    if (!v[j].hidden) section += v[j].gap + v[j].h;
                next = y + r.gap + section > room + 0.5 && section <= room + 0.5;
            }
        }
        if (next) {
            ++col;
            y = 0;
            empty = true;
        }
        if (!empty) y += r.gap;
        r.col = col;
        r.y = y;
        y += r.h;
        empty = false;
        f.height = std::max(f.height, y);
    }
    f.cols = col + 1;
    return f;
}

struct Fit {
    int cols = 1;
    double height = 0;  // the tallest column
    bool scrolls = false;
    const char* how = "";
    const char* spacing = "";
};

// Picks the columns for a tab: the fewest that hold it with normal spacing and sections kept together, else with
// compact spacing, else with sections split between rows (normal, then compact); if it fits none of these within
// maxCols columns, the lowest column height that does (sections split, normal spacing): the tab then scrolls.
template <class T>
Fit Arrange(std::vector<T>& v, int maxCols, double room) {
    HideEmptyHeadings(v);
    struct Try {
        const Spacing* sp;
        bool keep;
        const char* how;
    };
    static const Try kTries[] = {{&kNormal, true, "sections kept together"},
                                 {&kCompact, true, "sections kept together"},
                                 {&kNormal, false, "sections split"},
                                 {&kCompact, false, "sections split"}};
    Fit fit;
    for (auto& t : kTries) {
        Flow f = FlowItems(v, room, t.keep, *t.sp);
        if (f.cols <= maxCols && f.height <= room + 0.5) {
            fit.cols = f.cols;
            fit.height = f.height;
            fit.how = t.how;
            fit.spacing = t.sp->name;
            return fit;
        }
    }
    double lo = room, hi = std::max(room, FlowItems(v, 0, false, kNormal).height);
    for (int i = 0; i < 40 && hi - lo > 1; ++i) {
        double mid = (lo + hi) / 2;
        if (FlowItems(v, mid, false, kNormal).cols <= maxCols) hi = mid;
        else lo = mid;
    }
    Flow f = FlowItems(v, hi, false, kNormal);
    fit.cols = f.cols;
    fit.height = f.height;
    fit.scrolls = f.height > room + 0.5;
    fit.how = fit.scrolls ? "scrolls" : "sections split";
    fit.spacing = kNormal.name;
    return fit;
}

inline double ClampScroll(double scroll, double height, double room) {
    return std::max(0.0, std::min(scroll, height - room));
}

// What each item is at a scroll position: 0 hidden, 1 shown (wholly inside the list area), 2 focus stand-in (the
// next focusable row above and below the area per column, drawn at alpha 0: the movie's own focus search steps onto
// them). A heading is shown only with its first row: it never stays at the bottom without it.
enum State { kHidden = 0, kShown = 1, kStandIn = 2 };
template <class T>
std::vector<int> States(const std::vector<T>& v, double scroll, double room) {
    int n = static_cast<int>(v.size());
    auto inside = [&](const T& r) { return !r.hidden && r.y >= scroll - 0.5 && r.y + r.h <= scroll + room + 0.5; };
    std::vector<int> st(n, kHidden);
    std::vector<int> above(kMaxCols + 1, -1), below(kMaxCols + 1, -1);
    for (int i = 0; i < n; ++i) {
        const T& r = v[i];
        if (inside(r)) {
            int first = r.kind == Kind::Heading ? NextShown(v, i) : -1;
            st[i] = r.kind != Kind::Heading || (first >= 0 && v[first].col == r.col && inside(v[first])) ? kShown : kHidden;
            continue;
        }
        if (r.hidden || !r.focusable || r.col < 0 || r.col > kMaxCols) continue;
        if (r.y < scroll) above[r.col] = i;
        else if (below[r.col] < 0) below[r.col] = i;
    }
    for (int c = 0; c <= kMaxCols; ++c) {
        if (above[c] >= 0) st[above[c]] = kStandIn;
        if (below[c] >= 0) st[below[c]] = kStandIn;
    }
    return st;
}

// The scroll position that brings item i inside the area, with the headings right above it. The column's first
// focusable row scrolls to the column's top, its last one to the column's end (so rows that can't take the focus, a
// greyed-out button, are never out of reach).
template <class T>
double ScrollTo(const std::vector<T>& v, int i, double scroll, double room, double height) {
    const T& r = v[i];
    int n = static_cast<int>(v.size());
    double top = r.y, bottom = r.y + r.h;
    for (int j = i - 1; j >= 0; --j) {
        if (v[j].hidden) continue;
        if (v[j].kind != Kind::Heading || v[j].col != r.col) break;
        top = v[j].y;
    }
    bool first = true, last = true;
    for (int j = 0; j < i; ++j) first &= !(v[j].focusable && !v[j].hidden && v[j].col == r.col);
    for (int j = i + 1; j < n; ++j) last &= !(v[j].focusable && !v[j].hidden && v[j].col == r.col);
    if (first) top = 0;
    if (last)
        for (int j = i + 1; j < n; ++j)
            if (!v[j].hidden && v[j].col == r.col) bottom = std::max(bottom, v[j].y + v[j].h);
    if (bottom > scroll + room) scroll = bottom - room;
    if (top < scroll) scroll = top;
    if (r.y + r.h > scroll + room) scroll = r.y + r.h - room;  // the row itself wins
    return ClampScroll(scroll, height, room);
}

// Where the movie gets an item's clip (stage units; the pane's own coordinates are these minus kPaneX / kPaneY).
template <class T>
double ClipX(const Area& a, const T& it) {
    return a.ColX(it.col) + ClipDX(it.kind);
}
template <class T>
double ClipY(const Area& a, const T& it, double scroll) {
    return a.top + it.y - scroll + ClipOffset(it.kind);
}
// The scroll indicator right of the last column.
inline Rect ScrollBar(const Area& a, int cols) {
    double x = a.ColX(cols - 1) + kBarDX;
    return {x, a.top, x + kBarW, a.bottom};
}

// What a tab shows (stage rects), in reading order: from the layout (tests) or read back from the movie (the probe).
struct Shown {
    Kind kind = Kind::Toggle;
    int col = 0;
    double x = 0, y = 0;  // the clip
    Rect box;             // its visible part (BoxOf, at the clip)
    std::string name;
};

template <class T>
Shown Place(const Area& a, const T& it, double scroll, double textW, std::string name) {
    Shown s;
    s.kind = it.kind;
    s.col = it.col;
    s.x = ClipX(a, it);
    s.y = ClipY(a, it, scroll);
    s.box = Offset(BoxOf(it.kind, textW), s.x, s.y);
    s.name = std::move(name);
    return s;
}

// The problems with what a tab shows (empty: none): anything outside the visible stage or the list area; boxes that
// overlap each other, the help box or the scroll indicator; rows of a column whose left or right edges differ, a
// heading whose text doesn't start at its column's left edge; a heading that isn't directly above the first row of its
// section (the next item shown, in the same column, below it with at most a heading gap between); the help box outside
// the visible stage or over the list.
inline std::vector<std::string> Check(const std::vector<Shown>& s, const Area& a, const Rect* help, const Rect* bar) {
    std::vector<std::string> out;
    const Shown* firstRow[kMaxCols + 1] = {};  // the first row shown per column: the edges the others must match
    for (auto& x : s)
        if (x.kind != Kind::Heading && x.col >= 0 && x.col <= kMaxCols && !firstRow[x.col]) firstRow[x.col] = &x;
    for (size_t i = 0; i < s.size(); ++i) {
        const Shown& x = s[i];
        if (!Inside(x.box, a.vis)) out.push_back(std::format("'{}' off the screen ({})", x.name, Str(x.box)));
        else if (x.box.t < a.top - 0.5 || x.box.b > a.bottom + 0.5)
            out.push_back(std::format("'{}' outside the list area ({})", x.name, Str(x.box)));
        for (size_t j = i + 1; j < s.size(); ++j)
            if (Overlap(x.box, s[j].box)) out.push_back(std::format("'{}' over '{}'", x.name, s[j].name));
        if (help && Overlap(x.box, *help)) out.push_back(std::format("'{}' under the help box", x.name));
        if (bar && Overlap(x.box, *bar)) out.push_back(std::format("'{}' under the scroll indicator", x.name));
        const Shown* ref = x.col >= 0 && x.col <= kMaxCols ? firstRow[x.col] : nullptr;
        if (ref && &x != ref) {
            if (std::fabs(x.box.l - ref->box.l) > 1)
                out.push_back(std::format("'{}' starts at x {:.1f}, '{}' above at {:.1f}", x.name, x.box.l, ref->name,
                                          ref->box.l));
            if (x.kind != Kind::Heading && std::fabs(x.box.r - ref->box.r) > 1)
                out.push_back(std::format("'{}' ends at x {:.1f}, '{}' at {:.1f}", x.name, x.box.r, ref->name,
                                          ref->box.r));
        }
        if (x.kind == Kind::Heading) {
            const Shown* row = i + 1 < s.size() ? &s[i + 1] : nullptr;
            double dy = row ? row->box.t - x.box.b : 0;
            if (!row || row->kind == Kind::Heading || std::fabs(row->box.l - x.box.l) > 1 || dy < -0.5 ||
                dy > kNormal.afterHeading + 0.5)
                out.push_back(std::format("heading '{}' not directly above its first row{}", x.name,
                                          row ? std::format(" ('{}': dx {:.0f}, dy {:.0f})", row->name,
                                                            row->box.l - x.box.l, dy)
                                              : std::string(" (none shown)")));
        }
    }
    if (help) {
        if (!Inside(*help, a.vis)) out.push_back(std::format("help box off the screen ({})", Str(*help)));
        if (Overlap(*help, a.List())) out.push_back(std::format("help box over the list ({})", Str(*help)));
    }
    if (bar && !Inside(*bar, a.vis)) out.push_back(std::format("scroll indicator off the screen ({})", Str(*bar)));
    return out;
}

// Whether a text field draws letters: in a font the movie has, "MMMMMMMM" lays out much wider than "iiiiiiii";
// missing glyphs are all the same box (or nothing).
inline bool GlyphsDrawn(double wideW, double narrowW) { return narrowW > 0 && wideW > 1.6 * narrowW; }
}  // namespace modpagelogic
