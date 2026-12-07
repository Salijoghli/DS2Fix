// Mod Settings layout preview: draws every tab of the native Mod Settings page (src/menu/modpage.cpp) as the layout
// maths place it (src/modpagelogic.h: the same Measure / Arrange / positions as the page and its unit tests), with the
// registry's row texts (src/modpagetabs.h), for the screens the unit tests use, the movie shown whole (letterboxed) or
// cropped (filling the screen). Placement only: dark boxes for the rows (checkbox, button, slider with its pointed
// ends), the section titles, the tab strip and icons, the scroll indicator when a tab scrolls, the list area and the
// stage's edge; no game art.
//
// Usage: modpreview [out_dir]   (default: build/modpreview next to the executable's build folder)
// Writes <tab>_<W>x<H>_<whole|cropped>.svg (Interface also with the HUD layout preset at Custom: _custom, the rows
// Setting::visible shows; the Controller tab's button rows with dots where the game's button icons go), one
// index.html showing them all, and prints each tab's layout (columns, slots, how, lone rows) per screen.
// Built with the unit tests (CMake target modpreview); see docs/development.md.

#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "modpagelogic.h"
#include "modpagetabs.h"
#include "settings.h"

using namespace modpagelogic;

namespace {
struct Screen {
    int w, h;
    const char* shape;
};
// As tests/test_modpage.cpp kScreens.
const Screen kScreens[] = {{1920, 1080, "16:9"},  {2560, 1440, "16:9"},  {3840, 2160, "16:9"}, {1280, 720, "16:9"},
                           {1920, 1200, "16:10"}, {2560, 1600, "16:10"}, {1680, 1050, "16:10"},
                           {2560, 1080, "21:9"},  {3440, 1440, "21:9"},  {1024, 768, "4:3"},   {1600, 1200, "4:3"}};

std::string Esc(std::string_view s) {
    std::string o;
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}

std::string RectSvg(const Rect& r, const char* fill, const char* extra = "") {
    return std::format("<rect x='{:.1f}' y='{:.1f}' width='{:.1f}' height='{:.1f}' fill='{}' {}/>\n", r.l, r.t, r.w(),
                       r.h(), fill, extra);
}
std::string Text(double x, double y, double size, const char* fill, std::string_view text, const char* extra = "") {
    return std::format("<text x='{:.1f}' y='{:.1f}' font-size='{:.1f}' fill='{}' font-family='Georgia, serif' {}>{}</text>\n",
                       x, y, size, fill, extra, Esc(text));
}

// One tab on one screen: an SVG in stage units (viewBox = the visible stage), at the screen's size.
std::string Draw(const Screen& sc, bool cropped, const std::vector<const char*>& tabs, int tab, bool custom,
                 std::string& summary) {
    Rect v = ScreenVisibleRect(sc.w, sc.h, cropped);
    Area a = Measure(VisibleStage(true, v.l, v.t, v.w(), v.h()));
    std::vector<TabItem> rows = TabItems(tabs[tab], custom);
    Fit fit = Arrange(rows, a.cols, a.Slots());
    std::vector<int> st = States(rows, 0, a.Room());
    summary = std::format("{} column(s), {} of {} slots, {}{}{}", fit.cols, fit.slots, a.Slots(), fit.how,
                          fit.splits ? std::format(", {} split(s)", fit.splits) : std::string(),
                          fit.orphans ? std::format(", {} LONE ROW(S)", fit.orphans) : std::string());
    std::string o = std::format(
        "<svg xmlns='http://www.w3.org/2000/svg' width='{}' height='{}' viewBox='{:.2f} {:.2f} {:.2f} {:.2f}'>\n",
        sc.w, sc.h, v.l, v.t, v.w(), v.h());
    o += RectSvg(v, "#000");                                  // outside the stage (letterbox)
    o += RectSvg({0, 0, kStageW, kStageH}, "#7d8085");        // the stage: the page's grey backdrop
    o += RectSvg(a.vis, "none", "stroke='#ff0' stroke-width='1' stroke-dasharray='6 4'");  // what the screen shows
    // Screen title and tab strip (its icon box, the icons, the current one lit).
    o += RectSvg({-3, 60, 470, 150}, "#111", "opacity='0.85'");
    o += Text(106, 118, 37, "#fff", "Mod Settings");
    o += RectSvg({kStripBoxL + 12, a.iconY + 2, kStripBoxR - 12, a.iconY + 60}, "#0b0b0b");
    for (int k = 0; k < static_cast<int>(tabs.size()); ++k) {
        Rect ic{kSelX + kSelStep * k + 12, a.iconY + 12, kSelX + kSelStep * k + 52, a.iconY + 50};
        o += RectSvg(ic, k == tab ? "#3d7bff" : "#555", "rx='6'");
        o += Text(ic.l + 12, ic.b - 10, 20, "#fff", std::string(1, tabs[k][0]));
    }
    // The list area.
    o += RectSvg(a.List(), "none", "stroke='#4af' stroke-width='1' stroke-dasharray='3 3'");
    for (size_t i = 0; i < rows.size(); ++i) {
        if (st[i] != kShown) continue;
        const TabItem& r = rows[i];
        double textW = r.kind == Kind::Heading ? HeadingTextW(r.name.size()) : 0;
        Shown s = Place(a, r, 0, textW, r.name);
        if (r.kind == Kind::Heading) {
            o += Text(s.body.l, s.body.b - 6, 27, "#f2f2f2", r.name);
            continue;
        }
        if (r.kind == Kind::Slider) {
            double my = (s.body.t + s.body.b) / 2;
            o += std::format("<polygon points='{:.1f},{:.1f} {:.1f},{:.1f} {:.1f},{:.1f} {:.1f},{:.1f} {:.1f},{:.1f} "
                             "{:.1f},{:.1f}' fill='#0b0b0b'/>\n",
                             s.box.l, my, s.body.l, s.body.t, s.body.r, s.body.t, s.box.r, my, s.body.r, s.body.b,
                             s.body.l, s.body.b);
            o += Text(s.body.l + 17 + (r.padButton >= 0 ? 15 : 0), s.body.t + 21, 21, "#cfcfcf", r.name);
            if (r.padButton >= 0) {  // where the controller glyphs go (the game's art: dots here)
                for (bool chosen : {false, true}) {
                    Rect ic = Offset(PadIconOf(chosen), s.body.l - BodyOf(Kind::Slider).l,
                                     s.body.t - BodyOf(Kind::Slider).t);
                    o += std::format("<circle cx='{:.1f}' cy='{:.1f}' r='{:.1f}' fill='{}'/>\n", (ic.l + ic.r) / 2,
                                     (ic.t + ic.b) / 2, ic.w() / 2, chosen ? "#2d8a3e" : "#c9a227");
                }
            }
            Rect bar{s.body.l + 17, s.body.b - 12, s.body.r - 17, s.body.b - 7};
            o += RectSvg(bar, "#3a3a3a");
            o += RectSvg({bar.l, bar.t, bar.l + bar.w() * 0.4, bar.b}, "#bbb");
        } else {
            o += RectSvg(s.body, "#0b0b0b");
            o += Text(s.body.l + 17, s.body.b - 6, 24, "#cfcfcf", r.name);
            if (!r.button) o += RectSvg({s.body.r - 31, s.body.t + 3, s.body.r - 9, s.body.t + 25}, "#2d6bff", "rx='3'");
        }
    }
    if (fit.scrolls) {
        o += RectSvg(ScrollBar(a, fit.cols), "#000", "opacity='0.45'");
        o += RectSvg(Thumb(a, fit.cols, fit.height, 0), "#c8c8c8");
    }
    o += Text(v.l + 8, v.b - 8, 14, "#ff0",
              std::format("{}x{} {} {} - {}{}: {}", sc.w, sc.h, sc.shape, cropped ? "cropped" : "whole", tabs[tab],
                          custom ? " (optional rows shown)" : "", summary));
    o += "</svg>\n";
    return o;
}
}  // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    fs::path out = argc > 1 ? fs::path(argv[1]) : fs::path("build/modpreview");
    fs::create_directories(out);
    auto tabs = settings::Groups();
    std::string index =
        "<!doctype html><meta charset='utf-8'><title>Mod Settings layout preview</title><style>body{background:#222;"
        "color:#ddd;font-family:sans-serif}img{width:640px;margin:4px;border:1px solid #444}h2{margin:16px 4px 4px}"
        "</style>\n";
    int lone = 0;
    for (auto& sc : kScreens)
        for (bool cropped : {false, true}) {
            index += std::format("<h2>{}x{} ({}) {}</h2>\n", sc.w, sc.h, sc.shape, cropped ? "cropped" : "whole");
            for (int t = 0; t < static_cast<int>(tabs.size()); ++t)
                for (bool custom : {false, true}) {
                    if (custom && std::string_view(tabs[t]) != "Interface") continue;
                    std::string summary;
                    std::string svg = Draw(sc, cropped, tabs, t, custom, summary);
                    std::string name = std::format("{}{}_{}x{}_{}.svg", tabs[t], custom ? "_custom" : "", sc.w, sc.h,
                                                   cropped ? "cropped" : "whole");
                    std::ofstream(out / name, std::ios::binary) << svg;
                    index += std::format("<img src='{}' title='{}'>\n", name, Esc(summary));
                    std::printf("%-26s %s\n", name.c_str(), summary.c_str());
                    lone += summary.find("LONE") != std::string::npos;
                }
        }
    std::ofstream(out / "index.html", std::ios::binary) << index;
    std::printf("%s: %s\n", (out / "index.html").string().c_str(), lone ? "some tabs have lone rows" : "ok");
    return 0;
}
