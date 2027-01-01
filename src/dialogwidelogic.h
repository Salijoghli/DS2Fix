#pragma once
// The game's dialogs (the pause menu and other lists, the Yes / No popups) on screens wider than 16:9
// (fixes/dialogwide.cpp). Pure maths, unit tested (tests/test_dialogwide.cpp).
//
// Both movies have a 1280 x 720 stage, shown whole and centred in the viewport their control gets. The list's window
// (script class ui_core/genericselection) has a fixed Size of 1280 x 720, scaled by the screen's height and placed at
// 0,0, so on a wider screen its viewport is a 16:9 box at the left edge: 1920x1080 of 2560x1080, 2560x1440 of 3440x1440.
// The popup's window has the screen's size (AnchorRelSize), as every other menu's. The list's viewport becomes the
// whole screen too.
//
// The big item popup (InfoDialog: "Reaper Form", issue #6) has the same fault: its window has the screen's size, but the
// movie's control in it a fixed 1280 x 720. A scan of every window in scripts.obsp for that Size gave the others
// (Panel below). Anything else that gets the 16:9 box is only logged (fixes/dialogwide.cpp).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace dialogwide {
// Cover: the menus' background picture (Menu_BG), drawn bigger so that it fills the screen, proportions kept. Stretch: the
// wipe between menus, stretched over the width. Page: the character menu's pages, whose half black layer over that
// background is as wide as the stage. Backdrop: screens with a background of their own as their first layer (the save list,
// the autosave notice, the credits): that layer is drawn bigger. Start: the "Start Game" screen, MainMenu: the title menu.
// Map: the map screen, whose plain background is too low on wide screens.
enum class Kind { Other, List, Popup, Panel, ShadedPanel, Cover, Stretch, Page, Backdrop, Start, MainMenu, Map };

// What a movie is, from its file name (_root._url). Panel: only centred, no shade drawn by DS2Fix.
inline Kind KindOf(std::string url) {
    for (auto& c : url) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (size_t at; (at = url.find("%5f")) != std::string::npos;) url.replace(at, 3, "_");
    auto has = [&](const char* s) { return url.find(s) != std::string::npos; };
    if (has("genericselection")) return Kind::List;
    if (has("genericpopup")) return Kind::Popup;
    // The shop's "Random Item" and quest reward popups: panels with the question popup's shade, as wide as the stage.
    if (has("genericitempopup") || has("merchantquestreward")) return Kind::ShadedPanel;
    for (const char* s : {"infodialog", "imagedialog", "sharddialog", "3paneldialog", "weaponupgradedialog", "ingamedialog",
                          "deathmenu", "titlesequence", "challenge_"})
        if (has(s)) return Kind::Panel;
    if (has("startmenu_gamedata") || has("autosavenotification") || has("/credits") || url == "credits") return Kind::Backdrop;
    if (has("startmenu")) return Kind::Start;
    if (has("mainmenu")) return Kind::MainMenu;
    if (has("menu_bg")) return Kind::Cover;
    if (has("menutransition")) return Kind::Stretch;
    if (has("charactermenu_")) return Kind::Page;
    if (has("chroniclemenu_quest.") || url.ends_with("chroniclemenu_quest")) return Kind::Map;
    return Kind::Other;
}

constexpr double kStageW = 1280.0, kStageH = 720.0;

struct Box {
    int l = 0, t = 0, w = 0, h = 0;
};

// The menus' black title and button bars run off a 16:9 screen; on a wider one their ends stand in the picture. The solid part
// of each bar (stage units, measured 2026-12-18 at 2560x1080) and where its end may be covered: the bar goes on from `from`
// to the screen's edge, on the left or (`right`) on the right.
struct Bar {
    double from = 0, top = 0, bottom = 0;
    bool right = false;
};
struct Bars {
    Bar bar[2];
    int count = 0;
    bool inPage = false;  // drawn inside m_PageMC, above the movie's own background
};
inline Bars BarsOf(std::string url) {
    for (auto& c : url) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (size_t at; (at = url.find("%5f")) != std::string::npos;) url.replace(at, 3, "_");
    const auto has = [&](const char* s) { return url.find(s) != std::string::npos; };
    if (has("sh_navigationbar")) return {{{-12, 624.5, 658.5, false}, {1272, 624.5, 658.5, true}}, 2};
    if (has("startmenu_gamedata")) return {{{-80, 74.5, 129, false}}, 1, true};
    if (has("tomemenu")) return {{{-80, 40, 95, false}}, 1};
    if (has("merchantmenu")) return {{{1300, 39, 92, true}}, 1};
    if (has("blackrootmenu")) return {{{1278, 46, 95.5, true}}, 1};
    if (has("charactermenu_options")) return {{{1, 68.5, 132.5, false}}, 1};  // Options, Mod Settings: lower
    if (has("charactermenu_") || has("chroniclemenu_quest")) return {{{1, 31.5, 98.5, false}}, 1};
    return {};
}
// The rough ink edge of such a bar: how far (units) it is off the straight line at its n-th point; the same every time.
inline double InkEdge(int n) {
    const unsigned h = (static_cast<unsigned>(n) * 2654435761u) >> 16;
    return (h % 100) / 100.0 * 2 - 1 + (h % 11 == 0 ? 1.5 : 0);
}

// The level-up box of possessed items (inventory, _root.m_LevelUp): its shade is a white rectangle 1284 units wide, from -1,
// whose timeline rests at 51 / 256 (read from the movie).
constexpr double kLevelUpLeft = -1, kLevelUpRight = 1283, kLevelUpAlpha = 51 / 256.0;
// Above that shade: under it, its first unit shows as a pale line in the title bar's end.
constexpr int kLevelUpDepth = 1000;

// Wider than 16:9 by at least 2 pixels (1366x768 is "16:9"). Nothing is changed on any other screen.
inline bool Wide(int bufferW, int bufferH) {
    return bufferW > 0 && bufferH > 0 && bufferW - bufferH * kStageW / kStageH >= 2.0;
}

// A dialog's viewport: true (and the whole screen in `out`) when the game gave the 16:9 box at the left edge.
inline bool Fix(const Box& b, int bufferW, int bufferH, Box& out) {
    if (!Wide(bufferW, bufferH) || b.l != 0 || b.t != 0 || b.w <= 0 || b.w >= bufferW) return false;
    const double want = bufferH * kStageW / kStageH;
    if (b.h < bufferH - 1 || b.h > bufferH || b.w < want - 2 || b.w > want + 2) return false;
    out = {0, 0, bufferW, bufferH};
    return true;
}

// Room beside the stage on each side, in stage units (0 at 16:9 and narrower): what the shade has to cover.
inline double SideRoom(int bufferW, int bufferH) {
    return Wide(bufferW, bufferH) ? (bufferW * kStageH / bufferH - kStageW) / 2 : 0;
}

// _root's place and size (stage units, percent) so that a 1280 x 720 picture fills a wider screen, about its middle.
struct Span {
    double x = 0, y = 0, sx = 100, sy = 100;
};
inline Span Fill(int bufferW, int bufferH, bool keepProportions) {
    Span s;
    if (!Wide(bufferW, bufferH)) return s;
    const double k = bufferW * kStageH / (bufferH * kStageW);
    s.x = -SideRoom(bufferW, bufferH);
    s.sx = 100 * k;
    if (keepProportions) s.y = -(k - 1) * kStageH / 2, s.sy = 100 * k;
    return s;
}

// Where a layer of opacity `alpha` ends at stage x `edge` (the rest of it left of it, or right of it with `rightOf`), and
// the same colour goes on beside it. Scaleform softens the layer's edge over a pixel, so that one pixel gets just enough
// (`alpha`, over `from`..`to`) to end up like the rest; from `rest` outwards the full opacity. Stage units.
struct Seam {
    double from = 0, to = 0, alpha = 0, rest = 0;
};
inline Seam SeamAt(double edge, bool rightOf, double alpha, int bufferW, int bufferH) {
    const double u = bufferH / kStageH, room = SideRoom(bufferW, bufferH);
    const double px = (room + edge) * u;
    const double first = rightOf ? std::ceil(px - 1e-6) - 1 : std::floor(px + 1e-6);  // the pixel the edge runs through
    const double covered = rightOf ? first + 1 - px : px - first;
    Seam s;
    s.alpha = 1 - (1 - alpha) / (1 - alpha * std::clamp(covered, 0.0, 1.0));
    s.from = first / u - room;
    s.to = (first + 1) / u - room;
    s.rest = rightOf ? s.from : s.to;
    return s;
}
}  // namespace dialogwide
