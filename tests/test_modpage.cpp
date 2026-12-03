// The native Mod Settings page's layout (src/modpagelogic.h): every tab of the registry, at the screen shapes players
// use, with the Options movie shown whole or cropped, is a grid inside the screen: every row of a column with the same
// left and right edge, every row and heading in one slot on the same Y lines in every column, headings right above
// their rows (a section going on in the next column gets its heading there again), nothing over anything else; a tab
// that doesn't fit scrolls to every row. The tooltip goes next to its row, on screen, never over it.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "modpagelogic.h"
#include "settings.h"

using namespace modpagelogic;

namespace {
struct Row : Item {
    std::string name;
};

// A tab's rows as menu/modpage.cpp builds them: section by section (sections in the order they first appear), a
// heading before each named section. hudCustom: the HUD layout part rows shown (Setting::visible: only with the HUD
// layout preset Custom), else hidden.
std::vector<Row> TabRows(std::string_view tab, bool hudCustom) {
    auto& all = settings::All();
    std::vector<std::string_view> sections;
    for (auto& s : all)
        if (settings::TabOf(s.group) == tab && s.page) {
            auto sec = settings::SectionOf(s.group);
            if (std::find(sections.begin(), sections.end(), sec) == sections.end()) sections.push_back(sec);
        }
    std::vector<Row> rows;
    for (auto sec : sections) {
        if (!sec.empty()) {
            Row h;
            h.kind = Kind::Heading;
            h.name = std::string(sec);
            rows.push_back(h);
        }
        for (auto& s : all) {
            if (settings::TabOf(s.group) != tab || settings::SectionOf(s.group) != sec || !s.page) continue;
            Row r;
            bool slider = s.kind == settings::Kind::Float || s.kind == settings::Kind::Int ||
                          s.kind == settings::Kind::Choice;
            r.kind = slider ? Kind::Slider : Kind::Toggle;
            r.hidden = s.visible != nullptr && !hudCustom;
            r.focusable = !r.hidden;
            r.name = s.label;
            rows.push_back(r);
        }
    }
    return rows;
}

std::vector<Shown> ShownAt(const Area& a, const std::vector<Row>& rows, const Fit& fit, double scroll) {
    std::vector<int> st = States(rows, scroll, a.Room());
    std::vector<Shown> out;
    for (size_t i = 0; i < rows.size(); ++i)
        if (st[i] == kShown)
            out.push_back(Place(a, rows[i], scroll, rows[i].kind == Kind::Heading ? HeadingTextW(rows[i].name.size()) : 0,
                                rows[i].name));
    for (auto& c : fit.conts)
        if (ContShown(rows, c, scroll, a.Room())) {
            std::string name = rows[c.heading].name + " (cont.)";
            out.push_back(PlaceCont(a, c.col, scroll, HeadingTextW(name.size()), name));
        }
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

Area AreaFor(const Screen& s, bool cropped) {
    Rect v = ScreenVisibleRect(s.w, s.h, cropped);
    return Measure(VisibleStage(true, v.l, v.t, v.w(), v.h()));
}

// Everything a tab shows at `scroll` is checked; returns the problems. Also: every row of a column from the column's
// left edge to its right edge, headings starting there; every box centred in a slot of the list (the same Y lines in
// every column).
std::vector<std::string> CheckAt(const Area& a, const std::vector<Row>& rows, const Fit& fit, double scroll) {
    Rect bar = ScrollBar(a, fit.cols);
    std::vector<Shown> shown = ShownAt(a, rows, fit, scroll);
    std::vector<std::string> bad = Check(shown, a, fit.scrolls ? &bar : nullptr);
    for (auto& x : shown) {
        double l = a.ColX(x.col) + kBodyL, r = a.ColX(x.col) + kBodyR;
        if (std::fabs(x.box.l - l) > 0.01) bad.push_back(std::format("'{}' left edge {:.2f}, column {:.2f}", x.name, x.box.l, l));
        if (x.kind != Kind::Heading && std::fabs(x.box.r - r) > 0.01)
            bad.push_back(std::format("'{}' right edge {:.2f}, column {:.2f}", x.name, x.box.r, r));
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
            for (bool hudCustom : {false, true}) {
                Area a = AreaFor(sc, cropped);
                std::string where = std::format("{}x{} ({}) {}, HUD layout rows {}", sc.w, sc.h, sc.shape,
                                                cropped ? "cropped" : "whole", hudCustom ? "shown" : "hidden");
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
                    // A column that starts inside a section shows that section's heading again in its first slot.
                    for (int c = 1; c < fit.cols; ++c) {
                        int first = FirstInColumn(rows, c);
                        if (first < 0 || rows[first].kind == Kind::Heading) continue;
                        bool named = false;
                        for (int j = first - 1; j >= 0 && !named; --j)
                            if (rows[j].kind == Kind::Heading) named = !rows[j].hidden;
                        int conts = 0;
                        for (auto& k : fit.conts) conts += k.col == c;
                        CAPTURE(c);
                        CHECK(conts == (named ? 1 : 0));
                        if (named) CHECK(rows[first].slot == 1);
                    }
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
        CHECK(a.top == kListTop);
        CHECK(a.bottom == kListBottom);
        CHECK(a.Slots() == 8);
        for (const char* tab : {"Graphics", "Controls"}) {
            CAPTURE(tab);
            std::vector<Row> rows = TabRows(tab, false);
            Fit fit = Arrange(rows, a.cols, a.Slots());
            CHECK_FALSE(fit.scrolls);
            int shown = 0;
            for (auto& r : rows) shown += !r.hidden;
            if (shown > a.Slots()) CHECK(fit.cols == a.cols);  // spread over the three columns
        }
    }
}

TEST_CASE("Mod Settings: the v0.6.0 layout (rows read at x 0) is caught by the check") {
    Area a = AreaFor({2560, 1440, "16:9"}, false);
    std::vector<Row> rows = TabRows("Graphics", false);
    Fit fit = Arrange(rows, a.cols, a.Slots());
    std::vector<Shown> shown = ShownAt(a, rows, fit, 0);
    for (auto& s : shown)
        if (s.kind != Kind::Heading) {  // the rows at pane x 0 + col * 385 instead of -203
            s.x += -kRowX;
            s.box = Offset(s.box, -kRowX, 0);
        }
    std::string all = Problems(Check(shown, a, nullptr));
    CAPTURE(all);
    CHECK(all.find("off the screen") != std::string::npos);
    CHECK(all.find("starts at x") != std::string::npos);
}

TEST_CASE("Mod Settings: rows off the grid or of another width are caught") {
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    std::vector<Row> rows = TabRows("Cheats", false);
    Fit fit = Arrange(rows, a.cols, a.Slots());
    std::vector<Shown> shown = ShownAt(a, rows, fit, 0);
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
    moved[rowsAt[1]].box.r += 30;  // a row wider than its column
    CHECK(Problems(Check(moved, a, nullptr)).find("ends at x") != std::string::npos);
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

TEST_CASE("Mod Settings: sections stay together where they fit, a split section repeats its heading") {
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
    CHECK(fit.conts.empty());
    CHECK(rows[6].col == 1);  // the second heading starts column 2
    CHECK(rows[6].slot == 0);
    CHECK(rows[12].col == 2);
    // One section of 20 rows over three columns of 8: its heading again at the top of columns 2 and 3.
    rows = make({20});
    fit = Arrange(rows, 3, 8);
    CHECK(fit.cols == 3);
    REQUIRE(fit.conts.size() == 2);
    CHECK(fit.conts[0].col == 1);
    CHECK(fit.conts[1].col == 2);
    CHECK(fit.conts[0].heading == 0);
    for (auto& r : rows)
        if (r.kind != Kind::Heading && r.col > 0 && FirstInColumn(rows, r.col) == static_cast<int>(&r - rows.data()))
            CHECK(r.slot == 1);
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
    for (Kind k : {Kind::Toggle, Kind::Slider}) {
        CHECK(ClipDX(k) + BoxOf(k).l == doctest::Approx(kBodyL));
        CHECK(ClipDX(k) + BoxOf(k).r == doctest::Approx(kBodyR));
        CHECK(BoxOf(k).h() < kSlot);
    }
    CHECK(ClipDX(Kind::Heading) + BoxOf(Kind::Heading, 80).l == doctest::Approx(kBodyL));
    CHECK(ClipScale(Kind::Toggle) == doctest::Approx(313.0 / 300.0));
    CHECK(ClipScale(Kind::Slider) == doctest::Approx(313.0 / 361.0));  // the pointed ends inside the column
    CHECK(ClipScaleY(Kind::Slider) == ClipScale(Kind::Slider));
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

TEST_CASE("Mod Settings: the tooltip goes next to its row, inside the screen, never over the row") {
    for (auto& sc : kScreens)
        for (bool cropped : {false, true}) {
            Area a = AreaFor(sc, cropped);
            Rect in{a.vis.l + kMargin, a.vis.t + kMargin, a.vis.r - kMargin, a.vis.b - kMargin};
            for (int c = 0; c < a.cols; ++c)
                for (int slot = 0; slot < a.Slots(); ++slot)
                    for (double h : {30.0, 60.0, 110.0}) {
                        Rect row{a.ColX(c) + kBodyL, a.top + slot * kSlot + 5, a.ColX(c) + kBodyR,
                                 a.top + (slot + 1) * kSlot - 5};
                        Rect tip = TipPlace(a.vis, row, kTipTextW + 12, h);
                        CAPTURE(c);
                        CAPTURE(slot);
                        CAPTURE(h);
                        CHECK(Inside(tip, in));
                        CHECK_FALSE(Overlap(tip, row));
                        CHECK(tip.w() == doctest::Approx(kTipTextW + 12));
                    }
        }
    // Room on the right: right of the row; none (the last column): left of it.
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    Rect row{a.ColX(0) + kBodyL, 300, a.ColX(0) + kBodyR, 330};
    CHECK(TipPlace(a.vis, row, 312, 40).l > row.r);
    row = {a.ColX(2) + kBodyL, 300, a.ColX(2) + kBodyR, 330};
    CHECK(TipPlace(a.vis, row, 312, 40).r < row.l);
}
