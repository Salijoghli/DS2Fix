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

#include "accessinputlogic.h"

namespace modpagelogic {
constexpr double kStageW = 1280, kStageH = 720;
// The Game pane in m_PageMC and, in the pane, its rows' x and its Header's (the tab title, copied for the headings).
constexpr double kPaneX = 320, kPaneY = 419, kRowX = -203, kHeadingX = -212.5;
// The list area: from under the tab icons (y 189..253) to just above the button bar (its backing starts at y 610).
constexpr double kListTop = kPaneY - 160, kListBottom = kPaneY + 190;
// The tab strip (the icons' dark box: two copies of one ragged box, the wider upper one behind the screen's title text
// in the game's own Options) without its upper box and moved up kStripRaise into the band the title had (review in game
// 2026-12-05: an empty black band above the icons). The list then starts higher: 9 slots instead of 8.

enum class Kind { Heading, Toggle, Slider };

struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
    constexpr double w() const { return r - l; }
    constexpr double h() const { return b - t; }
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
// The rows' bodies (the dark backing under the label) fill the column: checkbox, key and button rows at the game's own
// size (300 wide: their label field and checkbox need it, CLIK's scaled Constraints would shrink the label with the
// row), slider and choice rows narrowed to that width (kSliderScaleX) and flattened to fit a slot (kSliderScaleY;
// their label has no Constraints and is drawn about 9% wider than tall); a slider's pointed ends reach out past the
// column on both sides, as in the game's own Options. Headings start at the column's left edge.
constexpr Rect kToggleBody{2, 0, 302, 28}, kSliderBody{1, -7, 314, 41};
constexpr double kArtL = -22, kArtR = 339;                          // a slider row's pointed ends
constexpr double kBodyL = 1, kBodyR = 301;                           // the column (rows' bodies), relative to its x
constexpr double kToggleScale = (kBodyR - kBodyL) / kToggleBody.w();  // 1: the game's own size
constexpr double kSliderScaleX = (kBodyR - kBodyL) / kSliderBody.w(), kSliderScaleY = 0.88;
constexpr double kHeadingTextX = 2.5, kHeadingH = 30;
constexpr double kSlot = 43.75;  // one row or heading; 8 slots fill the game's list area (350), 9 the raised one
// The tab icons (m_OptionPaneSelector<k>: 64 x 64 images, in the SWF 55 px apart from x 161, y kSelY, the pad's left
// arrow button 49 px before the first at x 112, the right one 64 px after the last); the tab strip (sprite 50 at y
// kStripY: its icon box's dark part ends at y 245) moved up kStripRaise.
// Seven tabs: the icons closer together (kSelStep 46), so the right arrow button stays about where six tabs 55 apart
// had it (x 501, was 500), inside the box; the first icon stays at the game's x (a 4:3 screen filled by the movie
// shows from x 160).
constexpr double kSelX = 161, kSelStep = 46, kSelY = 189, kSelSize = 64;
constexpr double kStripY = 131.1, kStripRaise = 36, kCategoryButtonY = 198;
// The strip's icon box across the stage (its 512 px image at x 40 in sprite 50, which sits at x -21); its dark part ends
// before the image does (kStripDarkEnd), so for seven tabs the box is stretched (WidenTabStrip).
constexpr double kStripBoxL = 19, kStripBoxR = 531;
inline double IconRight(int k) { return kSelX + kSelStep * k + kSelSize; }  // tab icon k's (0-based) right edge
// The strip box's image is wider than its dark part, which starts and ends at these fractions of it (measured in game: image
// 19..531 dark to 434; image 19..700 dark from 150). The box is placed and stretched so that its dark part spans StripSpan.
constexpr double kStripDarkStart = 0.19, kStripDarkEnd = 0.81, kStripPad = 6;
// The pad's arrow buttons are 64 px clips; their picture (LT / RT) is this part of them.
constexpr double kLeftKeyL = 3, kLeftKeyR = 35, kRightKeyL = 2, kRightKeyR = 31, kKeyPad = 10;
// The right one's x: its picture as far from the last icon's as the left one's is from the first icon's.
constexpr double kIconInset = 16;  // an icon's picture starts and ends about this far inside its 64 px
inline double RightKeyX(double leftKeyX, int tabs) {
    double gap = kSelX + kIconInset - (leftKeyX + kLeftKeyR);
    return IconRight(tabs - 1) - kIconInset + gap - kRightKeyL;
}
struct Span {
    double l, r;
};
// What the dark part has to hold: with controller prompts both arrow buttons too, else the icons only (the buttons aren't
// drawn then; its start stays the game's).
inline Span StripSpan(int tabs, double leftKeyX, double rightKeyX, bool padPrompts) {
    if (padPrompts) return {leftKeyX + kLeftKeyL - kKeyPad, rightKeyX + kRightKeyR + kKeyPad};
    return {148, IconRight(tabs - 1) + kStripPad};
}
// The box image's place for that dark part.
inline Span StripPlace(Span dark) {
    double w = (dark.r - dark.l) / (kStripDarkEnd - kStripDarkStart), l = dark.l - kStripDarkStart * w;
    return {l, l + w};
}
constexpr double kRaisedListTop = kListBottom - 9 * kSlot;  // 215.25: under the raised box (its dark part ends at 209)
// A heading text's width when the movie can't be asked (the probe reads textField.textWidth): an estimate.
inline double HeadingTextW(size_t chars) { return 12.0 * static_cast<double>(chars) + 4; }
// A row's body relative to the clip, with the clip's scale: what lines up with the column (a heading: its text).
inline Rect BodyOf(Kind k, double textW = 0) {
    switch (k) {
        case Kind::Heading: return {kHeadingTextX, 0, kHeadingTextX + textW, kHeadingH};
        case Kind::Slider:
            return {kSliderBody.l * kSliderScaleX, kSliderBody.t * kSliderScaleY, kSliderBody.r * kSliderScaleX,
                    kSliderBody.b * kSliderScaleY};
        default: return {kToggleBody.l * kToggleScale, kToggleBody.t, kToggleBody.r * kToggleScale, kToggleBody.b};
    }
}
// The visible box relative to the clip (a slider row: its pointed ends, its body's height): what must be on screen
// and not over anything else.
inline Rect BoxOf(Kind k, double textW = 0) {
    Rect b = BodyOf(k, textW);
    if (k == Kind::Slider) b.l = kArtL * kSliderScaleX, b.r = kArtR * kSliderScaleX;
    return b;
}
// A controller button row (the Controller tab, Setting::padButton; always a slider / choice row): the game's icon of
// the button at the left of its label line (the row text starts with settings::kPadIndent there) and the icon of the
// chosen button at the right end, each fitted into a kPadIcon square, centred on the label line. Relative to the clip,
// with the clip's scale (stage units), as BodyOf. The label line: the slider row's label field (SWF: x 18, y -5, 24 px
// text) has its text's middle at y kLabelMidY of the row.
constexpr double kPadIcon = 20, kLabelMidY = 9.5;
inline Rect PadIconOf(bool chosen) {
    Rect body = BodyOf(Kind::Slider);
    double mid = kLabelMidY * kSliderScaleY;
    double l = chosen ? body.r - 5 - kPadIcon : body.l + 3;
    return {l, mid - kPadIcon / 2, l + kPadIcon, mid + kPadIcon / 2};
}
// A controller action row (Setting::padAction, a checkbox row whose checkbox isn't shown): the button's icon at the
// right end of the row's body, a little taller than the 28 px body (rows are kSlot apart). Relative to the clip (scale 1).
// The trigger keys are tall and narrow: at the others' height they came out smallest (2026-12-26), so they are taller.
constexpr double kPadBoxW = 40, kPadBoxH = 30, kPadTriggerH = 40;
inline Rect PadIconOfToggle(int b) {
    namespace pr = accessinput::padremap;
    const double h = b == pr::LT || b == pr::RT ? kPadTriggerH : kPadBoxH;
    constexpr double mid = 14;
    double r = kToggleBody.r - 4;
    return {r - kPadBoxW, mid - h / 2, r, mid + h / 2};
}
// The part of a game icon that is drawn (0..1 of its texture; the rest is clear): the icons are fitted by it. b: a
// padremap::Button.
inline Rect PadIconDrawn(int b) {
    namespace pr = accessinput::padremap;
    switch (b) {
        case pr::A: case pr::B: case pr::X: case pr::Y: return {.08, .09, .92, .94};
        case pr::LB: return {.04, .2, .95, .81};
        case pr::RB: return {.02, .2, .98, .83};
        case pr::LT: return {.1, .02, .81, .98};
        case pr::RT: return {.17, .02, .87, .98};
        case pr::LS: case pr::RS: return {.03, .03, .97, .97};
        case pr::Back: return {.35, .1, .81, .9};
        default: return {0, 0, 1, 1};
    }
}
// The gear row's icons (Setting::padGear, a slider row): the i-th of `b` (-1: no more), at the end of
// the label line like the other rows' icons, each as wide as its picture, the same gap between all; a + after the first. PadPlusOf: that +'s square.
constexpr double kGearIconW = 36, kGearIconH = 25, kGearPlus = 10, kGearGap = 6, kGearEnd = 12;
inline double GearIconW(int b) {
    const Rect d = PadIconDrawn(b);  // square textures
    return std::min(kGearIconW, kGearIconH * d.w() / d.h());
}
inline Rect PadIconOfGear(const int* b, int i, bool plus) {
    double mid = kLabelMidY * kSliderScaleY, l = BodyOf(Kind::Slider).r - kGearEnd;
    for (int k = 0; k < 3 && b[k] >= 0; ++k) l -= GearIconW(b[k]) + (k ? kGearGap : 0) + (plus && k == 0 ? kGearPlus + kGearGap : 0);
    for (int k = 0; k < i; ++k) l += GearIconW(b[k]) + kGearGap + (plus && k == 0 ? kGearPlus + kGearGap : 0);
    return {l, mid - kGearIconH / 2, l + GearIconW(b[i]), mid + kGearIconH / 2};
}
inline Rect PadPlusOf(const int* b) {
    Rect f = PadIconOfGear(b, 0, true);
    double y = (f.t + f.b) / 2;
    return {f.r + kGearGap, y - kGearPlus / 2, f.r + kGearGap + kGearPlus, y + kGearPlus / 2};
}
// The texture's place (w x h pixels) so that its drawn part fills `box` as far as its shape allows, centred.
inline Rect FitDrawn(const Rect& box, const Rect& drawn, double w, double h) {
    double f = std::min(box.w() / (drawn.w() * w), box.h() / (drawn.h() * h));
    double l = (box.l + box.r) / 2 - (drawn.l + drawn.r) / 2 * w * f, t = (box.t + box.b) / 2 - (drawn.t + drawn.b) / 2 * h * f;
    return {l, t, l + w * f, t + h * f};
}
// The text left of that icon: "DS2Fix: previous gear" (21) ran into the icon (game,
// 2026-12-11). The text of an action row on a button DS2Fix's gear stepping takes: [0] previous, [1] next.
constexpr size_t kPadActionChars = 20;
constexpr const char* kGearStepText[2] = {"Previous gear", "Next gear"};
inline double ClipOffset(Kind k) { return -BoxOf(k).t; }  // the clip's y below its box's top
// The clip's x relative to the column's x, and its scale.
inline double ClipDX(Kind k) { return kBodyL - BodyOf(k).l; }
inline double ClipScale(Kind k) { return k == Kind::Toggle ? kToggleScale : k == Kind::Slider ? kSliderScaleX : 1; }
inline double ClipScaleY(Kind k) { return k == Kind::Slider ? kSliderScaleY : 1; }

// Columns kPitch apart, closer (down to kMinPitch) when the visible width needs it; the scroll indicator right of the
// last column's pointed ends. kColLeft / kColRight: what a column draws (slider ends, the indicator), relative to
// its x.
constexpr double kColLeft = kBodyL + (kArtL - kSliderBody.l) * kSliderScaleX;
constexpr double kArtRight = kBodyL + (kArtR - kSliderBody.l) * kSliderScaleX;
constexpr double kBarDX = kArtRight + 6, kBarW = 5, kColRight = kBarDX + kBarW;
constexpr double kPitch = 385, kMinPitch = kArtRight - kColLeft + 12;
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
    double iconY = kSelY;              // the tab icons' y (kSelY - kStripRaise with the strip raised)
    double ColX(int c) const { return x0 + c * pitch; }
    double Room() const { return bottom - top; }
    int Slots() const { return std::max(1, static_cast<int>(std::floor(Room() / kSlot + 0.01))); }
    Rect List() const { return {x0 + kColLeft, top, ColX(cols - 1) + kColRight, bottom}; }
};

// raised: the tab strip was moved up (kStripRaise); else the game's place (8 slots).
inline Area Measure(const Rect& vis, bool raised = true) {
    Area a;
    a.vis = vis;
    Rect in{vis.l + kMargin, vis.t + kMargin, vis.r - kMargin, vis.b - kMargin};
    a.x0 = std::max(kPaneX + kRowX, in.l - kColLeft);  // the game's place, moved in where the left is cropped
    a.iconY = raised ? kSelY - kStripRaise : kSelY;
    a.top = std::max(raised ? kRaisedListTop : kListTop, in.t);
    a.bottom = std::min(kListBottom, in.b);
    double span = in.r - kColRight - a.x0;  // room for the column x's after the first
    a.cols = 1;
    while (a.cols < kMaxCols && span >= a.cols * kMinPitch - 0.01) ++a.cols;
    a.pitch = a.cols > 1 ? std::min(kPitch, span / (a.cols - 1)) : kPitch;
    return a;
}

// A row or heading of a tab, in reading order (sections one after another). The caller sets kind, hidden (rows not
// shown right now: HUD layout X / Y / size rows outside Custom) and focusable; the layout sets the rest (and hides
// headings whose section has no row shown).
struct Item {
    Kind kind = Kind::Toggle;
    bool hidden = false;
    bool focusable = false;
    int col = 0, slot = 0;
    double y = 0, h = 0;  // the box's top in its column (0 = the list's top) and its height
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
    int slots = 0;    // the fullest column
    int splits = 0;   // column breaks inside a section (its rows go on under the next column's empty title slot)
    int orphans = 0;  // runs of a single row of a section of more rows (at a column's top or end)
};

// How a section's `n` rows go into columns: `first` fit the column it starts in, `per` each next one. A single row
// left at the end moves along with one more (no lone row at a column's top) where the run before keeps 2.
inline std::vector<int> Chunks(int n, int first, int per) {
    std::vector<int> c;
    int left = n;
    c.push_back(std::max(0, std::min(first, left)));
    left -= c.back();
    while (left > 0) {
        c.push_back(std::min(std::max(1, per), left));
        left -= c.back();
    }
    if (c.size() > 1 && c.back() == 1 && c[c.size() - 2] >= 3) --c[c.size() - 2], c.back() = 2;
    return c;
}
inline int ChunkOrphans(const std::vector<int>& c, int n) {
    if (n < 2) return 0;
    int o = 0;
    for (int k : c) o += k == 1;
    return o;
}

// Puts the items into columns of `slots` slots (0: one column, any length); sets each one's col, slot, y and h.
// Every column's first slot is its title slot (review in game 2026-12-05: rows on one grid across the columns): a section
// heading, or empty where the column starts with rows (a section going on from the column before, the tab's untitled
// first section), so every column's rows start on the same line. A section is laid out whole:
// - a heading never ends a column, nor stays with a single row of a longer section (it moves to the next column);
// - keepSections: a section that doesn't fit the rest of a column but fits a column of its own starts the next one;
// - a section that goes on in the next column leaves at least 2 of its rows on each side where it can (Chunks).
template <class T>
Flow FlowItems(std::vector<T>& v, int slots, bool keepSections) {
    int n = static_cast<int>(v.size());
    Flow f;
    int col = 0, slot = 0;
    auto put = [&](T& r) {
        r.col = col;
        r.slot = slot;
        r.h = BoxOf(r.kind).h();
        r.y = slot * kSlot + (kSlot - r.h) / 2;
        ++slot;
        f.slots = std::max(f.slots, slot);
    };
    auto park = [&](T& r) {  // hidden: takes no room
        r.col = col;
        r.slot = slot;
        r.h = BoxOf(r.kind).h();
        r.y = slot * kSlot;
    };
    for (int i = 0; i < n;) {
        int head = v[i].kind == Kind::Heading ? i : -1;
        int end = i + (head >= 0 ? 1 : 0);
        while (end < n && v[end].kind != Kind::Heading) ++end;
        int count = 0;
        for (int j = i + (head >= 0 ? 1 : 0); j < end; ++j) count += !v[j].hidden;
        bool titled = head >= 0 && !v[head].hidden && count > 0;
        if (head >= 0 && !titled) park(v[head]);
        if (count == 0) {
            for (int j = i + (head >= 0 ? 1 : 0); j < end; ++j) park(v[j]);
            i = end;
            continue;
        }
        std::vector<int> chunks{count};
        if (slots > 0) {
            if (titled && slot > 0) {
                int avail = slots - slot - 1;
                std::vector<int> here = Chunks(count, avail, slots - 1);
                bool split = count > avail;
                bool fresh = count <= slots - 1;  // fits a column of its own
                if (split && ((keepSections && fresh) || avail < std::min(2, count) ||
                              (fresh && ChunkOrphans(here, count) > 0)))
                    ++col, slot = 0;
            }
            if (!titled && slot == 0) slot = 1;  // the empty title slot
            chunks = Chunks(count, slots - slot - (titled ? 1 : 0), slots - 1);
            f.orphans += ChunkOrphans(chunks, count);
        }
        if (titled) put(v[head]);
        size_t chunk = 0;
        int inChunk = 0;
        for (int j = i + (head >= 0 ? 1 : 0); j < end; ++j) {
            T& r = v[j];
            if (r.hidden) {
                park(r);
                continue;
            }
            while (chunk < chunks.size() && inChunk >= chunks[chunk]) {
                ++chunk;
                inChunk = 0;
                ++col;
                slot = 1;  // under the empty title slot
                ++f.splits;
            }
            put(r);
            ++inChunk;
        }
        i = end;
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
    int splits = 0;   // column breaks inside sections
    int orphans = 0;  // lone rows of a section at a column's top or end (none where it can be helped)
};

// Picks the columns for a tab: as short as it can be in the columns that fit (so a tab spreads over all of them),
// first with every section whole in one column, then with sections going on in the next column (a section that
// doesn't fit the rest of a column starts the next one where it fits a column), then with sections split wherever a
// column is full; each only where it fits the list area. If none does, the shortest that fits the columns (sections
// split): the tab then scrolls. A column is never shorter than 2 slots (a heading and its first row) and a layout only
// counts if no column is longer than asked; a lone row of a section at a column's top or end only as a last resort.
constexpr int kWholeExtra = 2;
template <class T>
Fit Arrange(std::vector<T>& v, int maxCols, int listSlots) {
    HideEmptyHeadings(v);
    int total = 0;
    for (auto& r : v) total += !r.hidden;
    int most = std::max(2, total * 2 + 2);
    auto shortest = [&](bool keep, bool whole, bool strict) {
        for (int s = 2; s <= most; ++s) {
            Flow f = FlowItems(v, s, keep);
            if (f.cols <= maxCols && f.slots <= s && (!whole || f.splits == 0) && (!strict || f.orphans == 0))
                return s;
        }
        return most + 1;  // none
    };
    struct Try {
        bool keep, whole, strict;
        const char* how;
    };
    static const Try kTries[] = {{true, true, true, "whole sections"},
                                 {true, false, true, "sections go on in the next column"},
                                 {false, false, true, "sections split"},
                                 {false, false, false, "sections split, a lone row"}};
    Fit fit;
    int s = 0;
    bool keep = false;
    for (auto& t : kTries) {
        s = shortest(t.keep, t.whole, t.strict);
        keep = t.keep;
        fit.how = t.how;
        if (s <= listSlots) break;
    }
    if (s > listSlots) {  // it scrolls anyway: sections stay whole if that takes at most two slots more
        int whole = shortest(true, true, true);
        if (whole <= s + kWholeExtra) s = whole, keep = true;
        fit.how = "scrolls";
    }
    if (s > most) s = most;
    Flow f = FlowItems(v, s, keep);
    fit.cols = f.cols;
    fit.slots = f.slots;
    fit.height = f.slots * kSlot;
    fit.scrolls = f.slots > listSlots;
    fit.splits = f.splits;
    fit.orphans = f.orphans;
    return fit;
}

inline double ClampScroll(double scroll, double height, double room) {
    return std::max(0.0, std::min(scroll, height - room));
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

// The scroll position (whole slots) that brings item i inside the area, with the headings right above it. The
// column's first focusable row scrolls to the column's top, its last one to the column's end (so rows that can't take
// the focus, a greyed-out button, are never out of reach).
template <class T>
double ScrollTo(const std::vector<T>& v, int i, double scroll, double room, double height, bool mouse = false) {
    const T& r = v[i];
    // Pressed with the mouse: a row that is wholly in view stays under the pointer (else the release misses it).
    if (mouse && r.slot * kSlot >= scroll - 0.5 && (r.slot + 1) * kSlot <= scroll + room + 0.5) return scroll;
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
// The scroll indicator right of the last column.
inline Rect ScrollBar(const Area& a, int cols) {
    double x = a.ColX(cols - 1) + kBarDX;
    return {x, a.top, x + kBarW, a.bottom};
}
// Its thumb at a scroll position (height: the tab's, taller than the list area), at least kMinThumb tall.
constexpr double kMinThumb = 24;
inline Rect Thumb(const Area& a, int cols, double height, double scroll) {
    Rect b = ScrollBar(a, cols);
    double room = a.Room();
    double h = std::max(kMinThumb, std::min(room, room * room / height));
    double y = b.t + (height > room ? (room - h) * scroll / (height - room) : 0);
    return {b.l, y, b.r, y + h};
}
// Dragging the indicator: the scroll position (whole slots) that puts the thumb's middle at stage y `py`.
inline double ScrollAtPointer(const Area& a, int cols, double height, double py) {
    double room = a.Room();
    if (height <= room) return 0;
    double h = Thumb(a, cols, height, 0).h();
    double f = std::max(0.0, std::min(1.0, (py - a.top - h / 2) / (room - h)));
    return ClampScroll(std::round(f * (height - room) / kSlot) * kSlot, height, room);
}
// The mouse wheel: whole slots per notch (+ = up, as Windows counts them).
inline double WheelScroll(double scroll, int notches, double height, double room) {
    return ClampScroll(scroll - notches * kSlot, height, room);
}

// The part of tab icon k (0 = the first) that counts as under the mouse for its tooltip: its middle kSelStep px
// (neighbours don't overlap).
inline Rect IconRect(const Area& a, int k) {
    double cx = kSelX + kSelStep * k + kSelSize / 2;
    return {cx - kSelStep / 2, a.iconY + 4, cx + kSelStep / 2, a.iconY + kSelSize - 4};
}

// The tooltip (a box of w x h), its left edge kTipInset in from the anchor's, never over the anchor itself (review in
// game 2026-12-08: placed on the row it hid the row's own text). A row's (`below`): right below the row, above it when
// there is no room below. A tab icon's: right above the icon, below it when there is no room above. Always inside the
// visible stage (kMargin from its edges, when it fits); fitting neither side: at the top.
constexpr double kTipTextW = 300, kTipGap = 3, kTipInset = 0;  // at the row's edge: covers a heading's first letter too
inline Rect TipPlace(const Rect& vis, const Rect& row, double w, double h, bool below = false) {
    Rect in{vis.l + kMargin, vis.t + kMargin, vis.r - kMargin, vis.b - kMargin};
    double x = std::max(in.l, std::min(row.l + kTipInset, in.r - w));
    Rect up{x, row.t - kTipGap - h, x + w, row.t - kTipGap}, down{x, row.b + kTipGap, x + w, row.b + kTipGap + h};
    bool upFits = up.t >= in.t, downFits = down.b <= in.b;
    if (below && downFits) return down;
    if (upFits) return up;
    if (downFits) return down;
    return {x, in.t, x + w, in.t + h};
}

// Whose tooltip is due (a row, or a tab icon's key; -1: none) and after how long. With the mouse: what is under the pointer, unless
// a key was pressed since it moved. With the controller: the row that has the focus, wherever the pointer was left; it waits
// longer, as the focus rests on a row at every step through the list.
constexpr double kTipDelayMouse = 0.5, kTipDelayPad = 1.0;
struct TipDue {
    int key = -1;
    double delay = kTipDelayMouse;
};
inline TipDue TipFor(bool pad, bool waitsForKey, int focusRow, int underMouse, bool keyPressed) {
    if (waitsForKey) return {};
    if (pad) return {focusRow, kTipDelayPad};
    return {keyPressed ? -1 : underMouse, kTipDelayMouse};
}

// The DS2Fix version line (a w x h text box): the top right corner of the visible stage, kMargin in. Bold: drawn twice,
// kVersionBold apart, over a dark copy at kVersionShadowOff.
constexpr double kVersionSize = 20, kVersionColor = 0xFFFFFF, kVersionBold = 0.8;
constexpr double kVersionShadow = 0x000000, kVersionShadowOff = 1.6;
inline Rect VersionPlace(const Rect& vis, double w, double h) {
    double x = std::max(vis.l + kMargin, vis.r - kMargin - w), y = vis.t + kMargin;
    return {x, y, x + w, y + h};
}

// The page's title is one text, "Mod Settings: <tab>". The black band behind it has scratches from kBandClear on, then its
// emblem and its point: how far they move right so that the longest title (its right edge `titleR`) ends kBandGap before
// them. The same for every tab, so the band stands still when the tab changes.
constexpr double kBandClear = 394, kBandGap = 10, kBandEnd = 584;
inline double BandShift(double titleR) { return std::max(0.0, titleR + kBandGap - kBandClear); }
inline std::string TitleOf(const char* title, const std::string& tab) { return tab.empty() ? title : std::string(title) + ": " + tab; }
constexpr int kTabNameRgb = 0x69B4FF;  // the tab's name in the title: the blue of the chosen tab icon
inline size_t TabNameStart(const char* title, const std::string& tab) { return TitleOf(title, tab).size() - tab.size(); }

// Where a row's tooltip may go: the visible stage down to the list area's bottom (below it the page's bottom band,
// with the nav prompts, draws over the tooltip; review in game 2026-12-08: the last row's went under it).
inline Rect TipRoom(const Area& a) { return {a.vis.l, a.vis.t, a.vis.r, std::min(a.vis.b, a.bottom + kMargin)}; }

// What a tab shows (stage rects): from the layout (tests) or read back from the movie (the probe), in any order.
struct Shown {
    Kind kind = Kind::Toggle;
    int col = 0;
    double x = 0, y = 0;  // the clip
    Rect box;             // its visible part (BoxOf, at the clip)
    Rect body;            // what lines up with the column (BodyOf, at the clip)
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
    s.body = Offset(BodyOf(it.kind, textW), s.x, s.y);
    s.name = std::move(name);
    return s;
}

// The problems with what a tab shows (empty: none): anything outside the visible stage or the list area; boxes that
// overlap each other or the scroll indicator; rows of a column whose bodies' left or right edges differ (checkbox
// and slider rows alike; a slider's pointed ends reach past them), a heading whose text doesn't start at its column's
// left edge; anything off the grid (box centres kSlot apart, the same lines in every column); a heading that isn't
// directly above a row of its column (the next slot).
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
            if (std::fabs(x.body.l - ref->body.l) > 1)
                out.push_back(std::format("'{}' starts at x {:.1f}, '{}' at {:.1f}", x.name, x.body.l, ref->name,
                                          ref->body.l));
            if (x.kind != Kind::Heading && std::fabs(x.body.r - ref->body.r) > 1)
                out.push_back(std::format("'{}' ends at x {:.1f}, '{}' at {:.1f}", x.name, x.body.r, ref->name,
                                          ref->body.r));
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
