#pragma once
// Layout of the native Mod Settings page (src/menu/modpage.cpp): a grid of columns and row slots, which slot each row
// and section heading goes to, where the columns sit on the visible part of the screen, scrolling, and a check that
// everything shown is on screen, on the grid and that nothing overlaps.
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

// The page is a grid. Every column has the same left and right edge, and every row and heading takes one slot of
// kSlot px, the same Y lines in every column; a row's box is centred in its slot. Measured on in-game screenshots at
// 1280 x 720 and 2560 x 1440 (stage units, relative to the clip): a checkbox row's body is x 2..302, y 0..28 (the
// ClickableSubHeader backing, without its ragged edge); a slider row's body x 1..314, y -7..41 (the label above the
// bar), its pointed ends reaching x -22..339 at mid-height; a heading's text starts 2.5 right of its clip, 30 tall.
// Checkbox, key and button rows are stretched (_xscale kToggleScale) to the column's width; slider and choice rows are
// shrunk (both ways, kSliderScale) so that their pointed ends just fit the column (CLIK's scaled Constraints keep the
// labels unstretched); headings start at the column's left edge.
constexpr Rect kToggleBody{2, 0, 302, 28}, kSliderBody{1, -7, 314, 41};
constexpr double kArtL = -22, kArtR = 339;                          // a slider row's pointed ends
constexpr double kBodyL = 1, kBodyR = 314;                           // the column, relative to its x
constexpr double kToggleScale = (kBodyR - kBodyL) / (kToggleBody.r - kToggleBody.l);
constexpr double kSliderScale = (kBodyR - kBodyL) / (kArtR - kArtL);
constexpr double kHeadingTextX = 2.5, kHeadingH = 30;
constexpr double kSlot = 43.75;  // one row or heading; 8 slots fill the list area (350)
// A heading text's width when the movie can't be asked (the probe reads textField.textWidth): an estimate.
inline double HeadingTextW(size_t chars) { return 12.0 * static_cast<double>(chars) + 4; }
// The visible box relative to the clip, with the clip's scale (a slider row: its pointed ends, its body's height).
inline Rect BoxOf(Kind k, double textW = 0) {
    switch (k) {
        case Kind::Heading: return {kHeadingTextX, 0, kHeadingTextX + textW, kHeadingH};
        case Kind::Slider:
            return {kArtL * kSliderScale, kSliderBody.t * kSliderScale, kArtR * kSliderScale,
                    kSliderBody.b * kSliderScale};
        default: return {kToggleBody.l * kToggleScale, kToggleBody.t, kToggleBody.r * kToggleScale, kToggleBody.b};
    }
}
inline double ClipOffset(Kind k) { return -BoxOf(k).t; }  // the clip's y below its box's top
// The clip's x relative to the column's x, and its scale.
inline double ClipDX(Kind k) { return kBodyL - BoxOf(k).l; }
inline double ClipScale(Kind k) { return k == Kind::Toggle ? kToggleScale : k == Kind::Slider ? kSliderScale : 1; }
inline double ClipScaleY(Kind k) { return k == Kind::Slider ? kSliderScale : 1; }

// Columns kPitch apart, closer (down to kMinPitch) when the visible width needs it; the scroll indicator right of the
// last column.
constexpr double kColLeft = kBodyL, kBarDX = kBodyR + 6, kBarW = 5, kColRight = kBarDX + kBarW;
constexpr double kPitch = 385, kMinPitch = kBodyR - kBodyL + 12;
constexpr int kMaxCols = 3;
constexpr double kMargin = 16;  // kept from the edges of the visible stage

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
    double x0 = kPaneX + kRowX;        // stage x of the first column
    double pitch = kPitch;
    int cols = kMaxCols;               // columns that fit side by side
    double top = kListTop, bottom = kListBottom;
    double ColX(int c) const { return x0 + c * pitch; }
    double Room() const { return bottom - top; }
    int Slots() const { return std::max(1, static_cast<int>(std::floor(Room() / kSlot + 0.01))); }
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
    return a;
}

// A row or heading of a tab, in reading order (sections one after another). The caller sets kind, hidden (rows not
// shown right now: HUD layout part rows outside Custom) and focusable; the layout sets the rest (and hides headings
// whose section has no row shown).
struct Item {
    Kind kind = Kind::Toggle;
    bool hidden = false;
    bool focusable = false;
    int col = 0, slot = 0;
    double y = 0, h = 0;  // the box's top in its column (0 = the list's top) and its height
};

// A section that goes on in the next column: its heading again ("<section> (cont.)") in that column's first slot.
struct Cont {
    int col = 0;
    int heading = -1;  // the heading item it repeats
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
    int slots = 0;  // the fullest column
    std::vector<Cont> conts;
};

// Puts the items into columns of `slots` slots (0: one column, any length); sets each one's col, slot, y and h.
// keepSections: a section that doesn't fit the rest of a column but fits a column of its own starts the next one.
// A heading never ends a column (it moves on with its first row); a section that goes on in the next column gets its
// heading repeated in that column's first slot (a Cont).
template <class T>
Flow FlowItems(std::vector<T>& v, int slots, bool keepSections) {
    int n = static_cast<int>(v.size());
    Flow f;
    int col = 0, slot = 0, heading = -1;  // heading: the current section's (shown) heading
    auto place = [&](T& r) {
        r.col = col;
        r.slot = slot;
        r.h = BoxOf(r.kind).h();
        r.y = slot * kSlot + (kSlot - r.h) / 2;
        ++slot;
        f.slots = std::max(f.slots, slot);
    };
    for (int i = 0; i < n; ++i) {
        T& r = v[i];
        if (r.hidden) {  // takes no room
            r.col = col;
            r.slot = slot;
            r.h = BoxOf(r.kind).h();
            r.y = slot * kSlot;
            continue;
        }
        if (r.kind == Kind::Heading) {
            heading = i;
            if (slots > 0 && slot > 0) {
                int section = 1;
                for (int j = i + 1; j < n && v[j].kind != Kind::Heading; ++j) section += !v[j].hidden;
                bool next = slot + 2 > slots ||  // with its first row
                            (keepSections && slot + section > slots && section <= slots);
                if (next) ++col, slot = 0;
            }
            place(r);
            continue;
        }
        if (slots > 0 && slot >= slots) {
            ++col;
            slot = 0;
            if (heading >= 0) {
                f.conts.push_back({col, heading});
                ++slot;
            }
        }
        place(r);
    }
    f.cols = col + 1;
    return f;
}

struct Fit {
    int cols = 1;
    int slots = 0;         // the fullest column
    double height = 0;     // slots * kSlot
    bool scrolls = false;
    const char* how = "";
    std::vector<Cont> conts;
};

// Picks the columns for a tab: as short as it can be in the columns that fit (so a tab spreads over all of them),
// first with every section whole in one column, then with sections going on in the next column (their heading
// repeated there), then with sections split wherever a column is full; each only where it fits the list area. If none
// does, the shortest that fits the columns (sections split): the tab then scrolls. A column is never shorter than 2
// slots (a heading and its first row) and a layout only counts if no column is longer than asked (a repeated heading
// takes a slot too).
template <class T>
Fit Arrange(std::vector<T>& v, int maxCols, int listSlots) {
    HideEmptyHeadings(v);
    int total = 0;
    for (auto& r : v) total += !r.hidden;
    int most = std::max(2, total * 2 + 2);
    auto shortest = [&](bool keep, bool whole) {
        for (int s = 2; s <= most; ++s) {
            Flow f = FlowItems(v, s, keep);
            if (f.cols <= maxCols && f.slots <= s && (!whole || f.conts.empty())) return s;
        }
        return most + 1;  // none
    };
    struct Try {
        bool keep, whole;
        const char* how;
    };
    static const Try kTries[] = {{true, true, "whole sections"},
                                 {true, false, "sections go on in the next column"},
                                 {false, false, "sections split"}};
    Fit fit;
    int s = 0;
    bool keep = false;
    for (auto& t : kTries) {
        s = shortest(t.keep, t.whole);
        keep = t.keep;
        fit.how = t.how;
        if (s <= listSlots) break;
    }
    if (s > listSlots) fit.how = "scrolls";
    if (s > most) s = most;
    Flow f = FlowItems(v, s, keep);
    fit.cols = f.cols;
    fit.slots = f.slots;
    fit.height = f.slots * kSlot;
    fit.scrolls = f.slots > listSlots;
    fit.conts = f.conts;
    return fit;
}

inline double ClampScroll(double scroll, double height, double room) {
    return std::max(0.0, std::min(scroll, height - room));
}

// A continued section's heading: its box in its column (first slot).
inline Rect ContBox(double textW = 0) {
    double y = (kSlot - kHeadingH) / 2;
    return {kHeadingTextX, y, kHeadingTextX + textW, y + kHeadingH};
}
// The first shown item of column `col` (-1: none).
template <class T>
int FirstInColumn(const std::vector<T>& v, int col) {
    for (int i = 0; i < static_cast<int>(v.size()); ++i)
        if (!v[i].hidden && v[i].col == col) return i;
    return -1;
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
// Whether a continued section's heading shows (its slot and the column's first row inside the area).
template <class T>
bool ContShown(const std::vector<T>& v, const Cont& c, double scroll, double room) {
    Rect b = ContBox();
    int first = FirstInColumn(v, c.col);
    return first >= 0 && b.t >= scroll - 0.5 && b.b <= scroll + room + 0.5 && v[first].y >= scroll - 0.5 &&
           v[first].y + v[first].h <= scroll + room + 0.5;
}

// The scroll position (whole slots) that brings item i inside the area, with the headings right above it. The
// column's first focusable row scrolls to the column's top, its last one to the column's end (so rows that can't take
// the focus, a greyed-out button, are never out of reach).
template <class T>
double ScrollTo(const std::vector<T>& v, int i, double scroll, double room, double height) {
    const T& r = v[i];
    int n = static_cast<int>(v.size());
    double top = r.slot * kSlot, bottom = (r.slot + 1) * kSlot;
    for (int j = i - 1; j >= 0; --j) {
        if (v[j].hidden) continue;
        if (v[j].kind != Kind::Heading || v[j].col != r.col) break;
        top = v[j].slot * kSlot;
    }
    bool first = true, last = true;
    for (int j = 0; j < i; ++j) first &= !(v[j].focusable && !v[j].hidden && v[j].col == r.col);
    for (int j = i + 1; j < n; ++j) last &= !(v[j].focusable && !v[j].hidden && v[j].col == r.col);
    if (first) top = 0;
    if (last)
        for (int j = i + 1; j < n; ++j)
            if (!v[j].hidden && v[j].col == r.col) bottom = std::max(bottom, (v[j].slot + 1) * kSlot);
    auto up = [](double s) { return std::ceil(s / kSlot - 1e-6) * kSlot; };  // to whole slots, further down
    if (bottom > scroll + room) scroll = up(bottom - room);
    if (top < scroll) scroll = top;
    if ((r.slot + 1) * kSlot > scroll + room) scroll = up((r.slot + 1) * kSlot - room);  // the row itself wins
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
inline double ContClipX(const Area& a, int col) { return a.ColX(col) + ClipDX(Kind::Heading); }
inline double ContClipY(const Area& a, double scroll) { return a.top + ContBox().t - scroll; }
// The scroll indicator right of the last column.
inline Rect ScrollBar(const Area& a, int cols) {
    double x = a.ColX(cols - 1) + kBarDX;
    return {x, a.top, x + kBarW, a.bottom};
}

// The tooltip (a box of w x h) next to the hovered row: right of it, else left of it, else below or above it; always
// inside the visible stage (kMargin from its edges, when it fits) and never over the row itself.
constexpr double kTipTextW = 300, kTipGap = 8;
inline Rect TipPlace(const Rect& vis, const Rect& row, double w, double h) {
    Rect in{vis.l + kMargin, vis.t + kMargin, vis.r - kMargin, vis.b - kMargin};
    auto clamp = [](double v, double lo, double hi) { return std::max(lo, std::min(v, hi)); };
    double y = clamp((row.t + row.b) / 2 - h / 2, in.t, in.b - h);
    if (row.r + kTipGap + w <= in.r) return {row.r + kTipGap, y, row.r + kTipGap + w, y + h};
    if (row.l - kTipGap - w >= in.l) return {row.l - kTipGap - w, y, row.l - kTipGap, y + h};
    double x = clamp(row.l, in.l, in.r - w);
    if (row.b + kTipGap + h <= in.b) return {x, row.b + kTipGap, x + w, row.b + kTipGap + h};
    double top = std::max(in.t, row.t - kTipGap - h);
    return {x, top, x + w, top + h};
}

// What a tab shows (stage rects): from the layout (tests) or read back from the movie (the probe), in any order.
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
inline Shown PlaceCont(const Area& a, int col, double scroll, double textW, std::string name) {
    Shown s;
    s.kind = Kind::Heading;
    s.col = col;
    s.x = ContClipX(a, col);
    s.y = ContClipY(a, scroll);
    s.box = Offset(BoxOf(Kind::Heading, textW), s.x, s.y);
    s.name = std::move(name);
    return s;
}

// The problems with what a tab shows (empty: none): anything outside the visible stage or the list area; boxes that
// overlap each other or the scroll indicator; rows of a column whose left or right edges differ, a heading whose text
// doesn't start at its column's left edge; anything off the grid (box centres kSlot apart, the same lines in every
// column); a heading that isn't directly above a row of its column (the next slot).
inline std::vector<std::string> Check(std::vector<Shown> s, const Area& a, const Rect* bar) {
    std::vector<std::string> out;
    auto mid = [](const Shown& x) { return (x.box.t + x.box.b) / 2; };
    std::stable_sort(s.begin(), s.end(), [&](const Shown& p, const Shown& q) {
        return p.col != q.col ? p.col < q.col : mid(p) < mid(q);
    });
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
        if (bar && Overlap(x.box, *bar)) out.push_back(std::format("'{}' under the scroll indicator", x.name));
        const Shown* ref = x.col >= 0 && x.col <= kMaxCols ? firstRow[x.col] : nullptr;
        if (ref && &x != ref) {
            if (std::fabs(x.box.l - ref->box.l) > 1)
                out.push_back(std::format("'{}' starts at x {:.1f}, '{}' at {:.1f}", x.name, x.box.l, ref->name,
                                          ref->box.l));
            if (x.kind != Kind::Heading && std::fabs(x.box.r - ref->box.r) > 1)
                out.push_back(std::format("'{}' ends at x {:.1f}, '{}' at {:.1f}", x.name, x.box.r, ref->name,
                                          ref->box.r));
        }
        if (!s.empty()) {
            double k = (mid(x) - mid(s[0])) / kSlot;
            if (std::fabs(k - std::round(k)) > 0.03)
                out.push_back(std::format("'{}' off the grid (centre y {:.1f}, {:.2f} slots from '{}')", x.name, mid(x),
                                          k, s[0].name));
        }
        if (x.kind == Kind::Heading) {
            const Shown* row = i + 1 < s.size() && s[i + 1].col == x.col ? &s[i + 1] : nullptr;
            double dy = row ? mid(*row) - mid(x) : 0;
            if (!row || row->kind == Kind::Heading || std::fabs(dy - kSlot) > 1)
                out.push_back(std::format("heading '{}' not directly above a row{}", x.name,
                                          row ? std::format(" ('{}': {:.1f} below)", row->name, dy)
                                              : std::string(" (none shown)")));
        }
    }
    if (bar && !Inside(*bar, a.vis)) out.push_back(std::format("scroll indicator off the screen ({})", Str(*bar)));
    return out;
}
// A font the movie has lays "MMMMMMMM" out much wider than "iiiiiiii"; a missing one draws the same box for both.
inline bool GlyphsDrawn(double wideW, double narrowW) { return narrowW > 0 && wideW > 1.6 * narrowW; }
}  // namespace modpagelogic
