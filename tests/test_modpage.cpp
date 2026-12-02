// The native Mod Settings page's layout (src/modpagelogic.h): every tab of the registry, at the screen shapes players
// use, with the Options movie shown whole or cropped, must put its rows, headings, help box and legend inside the
// screen, headings right above their rows, nothing over anything else; a tab that doesn't fit scrolls to every row.
#include <doctest/doctest.h>

#include <algorithm>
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
        if (settings::TabOf(s.group) == tab) {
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
            if (settings::TabOf(s.group) != tab || settings::SectionOf(s.group) != sec) continue;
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

Area AreaFor(const Screen& s, bool cropped) {
    Rect v = ScreenVisibleRect(s.w, s.h, cropped);
    return Measure(VisibleStage(true, v.l, v.t, v.w(), v.h()));
}

// Everything a tab shows at `scroll` is checked; returns the problems.
std::vector<std::string> CheckAt(const Area& a, const std::vector<Row>& rows, const Fit& fit, double scroll,
                                 bool legend) {
    Rect bar = ScrollBar(a, fit.cols);
    return Check(ShownAt(a, rows, scroll), a, a.help ? &a.helpBox : nullptr, legend ? &a.legend : nullptr,
                 fit.scrolls ? &bar : nullptr);
}
}  // namespace

TEST_CASE("Mod Settings: every tab fits the screen at 16:9, 16:10, 21:9 and 4:3, shown whole or cropped") {
    for (auto& sc : kScreens)
        for (bool cropped : {false, true})
            for (bool hudCustom : {false, true}) {
                Area a = AreaFor(sc, cropped);
                std::string where = std::format("{}x{} ({}) {}, HUD layout rows {}", sc.w, sc.h, sc.shape,
                                                cropped ? "cropped" : "whole", hudCustom ? "shown" : "hidden");
                CAPTURE(where);
                REQUIRE(a.cols >= 2);
                CHECK(a.help);  // every shape has room for the help box
                CHECK(Inside(a.helpBox, a.vis));
                CHECK(Inside(a.List(), a.vis));
                for (const char* tab : settings::Groups()) {
                    CAPTURE(tab);
                    std::vector<Row> rows = TabRows(tab, hudCustom);
                    REQUIRE(!rows.empty());
                    Fit fit = Arrange(rows, a.cols, a.Room());
                    CHECK(fit.cols <= a.cols);
                    CHECK((fit.height <= a.Room() + 0.5) != fit.scrolls);
                    // Headings: right above the first row of their section, in its column.
                    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
                        if (rows[i].kind != Kind::Heading || rows[i].hidden) continue;
                        int first = NextShown(rows, i);
                        REQUIRE(first >= 0);
                        CAPTURE(rows[i].name);
                        CHECK(rows[first].kind != Kind::Heading);
                        CHECK(rows[first].col == rows[i].col);
                        CHECK(rows[first].y == doctest::Approx(rows[i].y + rows[i].h + rows[first].gap));
                    }
                    bool legend = false;
                    for (auto& s : settings::All()) legend |= settings::TabOf(s.group) == tab && s.restart;
                    // At the top, scrolled to every row (as the keys and the focus do), and at the end.
                    std::string bad = Problems(CheckAt(a, rows, fit, 0, legend));
                    CHECK_MESSAGE(bad.empty(), bad);
                    double scroll = 0, deepest = 0;
                    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
                        if (!rows[i].focusable) continue;
                        scroll = ScrollTo(rows, i, scroll, a.Room(), fit.height);
                        deepest = std::max(deepest, scroll);
                        CAPTURE(rows[i].name);
                        CHECK(States(rows, scroll, a.Room())[i] == kShown);
                        bad = Problems(CheckAt(a, rows, fit, scroll, legend));
                        CHECK_MESSAGE(bad.empty(), bad);
                    }
                    // The end of the tallest column is reached too.
                    CHECK(deepest == doctest::Approx(std::max(0.0, fit.height - a.Room())));
                }
            }
}

TEST_CASE("Mod Settings: 16:9 has three columns, all on screen; the Graphics tab needs no scrolling") {
    for (auto& sc : {Screen{1920, 1080, "16:9"}, Screen{2560, 1440, "16:9"}}) {
        Area a = AreaFor(sc, false);
        CHECK(a.cols == 3);
        CHECK(a.pitch == kPitch);
        CHECK(a.x0 == kPaneX + kRowX);  // where the game's own rows are
        CHECK(a.ColX(2) + kSliderBox.r <= kStageW - kMargin);
        CHECK(a.top == kListTop);
        CHECK(a.bottom == kListBottom);
        CHECK(Inside(a.helpBox, Rect{0, 0, kStageW, kStageH}));
        CHECK(a.helpBox.b <= a.legend.t);
        CHECK(a.legend.b <= a.top);
        std::vector<Row> rows = TabRows("Graphics", false);
        Fit fit = Arrange(rows, a.cols, a.Room());
        CHECK_FALSE(fit.scrolls);
        // Every row and heading of a column at that column's x, the heading 9.5 px left of its rows.
        for (auto& r : rows) {
            if (r.hidden) continue;
            CHECK(ClipX(a, r) == doctest::Approx(a.ColX(r.col) + (r.kind == Kind::Heading ? kHeadingX - kRowX : 0)));
        }
    }
}

TEST_CASE("Mod Settings: the v0.6.0 layout (rows read at x 0, help box from pane 0,0) is caught by the check") {
    Area a = AreaFor({2560, 1440, "16:9"}, false);
    std::vector<Row> rows = TabRows("Graphics", false);
    Arrange(rows, a.cols, a.Room());
    std::vector<Shown> shown = ShownAt(a, rows, 0);
    for (auto& s : shown)
        if (s.kind != Kind::Heading) {  // the rows at pane x 0 + col * 385 instead of -203
            s.x += -kRowX;
            s.box = Offset(s.box, -kRowX, 0);
        }
    Rect help = Offset(a.helpBox, kPaneX, kPaneY);
    auto bad = Check(shown, a, &help, nullptr, nullptr);
    std::string all = Problems(bad);
    CAPTURE(all);
    CHECK(all.find("off the screen") != std::string::npos);
    CHECK(all.find("not directly above") != std::string::npos);
    CHECK(all.find("help box off the screen") != std::string::npos);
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
    Fit fit = Arrange(rows, a.cols, a.Room());
    CHECK(fit.scrolls);
    CHECK(fit.cols == a.cols);
    double scroll = 0;
    for (int dir : {1, -1})  // down through every row, then back up
        for (int k = 0; k < static_cast<int>(rows.size()); ++k) {
            int i = dir > 0 ? k : static_cast<int>(rows.size()) - 1 - k;
            if (!rows[i].focusable) continue;
            scroll = ScrollTo(rows, i, scroll, a.Room(), fit.height);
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
            std::string bad = Problems(CheckAt(a, rows, fit, scroll, true));
            CHECK_MESSAGE(bad.empty(), bad);
        }
}

TEST_CASE("Mod Settings: sections stay together, compact spacing before splitting, never a heading at a column's end") {
    Area a = AreaFor({1920, 1080, "16:9"}, false);
    auto make = [](std::initializer_list<int> sizes) {
        std::vector<Row> rows;
        for (int n : sizes) {
            Row h;
            h.kind = Kind::Heading;
            rows.push_back(h);
            for (int i = 0; i < n; ++i) {
                Row r;
                r.kind = Kind::Toggle;
                r.focusable = true;
                rows.push_back(r);
            }
        }
        return rows;
    };
    // Three sections of 7 checkbox rows: one per column, normal spacing (7 * 31 + 6 * 10 + 30 + 8 = 315 <= 350).
    auto rows = make({7, 7, 7});
    Fit fit = Arrange(rows, 3, a.Room());
    CHECK(fit.cols == 3);
    CHECK(std::string(fit.spacing) == "normal");
    CHECK(rows[8].col == 1);  // the second heading starts column 2
    CHECK(rows[16].col == 2);
    // Three sections of 8: too tall with normal spacing (8 * 31 + 7 * 10 + 38 = 356), fits compact (8 * 31 + 35 + 42 = 325).
    rows = make({8, 8, 8});
    fit = Arrange(rows, 3, a.Room());
    CHECK(fit.cols == 3);
    CHECK_FALSE(fit.scrolls);
    CHECK(std::string(fit.how) == "sections kept together");
    CHECK(std::string(fit.spacing) == "compact");
    // No column ends with a heading.
    rows = make({3, 9, 2, 9, 4, 1, 6});
    for (bool keep : {true, false}) {
        FlowItems(rows, a.Room(), keep, kNormal);
        for (int i = 0; i < static_cast<int>(rows.size()); ++i)
            if (rows[i].kind == Kind::Heading) CHECK(rows[NextShown(rows, i)].col == rows[i].col);
    }
}

TEST_CASE("Mod Settings: hidden rows take no room, a section with none shown loses its heading") {
    std::vector<Row> rows(5);
    rows[0].kind = Kind::Heading;
    rows[1].kind = Kind::Toggle;
    rows[1].focusable = true;
    rows[2].kind = Kind::Heading;
    rows[3].kind = Kind::Slider;
    rows[3].hidden = true;
    rows[4].kind = Kind::Slider;
    rows[4].hidden = true;
    Fit fit = Arrange(rows, 3, 350);
    CHECK(fit.cols == 1);
    CHECK(rows[2].hidden);
    CHECK(fit.height == doctest::Approx(kHeadingH + kNormal.afterHeading + kToggleBox.h()));
    std::vector<int> st = States(rows, 0, 350);
    CHECK(st[0] == kShown);
    CHECK(st[1] == kShown);
    CHECK(st[2] == kHidden);
    CHECK(st[3] == kHidden);
    rows[3].hidden = rows[4].hidden = false;  // shown again (HUD layout preset Custom): the heading comes back
    Arrange(rows, 3, 350);
    CHECK_FALSE(rows[2].hidden);
}

TEST_CASE("Mod Settings: a cropped screen moves the columns in and fits fewer of them") {
    // 4:3 with the movie filling the screen: stage x 160..1120 visible.
    Area a = AreaFor({1024, 768, "4:3"}, true);
    CHECK(a.vis.l == doctest::Approx(160));
    CHECK(a.vis.r == doctest::Approx(1120));
    CHECK(a.x0 + kColLeft >= a.vis.l + kMargin - 0.01);
    CHECK(a.cols == 2);
    CHECK(a.ColX(a.cols - 1) + kColRight <= a.vis.r - kMargin + 0.01);
    CHECK(a.helpBox.r <= a.vis.r - kMargin + 0.01);
    // 16:10 filling the screen: x 64..1216, three columns closer together.
    a = AreaFor({1920, 1200, "16:10"}, true);
    CHECK(a.cols == 3);
    CHECK(a.pitch < kPitch);
    CHECK(a.pitch >= kMinPitch);
    CHECK(a.ColX(2) + kColRight <= a.vis.r - kMargin + 0.01);
    // Unknown visible rect: the whole stage.
    Rect v = VisibleStage(false, 0, 0, 0, 0);
    CHECK(v.r == kStageW);
    CHECK(v.b == kStageH);
}
