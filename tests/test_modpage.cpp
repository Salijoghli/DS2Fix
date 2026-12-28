// The native Mod Settings page's layout (src/modpagelogic.h): every tab of the registry, at the screen shapes players
// use, with the Options movie shown whole or cropped, is a grid inside the screen: every row of a column with its body
// at the same left and right edge (checkbox and slider rows alike), every row and heading in one slot on the same Y
// lines in every column, headings right above their rows (a section going on in the next column just goes on at its
// top, without a heading), nothing over anything else; a tab that doesn't fit scrolls to every row, also with the
// mouse wheel and the scroll indicator. A row's tooltip goes right below the row (above it near the bottom, kTipInset in, never over it), a tab icon's right above the icon, on screen.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

#include "modpagelogic.h"
#include "modpagetabs.h"
#include "padbindslogic.h"
#include "settings.h"

using namespace modpagelogic;

namespace {
using Row = TabItem;

// A tab's rows as menu/modpage.cpp builds them (modpagetabs.h), named by the settings' labels. hudCustom: the HUD
// layout X / Y / size rows shown (only with the HUD layout preset Custom), else hidden.
std::vector<Row> TabRows(std::string_view tab, bool hudCustom) {
    std::vector<Row> rows = TabItems(tab, hudCustom);
    for (auto& r : rows) r.name = r.label;
    return rows;
}

// Each column starts on the common grid (review in game 2026-12-05): its title slot holds a heading or stays empty, so
// its first row is in slot 1; no section of 2 or more rows leaves a single row in a column. Returns the problems.
std::vector<std::string> GridProblems(const std::vector<Row>& rows, const Fit& fit) {
    std::vector<std::string> out;
    for (int c = 0; c < fit.cols; ++c) {
        int first = FirstInColumn(rows, c);
        if (first < 0) {
            out.push_back(std::format("column {} empty", c + 1));
            continue;
        }
        if (rows[first].kind == Kind::Heading ? rows[first].slot != 0 : rows[first].slot != 1)
            out.push_back(std::format("column {} starts with '{}' in slot {}", c + 1, rows[first].name, rows[first].slot));
    }
    // Runs of one section in one column.
    int n = static_cast<int>(rows.size());
    for (int i = 0; i < n;) {
        int end = i + (rows[i].kind == Kind::Heading ? 1 : 0);
        while (end < n && rows[end].kind != Kind::Heading) ++end;
        int total = 0;
        for (int j = i; j < end; ++j) total += rows[j].kind != Kind::Heading && !rows[j].hidden;
        for (int j = i; j < end && total >= 2; ++j) {
            if (rows[j].kind == Kind::Heading || rows[j].hidden) continue;
            int run = 0;
            for (int k = i; k < end; ++k) run += rows[k].kind != Kind::Heading && !rows[k].hidden && rows[k].col == rows[j].col;
            if (run == 1) out.push_back(std::format("'{}' alone in column {}", rows[j].name, rows[j].col + 1));
        }
        i = end;
    }
    return out;
}

std::vector<Shown> ShownAt(const Area& a, const std::vector<Row>& rows, double scroll) {
    std::vector<int> st = States(rows, scroll, a.Room());
    std::vector<Shown> out;
    for (size_t i = 0; i < rows.size(); ++i)
        if (st[i] == kShown)
            out.push_back(Place(a, rows[i], scroll, rows[i].kind == Kind::Heading ? HeadingTextW(rows[i].name.size()) : 0,
                                rows[i].name));
    return out;
}

std::string Problems(const std::vector<std::string>& v) {
    std::string s;
    for (auto& x : v) s += x + "\n";
    return s;
}

struct Screen {
    int w, h;
    const char* shape;
};
const Screen kScreens[] = {{1920, 1080, "16:9"},  {2560, 1440, "16:9"},  {3840, 2160, "16:9"}, {1280, 720, "16:9"},
                           {1920, 1200, "16:10"}, {2560, 1600, "16:10"}, {1680, 1050, "16:10"},
                           {2560, 1080, "21:9"},  {3440, 1440, "21:9"},  {1024, 768, "4:3"},   {1600, 1200, "4:3"}};

Area AreaFor(const Screen& s, bool cropped, bool raised = true) {
    Rect v = ScreenVisibleRect(s.w, s.h, cropped);
    return Measure(VisibleStage(true, v.l, v.t, v.w(), v.h()), raised);
}

// Everything a tab shows at `scroll` is checked; returns the problems. Also: every row's body of a column from the
// column's left edge to its right edge, headings starting there, a slider's pointed ends inside what the column draws
// (kColLeft..kArtRight); every box centred in a slot of the list (the same Y lines in every column).
std::vector<std::string> CheckAt(const Area& a, const std::vector<Row>& rows, const Fit& fit, double scroll) {
    Rect bar = ScrollBar(a, fit.cols);
    std::vector<Shown> shown = ShownAt(a, rows, scroll);
    std::vector<std::string> bad = Check(shown, a, fit.scrolls ? &bar : nullptr);
    for (auto& x : shown) {
        double l = a.ColX(x.col) + kBodyL, r = a.ColX(x.col) + kBodyR;
        if (std::fabs(x.body.l - l) > 0.01)
            bad.push_back(std::format("'{}' left edge {:.2f}, column {:.2f}", x.name, x.body.l, l));
        if (x.kind != Kind::Heading && std::fabs(x.body.r - r) > 0.01)
            bad.push_back(std::format("'{}' right edge {:.2f}, column {:.2f}", x.name, x.body.r, r));
        if (x.box.l < a.ColX(x.col) + kColLeft - 0.01 || x.box.r > a.ColX(x.col) + kArtRight + 0.01)
            bad.push_back(std::format("'{}' drawn past its column ({})", x.name, Str(x.box)));
        double slot = ((x.box.t + x.box.b) / 2 - a.top + scroll) / kSlot - 0.5;
        if (std::fabs(slot - std::round(slot)) > 0.001)
            bad.push_back(std::format("'{}' not centred in a slot ({:.3f})", x.name, slot));
    }
    return bad;
}
}  // namespace

TEST_CASE("Mod Settings: every tab is a grid on the screen at 16:9, 16:10, 21:9 and 4:3, shown whole or cropped") {
    for (auto& sc : kScreens)
        for (bool cropped : {false, true})
            for (bool hudCustom : {false, true})
                for (bool raised : {true, false}) {
                Area a = AreaFor(sc, cropped, raised);
                std::string where = std::format("{}x{} ({}) {}, HUD layout rows {}, tab strip {}", sc.w, sc.h, sc.shape,
                                                cropped ? "cropped" : "whole", hudCustom ? "shown" : "hidden",
                                                raised ? "raised" : "at the game's place");
                CAPTURE(where);
                REQUIRE(a.cols >= 2);
                CHECK(Inside(a.List(), a.vis));
                CHECK(a.Slots() * kSlot <= a.Room() + 0.01);
                for (const char* tab : settings::Groups()) {
                    CAPTURE(tab);
                    std::vector<Row> rows = TabRows(tab, hudCustom);
                    REQUIRE(!rows.empty());
                    Fit fit = Arrange(rows, a.cols, a.Slots());
                    CHECK(fit.cols <= a.cols);
                    CHECK(fit.scrolls == (fit.slots > a.Slots()));
                    // Headings: in the slot right above the first row of their section, in its column.
                    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
                        if (rows[i].kind != Kind::Heading || rows[i].hidden) continue;
                        int first = NextShown(rows, i);
                        REQUIRE(first >= 0);
                        CAPTURE(rows[i].name);
                        CHECK(rows[first].kind != Kind::Heading);
                        CHECK(rows[first].col == rows[i].col);
                        CHECK(rows[first].slot == rows[i].slot + 1);
                    }
                    // Every column on the common grid: a heading in its title slot, or the slot empty above its
                    // first row; no lone row of a section where the tab fits (a tab that scrolls may need one).
                    std::string grid = Problems(GridProblems(rows, fit));
                    if (fit.orphans > 0) CHECK(fit.scrolls);
                    if (!fit.scrolls) CHECK_MESSAGE(grid.empty(), grid);
                    else CHECK_MESSAGE(grid.find("starts with") == std::string::npos, grid);
                    // At the top, scrolled to every row (as the keys and the focus do), and at the end.
                    std::string bad = Problems(CheckAt(a, rows, fit, 0));
                    CHECK_MESSAGE(bad.empty(), bad);
                    double scroll = 0, deepest = 0;
                    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
                        if (!rows[i].focusable) continue;
                        scroll = ScrollTo(rows, i, scroll, a.Room(), fit.height);
                        deepest = std::max(deepest, scroll);
                        CAPTURE(rows[i].name);
                        CHECK(States(rows, scroll, a.Room())[i] == kShown);
                        bad = Problems(CheckAt(a, rows, fit, scroll));
                        CHECK_MESSAGE(bad.empty(), bad);
                    }
                    // The end of the tallest column is reached too.
                    CHECK(deepest == doctest::Approx(std::max(0.0, fit.height - a.Room())));
                }
                }
}

TEST_CASE("Mod Settings: 16:9 has three columns, all on screen, and short tabs use all of them") {
    for (auto& sc : {Screen{1920, 1080, "16:9"}, Screen{2560, 1440, "16:9"}}) {
        Area a = AreaFor(sc, false);
        CHECK(a.cols == 3);
        CHECK(a.pitch == kPitch);
        CHECK(a.x0 == kPaneX + kRowX);  // where the game's own rows are
        CHECK(a.ColX(2) + kColRight <= kStageW - kMargin);
        CHECK(a.top == kRaisedListTop);  // the tab strip raised: 9 slots
        CHECK(a.bottom == kListBottom);
        CHECK(a.Slots() == 9);
        CHECK(IconRect(a, 0).b < a.top);
        CHECK(kStripY - kStripRaise + 128 * 0.68 < a.top);  // the raised box's dark part ends above the list
        Area game = AreaFor(sc, false, false);  // the strip at the game's place (not found): 8 slots
        CHECK(game.top == kListTop);
        CHECK(game.Slots() == 8);
        CHECK(IconRect(game, 0).t == doctest::Approx(kSelY + 4));
        // Every tab but Accessibility fits without scrolling, every column on the common grid, sections whole (Cheats: its untitled
        // toggles, 9 rows, go on in the next column, 7 + 2).
        for (const char* tab : settings::Groups()) {
            CAPTURE(tab);
            std::vector<Row> rows = TabRows(tab, false);
            Fit fit = Arrange(rows, a.cols, a.Slots());
            // Accessibility holds more than the page: its settings stay together and it scrolls, whole sections, four slots.
            const bool full = std::string_view(tab) == "Accessibility";
            CHECK(fit.scrolls == full);
            if (full) CHECK(fit.slots <= 13);
            CHECK(fit.orphans == 0);
            CHECK(fit.splits == (std::string_view(tab) == "Cheats" ? 1 : 0));
            std::string grid = Problems(GridProblems(rows, fit));
            CHECK_MESSAGE(grid.empty(), grid);
            int shown = 0;
            for (auto& r : rows) shown += !r.hidden;
            if (shown > a.Slots() && std::string_view(tab) != "Camera") CHECK(fit.cols == a.cols);
        }
    }
}

TEST_CASE("Mod Settings: every tab's icon fits in the tab strip, on screen") {
    auto tabs = settings::Groups();
    CHECK(tabs.size() == 7);  // Graphics, Camera, Controller, Interface, General, Accessibility, Cheats
    CHECK(std::string(tabs.back()) == "Cheats");
    const int all = static_cast<int>(tabs.size());
    for (auto& sc : kScreens)
        for (auto [cropped, n] : {std::pair{false, all}, {true, all}, {false, all - 1}, {true, all - 1}}) {  // - 1: ShowTab = 0
            Area a = AreaFor(sc, cropped);
            const double rk = RightKeyX(112, n);
            const Span keys = StripSpan(n, 112, rk, false), pad = StripSpan(n, 112, rk, true);
            const double dark = keys.r;
            CHECK(pad.l < 112 + kLeftKeyL);  // both arrow buttons inside the dark part ...
            CHECK(pad.r > rk + kRightKeyR);
            CHECK(kSelX + kIconInset - (112 + kLeftKeyR) == doctest::Approx(rk + kRightKeyL - (IconRight(n - 1) - kIconInset)));  // ... evenly
            for (int k = 0; k < n; ++k) {
                CAPTURE(k);
                CHECK(IconRight(k) + kStripPad <= dark + 1e-9);  // in the box's dark part, before its ragged end
                CHECK(kSelX + kSelStep * k >= kStripBoxL);
                Rect icon{kSelX + kSelStep * k, a.iconY, IconRight(k), a.iconY + kSelSize};
                CHECK(Inside(icon, a.vis));
                if (k > 0) CHECK_FALSE(Overlap(IconRect(a, k), IconRect(a, k - 1)));
            }
        }
    const Span at = StripPlace({105, 554});
    CHECK(at.l + kStripDarkStart * (at.r - at.l) == doctest::Approx(105));
    CHECK(at.l + kStripDarkEnd * (at.r - at.l) == doctest::Approx(554));
}

TEST_CASE("Mod Settings: a mouse press on a row in view never moves it") {
    Area a = AreaFor({2560, 1440, "16:9"}, false);
    std::vector<Row> rows = TabRows("Accessibility", false);
    Fit fit = Arrange(rows, a.cols, a.Slots());
    REQUIRE(fit.scrolls);
    for (double scroll = 0; scroll <= fit.height - a.Room() + 0.5; scroll += kSlot)
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            if (!rows[i].focusable || rows[i].hidden) continue;
            const bool in = rows[i].slot * kSlot >= scroll - 0.5 && (rows[i].slot + 1) * kSlot <= scroll + a.Room() + 0.5;
            if (in) CHECK(ScrollTo(rows, i, scroll, a.Room(), fit.height, true) == scroll);
        }
}

TEST_CASE("Mod Settings: the v0.6.0 layout (rows read at x 0) is caught by the check") {
    Area a = AreaFor({2560, 1440, "16:9"}, false);
    std::vector<Row> rows = TabRows("Graphics", false);
    Arrange(rows, a.cols, a.Slots());
    std::vector<Shown> shown = ShownAt(a, rows, 0);
    for (auto& s : shown)
        if (s.kind != Kind::Heading) {  // the rows at pane x 0 + col * 385 instead of -203
            s.x += -kRowX;
            s.box = Offset(s.box, -kRowX, 0);
            s.body = Offset(s.body, -kRowX, 0);
        }
    std::string all = Problems(Check(shown, a, nullptr));
    CAPTURE(all);
    CHECK(all.find("off the screen") != std::string::npos);
    CHECK(all.find("starts at x") != std::string::npos);
}

TEST_CASE("Mod Settings: rows off the grid or of another width are caught") {
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    std::vector<Row> rows = TabRows("Cheats", false);
    Arrange(rows, a.cols, a.Slots());
    std::vector<Shown> shown = ShownAt(a, rows, 0);
    REQUIRE(shown.size() > 3);
    CHECK(Problems(Check(shown, a, nullptr)).empty());
    std::vector<size_t> rowsAt;  // rows (not headings) shown
    for (size_t i = 0; i < shown.size(); ++i)
        if (shown[i].kind != Kind::Heading) rowsAt.push_back(i);
    REQUIRE(rowsAt.size() > 2);
    auto moved = shown;
    moved[rowsAt[1]].box = Offset(moved[rowsAt[1]].box, 0, 7);  // a row 7 px low
    CHECK(Problems(Check(moved, a, nullptr)).find("off the grid") != std::string::npos);
    moved = shown;
    moved[rowsAt[1]].body.r += 30;  // a row wider than its column
    CHECK(Problems(Check(moved, a, nullptr)).find("ends at x") != std::string::npos);
    // The checkbox rows as they were (stretched over the slider rows' pointed ends, in-game screenshot 2026-12-03): a
    // checkbox row and a slider row of one column then start and end at other x.
    std::vector<Row> mixed(3);
    mixed[0].kind = Kind::Toggle, mixed[1].kind = Kind::Slider, mixed[2].kind = Kind::Toggle;
    for (auto& r : mixed) r.focusable = true;
    Arrange(mixed, 3, 8);
    shown = ShownAt(a, mixed, 0);
    REQUIRE(shown.size() == 3);
    CHECK(Problems(Check(shown, a, nullptr)).empty());
    Rect art = Offset(BoxOf(Kind::Slider), ClipX(a, mixed[1]), 0);
    for (int i : {0, 2}) shown[i].body.l = art.l, shown[i].body.r = art.r;
    std::string old = Problems(Check(shown, a, nullptr));
    CHECK(old.find("starts at x") != std::string::npos);
    CHECK(old.find("ends at x") != std::string::npos);
}

TEST_CASE("Mod Settings: a tab too long for the columns scrolls, its headings move with their rows") {
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    std::vector<Row> rows;
    for (int s = 0; s < 12; ++s) {
        Row h;
        h.kind = Kind::Heading;
        h.name = std::format("Section {}", s);
        rows.push_back(h);
        for (int i = 0; i < 6; ++i) {
            Row r;
            r.kind = (i + s) % 3 ? Kind::Toggle : Kind::Slider;
            r.focusable = true;
            r.name = std::format("Row {}.{}", s, i);
            rows.push_back(r);
        }
    }
    Fit fit = Arrange(rows, a.cols, a.Slots());
    CHECK(fit.scrolls);
    CHECK(fit.cols == a.cols);
    double scroll = 0;
    for (int dir : {1, -1})  // down through every row, then back up
        for (int k = 0; k < static_cast<int>(rows.size()); ++k) {
            int i = dir > 0 ? k : static_cast<int>(rows.size()) - 1 - k;
            if (!rows[i].focusable) continue;
            scroll = ScrollTo(rows, i, scroll, a.Room(), fit.height);
            CHECK(std::fabs(scroll / kSlot - std::round(scroll / kSlot)) < 1e-6);  // whole slots
            std::vector<int> st = States(rows, scroll, a.Room());
            CAPTURE(rows[i].name);
            CHECK(st[i] == kShown);
            for (int j = 0; j < static_cast<int>(rows.size()); ++j) {
                if (rows[j].kind != Kind::Heading || st[j] != kShown) continue;
                CHECK(st[NextShown(rows, j)] == kShown);  // never a heading without its first row
            }
            // The first row of a section in its column comes in with its heading.
            if (i > 0 && rows[i - 1].kind == Kind::Heading && rows[i - 1].col == rows[i].col) CHECK(st[i - 1] == kShown);
            // Per column, the focusable rows just outside the area are focus stand-ins.
            for (int c = 0; c < fit.cols; ++c) {
                int above = -1, below = -1;
                for (int j = 0; j < static_cast<int>(rows.size()); ++j) {
                    if (rows[j].col != c || rows[j].kind == Kind::Heading || st[j] == kShown) continue;
                    if (rows[j].y < scroll) above = j;
                    else if (below < 0) below = j;
                }
                if (above >= 0) CHECK(st[above] == kStandIn);
                if (below >= 0) CHECK(st[below] == kStandIn);
            }
            std::string bad = Problems(CheckAt(a, rows, fit, scroll));
            CHECK_MESSAGE(bad.empty(), bad);
        }
}

TEST_CASE("Mod Settings: sections stay together where they fit, a split section goes on without a heading") {
    auto make = [](std::initializer_list<int> sizes) {
        std::vector<Row> rows;
        for (int n : sizes) {
            Row h;
            h.kind = Kind::Heading;
            h.name = "S";
            rows.push_back(h);
            for (int i = 0; i < n; ++i) {
                Row r;
                r.kind = i % 2 ? Kind::Slider : Kind::Toggle;
                r.focusable = true;
                rows.push_back(r);
            }
        }
        return rows;
    };
    // Three sections of 5 rows (6 slots each): one per column.
    auto rows = make({5, 5, 5});
    Fit fit = Arrange(rows, 3, 8);
    CHECK(fit.cols == 3);
    CHECK(fit.slots == 6);
    CHECK(fit.splits == 0);
    CHECK(rows[6].col == 1);  // the second heading starts column 2
    CHECK(rows[6].slot == 0);
    CHECK(rows[12].col == 2);
    // One section of 20 rows over three columns of 8: its rows go on at the top of columns 2 and 3, no heading there
    // (review in game 2026-12-03: no "<section> (cont.)" titles).
    rows = make({20});
    fit = Arrange(rows, 3, 8);
    CHECK(fit.cols == 3);
    CHECK(fit.splits == 2);
    int headings = 0;
    for (auto& r : rows) headings += r.kind == Kind::Heading;
    CHECK(headings == 1);
    for (int c = 1; c < 3; ++c) {
        int first = FirstInColumn(rows, c);
        REQUIRE(first >= 0);
        CHECK(rows[first].kind != Kind::Heading);
        CHECK(rows[first].slot == 1);  // under the column's empty title slot
    }
    CHECK(Problems(GridProblems(rows, fit)).empty());
    // No lone row: a section of 3 that would leave its last row alone at the next column's top moves whole; a section
    // of 8 rows in columns of 8 goes 6 + 2, not 7 + 1.
    rows = make({4, 3});
    Flow f = FlowItems(rows, 8, false);
    CHECK(f.orphans == 0);
    CHECK(rows[5].col == 1);  // the second heading (in slot 5 it would keep 2 rows, its third alone) starts column 2
    CHECK(rows[5].slot == 0);
    rows = make({8});
    f = FlowItems(rows, 8, false);  // heading + 6, then 2 under an empty title slot
    CHECK(f.orphans == 0);
    CHECK(rows[6].col == 0);
    CHECK(rows[7].col == 1);
    CHECK(rows[7].slot == 1);
    // A tab's untitled first rows start under an empty title slot.
    std::vector<Row> lead(3);
    lead[0].kind = Kind::Toggle, lead[1].kind = Kind::Heading, lead[2].kind = Kind::Slider;
    FlowItems(lead, 8, true);
    CHECK(lead[0].slot == 1);
    CHECK(lead[1].slot == 2);
    // No column ends with a heading.
    rows = make({3, 6, 2, 6, 4, 1, 5});
    for (bool keep : {true, false}) {
        FlowItems(rows, 8, keep);
        for (int i = 0; i < static_cast<int>(rows.size()); ++i)
            if (rows[i].kind == Kind::Heading) CHECK(rows[NextShown(rows, i)].col == rows[i].col);
    }
}

TEST_CASE("Mod Settings: hidden rows take no slot, a section with none shown loses its heading") {
    std::vector<Row> rows(5);
    rows[0].kind = Kind::Heading;
    rows[1].kind = Kind::Toggle;
    rows[1].focusable = true;
    rows[2].kind = Kind::Heading;
    rows[3].kind = Kind::Slider;
    rows[3].hidden = true;
    rows[4].kind = Kind::Slider;
    rows[4].hidden = true;
    Fit fit = Arrange(rows, 3, 8);
    CHECK(fit.cols == 1);
    CHECK(rows[2].hidden);
    CHECK(fit.slots == 2);
    std::vector<int> st = States(rows, 0, 350);
    CHECK(st[0] == kShown);
    CHECK(st[1] == kShown);
    CHECK(st[2] == kHidden);
    CHECK(st[3] == kHidden);
    rows[3].hidden = rows[4].hidden = false;  // shown again (HUD layout preset Custom): the heading comes back
    Arrange(rows, 3, 8);
    CHECK_FALSE(rows[2].hidden);
}

TEST_CASE("Mod Settings: checkbox, slider and heading share the column's edges; every kind is centred in a slot") {
    // Checkbox and slider rows: their bodies (the dark backing) from the column's left edge to its right edge; a
    // slider's pointed ends reach past it on both sides, inside what the column draws.
    for (Kind k : {Kind::Toggle, Kind::Slider}) {
        CHECK(ClipDX(k) + BodyOf(k).l == doctest::Approx(kBodyL));
        CHECK(ClipDX(k) + BodyOf(k).r == doctest::Approx(kBodyR));
        CHECK(BoxOf(k).h() < kSlot);
        CHECK(BoxOf(k).t == BodyOf(k).t);
        CHECK(BoxOf(k).b == BodyOf(k).b);
    }
    CHECK(ClipDX(Kind::Slider) + BoxOf(Kind::Slider).l < kBodyL - 15);
    CHECK(ClipDX(Kind::Slider) + BoxOf(Kind::Slider).l == doctest::Approx(kColLeft));
    CHECK(ClipDX(Kind::Slider) + BoxOf(Kind::Slider).r > kBodyR + 15);
    CHECK(ClipDX(Kind::Slider) + BoxOf(Kind::Slider).r == doctest::Approx(kArtRight));
    CHECK(BoxOf(Kind::Toggle).l == BodyOf(Kind::Toggle).l);
    CHECK(ClipDX(Kind::Heading) + BoxOf(Kind::Heading, 80).l == doctest::Approx(kBodyL));
    // Checkbox rows at the game's own size (their label field and checkbox need the width), slider rows narrowed to
    // it and flattened to fit a slot with a gap; their label then a little wider than tall, no more.
    CHECK(ClipScale(Kind::Toggle) == doctest::Approx(1.0));
    CHECK(ClipScale(Kind::Slider) == doctest::Approx(300.0 / 313.0));
    CHECK(ClipScaleY(Kind::Slider) * (kSliderBody.b - kSliderBody.t) < kSlot - 1);
    CHECK(ClipScale(Kind::Slider) / ClipScaleY(Kind::Slider) < 1.1);
    CHECK(kMinPitch > kArtRight - kColLeft);  // neighbouring columns' pointed ends never meet
    std::vector<Row> rows(5);
    Kind kinds[] = {Kind::Heading, Kind::Toggle, Kind::Slider, Kind::Toggle, Kind::Slider};
    for (int i = 0; i < 5; ++i) {
        rows[i].kind = kinds[i];
        rows[i].focusable = kinds[i] != Kind::Heading;
    }
    Arrange(rows, 3, 8);
    for (int i = 0; i < 5; ++i) {
        CHECK(rows[i].slot == i);
        CHECK(rows[i].y + rows[i].h / 2 == doctest::Approx((i + 0.5) * kSlot));
    }
}

TEST_CASE("Mod Settings: a cropped screen moves the columns in and fits fewer of them") {
    // 4:3 with the movie filling the screen: stage x 160..1120 visible.
    Area a = AreaFor({1024, 768, "4:3"}, true);
    CHECK(a.vis.l == doctest::Approx(160));
    CHECK(a.vis.r == doctest::Approx(1120));
    CHECK(a.x0 + kColLeft >= a.vis.l + kMargin - 0.01);
    CHECK(a.cols == 2);
    CHECK(a.ColX(a.cols - 1) + kColRight <= a.vis.r - kMargin + 0.01);
    // 16:10 filling the screen: x 64..1216, three columns.
    a = AreaFor({1920, 1200, "16:10"}, true);
    CHECK(a.cols == 3);
    CHECK(a.pitch >= kMinPitch);
    CHECK(a.ColX(2) + kColRight <= a.vis.r - kMargin + 0.01);
    // Unknown visible rect: the whole stage.
    Rect v = VisibleStage(false, 0, 0, 0, 0);
    CHECK(v.r == kStageW);
    CHECK(v.b == kStageH);
}

TEST_CASE("Mod Settings: the tooltip goes right below its row (above near the bottom), never over it, inside the screen") {
    for (auto& sc : kScreens)
        for (bool cropped : {false, true}) {
            Area a = AreaFor(sc, cropped);
            Rect in{a.vis.l + kMargin, a.vis.t + kMargin, a.vis.r - kMargin, a.vis.b - kMargin};
            for (int c = 0; c < a.cols; ++c)
                for (int slot = 0; slot < a.Slots(); ++slot)
                    for (double h : {30.0, 60.0, 110.0}) {
                        Rect row{a.ColX(c) + kBodyL, a.top + slot * kSlot + 5, a.ColX(c) + kBodyR,
                                 a.top + (slot + 1) * kSlot - 5};
                        Rect tip = TipPlace(TipRoom(a), row, kTipTextW + 12, h, true);
                        CAPTURE(c);
                        CAPTURE(slot);
                        CAPTURE(h);
                        CHECK(Inside(tip, in));
                        CHECK(tip.b <= a.bottom + 0.01);  // never under the page's bottom band
                        CHECK_FALSE(Overlap(tip, row));  // the row's own text stays readable
                        CHECK(tip.w() == doctest::Approx(kTipTextW + 12));
                        if (row.b + kTipGap + h <= std::min(in.b, a.bottom))
                            CHECK(tip.t == doctest::Approx(row.b + kTipGap));  // below
                        else CHECK(tip.b == doctest::Approx(row.t - kTipGap));  // near the bottom: above
                        if (row.l + kTipInset + tip.w() <= in.r) CHECK(tip.l == doctest::Approx(row.l + kTipInset));
                        else CHECK(tip.r == doctest::Approx(in.r));  // the last column: moved in
                    }
            // The tab icons: the tab's name right above its icon.
            for (int k = 0; k < 6; ++k) {
                Rect icon = IconRect(a, k);
                Rect tip = TipPlace(a.vis, icon, 90, 27);
                CAPTURE(k);
                CHECK(Inside(tip, in));
                CHECK(tip.b == doctest::Approx(icon.t - kTipGap));
                CHECK(tip.l == doctest::Approx(std::max(in.l, icon.l + kTipInset)));  // the first icon: kept off the edge
                if (k > 0) CHECK_FALSE(Overlap(icon, IconRect(a, k - 1)));
            }
        }
    // No room above (a row at the top of the screen): below it; no room either way: at the top, inside the screen.
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    Rect row{a.ColX(0) + kBodyL, 20, a.ColX(0) + kBodyR, 50};
    Rect tip = TipPlace(a.vis, row, 312, 40);
    CHECK(tip.t == doctest::Approx(row.b + kTipGap));
    tip = TipPlace(a.vis, {100, 300, 400, 420}, 312, 400);
    CHECK(Inside(tip, {kMargin, kMargin, kStageW - kMargin, kStageH - kMargin}));
}

TEST_CASE("Mod Settings: whose tooltip shows, with the mouse and with the controller") {
    // The mouse: what is under it, not after a key press.
    CHECK(TipFor(false, false, 2, 5, false).key == 5);
    CHECK(TipFor(false, false, 2, 5, true).key == -1);
    CHECK(TipFor(false, false, 2, -1, false).key == -1);
    // The controller: the focused row, also with the pointer left on another one; no row focused: none.
    CHECK(TipFor(true, false, 2, 5, true).key == 2);
    CHECK(TipFor(true, false, 2, -1, false).key == 2);
    CHECK(TipFor(true, false, -1, 5, true).key == -1);
    CHECK(TipFor(true, false, 2, -1, true).delay > TipFor(false, false, 2, 5, false).delay);
    // A row waits for its new key or button: none.
    CHECK(TipFor(true, true, 2, 5, false).key == -1);
    CHECK(TipFor(false, true, 2, 5, false).key == -1);
}

TEST_CASE("Mod Settings: tooltips at the largest menu text size (150 %) stay inside the screen") {
    for (auto& sc : kScreens)
        for (bool cropped : {false, true}) {
            Area a = AreaFor(sc, cropped);
            Rect in{a.vis.l + kMargin, a.vis.t + kMargin, a.vis.r - kMargin, a.vis.b - kMargin};
            for (int c = 0; c < a.cols; ++c)
                for (int slot = 0; slot < a.Slots(); ++slot) {
                    Rect row{a.ColX(c) + kBodyL, a.top + slot * kSlot + 5, a.ColX(c) + kBodyR,
                             a.top + (slot + 1) * kSlot - 5};
                    Rect tip = TipPlace(TipRoom(a), row, kTipTextW * 1.5 + 12, 120, true);
                    CHECK(Inside(tip, in));
                    CHECK(tip.b <= a.bottom + 0.01);
                    CHECK_FALSE(Overlap(tip, row));
                }
        }
}

TEST_CASE("Mod Settings: the mouse wheel and the scroll indicator scroll a tab by whole slots, to both ends") {
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    double room = a.Room(), height = 13 * kSlot, end = height - room;
    REQUIRE(end > 0);
    // The wheel: a slot per notch (Windows counts up = +), clamped to the ends.
    CHECK(WheelScroll(0, -1, height, room) == doctest::Approx(kSlot));
    CHECK(WheelScroll(kSlot, 1, height, room) == doctest::Approx(0));
    CHECK(WheelScroll(0, 1, height, room) == 0);
    CHECK(WheelScroll(0, -100, height, room) == doctest::Approx(end));
    // The indicator: its thumb inside the track, at the top at 0 and at the bottom at the end; a dragged thumb puts
    // the tab at whole slots from the top to the end.
    Rect bar = ScrollBar(a, 3);
    for (double s : {0.0, kSlot, end}) {
        Rect th = Thumb(a, 3, height, s);
        CHECK(Inside(th, bar));
        CHECK(th.h() >= kMinThumb);
    }
    CHECK(Thumb(a, 3, height, 0).t == doctest::Approx(bar.t));
    CHECK(Thumb(a, 3, height, end).b == doctest::Approx(bar.b));
    CHECK(ScrollAtPointer(a, 3, height, bar.t) == 0);
    CHECK(ScrollAtPointer(a, 3, height, bar.b) == doctest::Approx(end));
    double last = -1;
    for (double y = bar.t; y <= bar.b; y += 3) {
        double s = ScrollAtPointer(a, 3, height, y);
        CHECK(std::fabs(s / kSlot - std::round(s / kSlot)) < 1e-6);
        CHECK(s >= last);
        last = s;
    }
    CHECK(ScrollAtPointer(a, 3, room, bar.b) == 0);  // a tab that fits doesn't scroll
}

TEST_CASE("Mod Settings: Cheats and Graphics start without a section title, HUD hide rows show with any preset") {
    // Cheats: Enable cheats and the toggles under no title (no "Toggles"); Graphics: the preset row under none.
    for (const char* tab : {"Cheats", "Graphics"}) {
        CAPTURE(tab);
        std::vector<Row> rows = TabRows(tab, false);
        REQUIRE(!rows.empty());
        CHECK(rows[0].kind != Kind::Heading);
        for (auto& r : rows) CHECK(r.name != "Toggles");
        for (auto& r : rows) CHECK(r.name != "Preset");
    }
    // Interface: the HUD part rows (Auto / Always shown / Hidden) are there with the HUD layout preset at any value;
    // only the parts' X / Y / size rows wait for Custom.
    std::vector<Row> rows = TabRows("Interface", false);
    for (const char* name : {"Health bars", "Potions", "Gilt and Boatman coins", "Gear icon", "Minimap", "Button prompts", "Boss health",
                             "Combo counter", "Target reticle", "Soul Splitter prompt", "Wrath quick menu"}) {
        CAPTURE(name);
        bool shown = false;
        for (auto& r : rows) shown |= !r.hidden && r.name == name;
        CHECK(shown);
    }
}

TEST_CASE("Mod Settings: the Controller tab has the master switch, a row per action, reset and stick swap, and fits 16:9") {
    auto tabs = settings::Groups();
    REQUIRE(tabs.size() >= 3);
    CHECK(std::string(tabs[1]) == "Camera");
    CHECK(std::string(tabs[2]) == "Controller");  // right after Camera
    std::vector<Row> rows = TabRows("Controller", false);
    REQUIRE(!rows.empty());
    CHECK(rows[0].name == "Controller remapping");  // first, under no title
    bool swap = false, reset = false;
    int actions = 0;
    for (auto& r : rows) {
        if (r.kind == Kind::Heading) continue;
        CHECK_FALSE(r.hidden);
        CHECK(r.padButton < 0);
        if (r.name == "Jump" || r.name == "Dust" || r.name == "Secondary weapon") {
            ++actions;
            CHECK(r.kind == Kind::Toggle);  // a checkbox-style row: choose, then press a button
        }
        swap |= r.name == "Swap sticks";
        reset |= r.name == "Reset controller buttons";
    }
    CHECK(swap);
    CHECK(reset);
    CHECK(actions == 3);
    // An action row's text stays left of its button icon: the action names and the gear stepping texts.
    for (auto& i : padbinds::kInfo) {
        CAPTURE(i.label);
        CHECK(std::string_view(i.label).size() <= kPadActionChars);
    }
    for (const char* t : kGearStepText) CHECK(std::string_view(t).size() <= kPadActionChars);
    for (int x : {(int)padbinds::GearLeft, (int)padbinds::GearRight, (int)padbinds::Wrath}) {
        REQUIRE(padbinds::HoldRowText(x));
        CHECK(std::string_view(padbinds::HoldRowText(x)).size() <= kPadActionChars);
    }
    for (auto& r : TabRows("Camera", true)) CHECK(r.name != "Controller remapping");
    Area a = AreaFor(Screen{1920, 1080, "16:9"}, false);
    Fit fit = Arrange(rows, a.cols, a.Slots());
    CHECK_FALSE(fit.scrolls);
    CHECK(fit.splits == 0);
    CHECK(fit.orphans == 0);
}

TEST_CASE("Mod Settings: a controller row's icons sit on its label line, inside its body, apart") {
    Rect body = BodyOf(Kind::Slider);
    Rect own = PadIconOf(false), chosen = PadIconOf(true);
    for (const Rect& r : {own, chosen}) {
        CHECK(r.w() == doctest::Approx(kPadIcon));
        CHECK(Inside(r, body));
        CHECK(r.t >= body.t);
    }
    CHECK(own.r < chosen.l - 200);
    // The row's text starts after the left icon: the label field (SWF x 18) plus the indent (3 spaces, at least 5 px
    // each at the label's 24 px font).
    CHECK(own.r < (18 + 3 * 5) * ClipScale(Kind::Slider));
}

TEST_CASE("Mod Settings: the Controller tab's icons are bigger than before, rows apart, never stretched") {
    namespace pr = accessinput::padremap;
    for (int b = 0; b <= pr::kDPadAll; ++b) {
        CAPTURE(b);
        const Rect box = PadIconOfToggle(b);
        CHECK(box.h() < kSlot);  // never into the next row
        CHECK(box.r <= kToggleBody.r);
        const Rect d = PadIconDrawn(b);
        const double w = b == pr::Back ? 64 : b >= pr::LB && b <= pr::RT ? 128 : b == pr::Start ? 32 : 64, h = b == pr::Back ? 32 : w;
        const Rect at = FitDrawn(box, d, w, h);
        CHECK(at.w() / w == doctest::Approx(at.h() / h));
        const Rect seen{at.l + d.l * at.w(), at.t + d.t * at.h(), at.l + d.r * at.w(), at.t + d.b * at.h()};
        CHECK(seen.l >= box.l - .01);
        CHECK(seen.r <= box.r + .01);
        CHECK(seen.h() <= box.h() + .01);
        CHECK(std::max(seen.w() / box.w(), seen.h() / box.h()) == doctest::Approx(1));  // was 20 of 28 px and the clear margin
    }
    // The gear row: right of its text, inside the row, evenly apart.
    const int sets[3][3] = {{pr::LB, pr::kDPadAll, -1}, {pr::kDPadAll, -1, -1}, {pr::LB, pr::RT, pr::RB}};
    const Rect body = BodyOf(Kind::Slider);
    for (auto& b : sets)
        for (int i = 0; i < 3 && b[i] >= 0; ++i) {
            const bool plus = b[1] >= 0;
            const Rect g = PadIconOfGear(b, i, plus);
            CHECK(g.r <= body.r - kGearEnd + .01);
            CHECK(g.l > body.l + 150);  // right of "Gear buttons:"
            if (i == 2 || b[i + 1] < 0) CHECK(g.r == doctest::Approx(body.r - kGearEnd));
            if (i > 1) CHECK(g.l - PadIconOfGear(b, i - 1, plus).r == doctest::Approx(kGearGap));
            if (i == 1) {
                CHECK(PadPlusOf(b).l - PadIconOfGear(b, 0, true).r == doctest::Approx(kGearGap));
                CHECK(g.l - PadPlusOf(b).r == doctest::Approx(kGearGap));
            }
        }
}

TEST_CASE("Mod Settings: the title names the open tab, its band makes room for the longest one") {
    CHECK(TitleOf("Mod Settings", "Cheats") == "Mod Settings: Cheats");
    CHECK(TitleOf("Mod Settings", "") == "Mod Settings");
    CHECK(TitleOf("Mod Settings", "Cheats").substr(TabNameStart("Mod Settings", "Cheats")) == "Cheats");  // the blue part
    CHECK(TabNameStart("Mod Settings", "") == TitleOf("Mod Settings", "").size());                      // nothing to colour
    CHECK(BandShift(306) == 0.0);  // "Mod Settings" alone: the band stays as the game has it
    for (double r : {400.0, 515.0, 560.0}) {
        CAPTURE(r);
        CHECK(kBandClear + BandShift(r) == doctest::Approx(r + kBandGap));
        CHECK(kBandEnd + BandShift(r) < 1280 - kMargin - 320);  // left of a development build's version line
    }
}

TEST_CASE("Mod Settings: the version line sits in the top right corner, on screen, clear of the page") {
    for (bool cropped : {false, true})
        for (auto [w, h] : {std::pair{2560.0, 1440.0}, {1920.0, 1200.0}, {3440.0, 1440.0}, {1024.0, 768.0}}) {
            Rect sv = ScreenVisibleRect(w, h, cropped);
            Rect vis = VisibleStage(true, sv.l, sv.t, sv.w(), sv.h());
            Rect r = VersionPlace(vis, 320, 30);  // a development build's longer text
            CAPTURE(w);
            CAPTURE(cropped);
            CHECK(Inside(r, vis));
            CHECK(r.r == doctest::Approx(vis.r - kMargin));
            CHECK(r.t == doctest::Approx(vis.t + kMargin));
            CHECK(r.l > 580);      // right of the title's brush stroke (ends near x 580)
            CHECK(r.b < kListTop);  // above the rows
        }
}
