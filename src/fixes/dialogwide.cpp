// The game's dialogs on screens wider than 16:9 (issue #5, a bug of the game). See dialogwidelogic.h for the cause.
//
//   - ui_GenericSelection (the pause menu and the other lists): its viewport becomes the whole screen, so the movie
//     centres itself like the other menus. The control and its window get that width too (their rectangle decides
//     which mouse positions reach the movie). The left / top edge stays 0,0: the game hands the movie mouse positions in
//     screen pixels.
//   - that movie and ui_genericpopup (Yes / No): their dark shade is a 1280 x 720 rectangle, so it ended at the stage's
//     edges. The same black is drawn left and right of it: in the list inside the shade's own clip (m_PageMC depth 1),
//     where it fades in and out with it; in the popup, whose shade doesn't fade, on m_PageMC itself at the shade's 60 %.
//   - the item popup and the game's other full-screen panels (Kind::Panel, issue #6): the viewport only; they have no
//     full-screen shade.
//   - the menus' background (Menu_BG) and the wipe between menus (MenuTransition, MenuTransitionOut) end at the stage's
//     edges: their _root is made bigger (dialogwide::Fill).
//   - the map screen's plain background is a control of its own beside the movie's, drawn too low by the screen's extra
//     width: its vertical scale grows by that.
//   - the character menu's pages (Mod Settings too) lay a 50 % black rectangle over that background, as wide as the
//     stage: the same is drawn beside it, under everything else of the page.
//   - the level-up box of possessed items (inventory) lays a pale veil over the page, as wide as the stage: the same is drawn
//     beside it, inside the box, so it comes and goes with it.
#include "fixes/dialogwide.h"

#include <windows.h>
#include <cmath>
#include <format>
#include <iterator>
#include <string>
#include <utility>

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "testinput.h"

namespace fixes::dialogwide {
namespace {
using ::dialogwide::Box;
using ::dialogwide::Kind;
using ::dialogwide::kStageH;
using ::dialogwide::kStageW;

constexpr double kPopupShadeAlpha = 60;  // shape 7 of ui_genericpopup: black, alpha 153 / 255
constexpr double kCreditsLayer = 0.83;      // the credits' black layer (measured: 17 % of the background shows)
constexpr double kPageLayer = 127 / 255.0;  // the character menu pages' black layer
constexpr double kEdgeSmoothingOff = 2;  // Scaleform's edgeaaMode: 0 inherit, 1 on, 2 off, 3 disable
constexpr double kReach = 4000;          // drawn this far out (stage units); the viewport cuts it
constexpr const char* kDone = "_root.ds2fixShadeSides";

// UI control fields (UIFlashControl and its window; the draw at 0x140A0458C reads them through its getters).
constexpr size_t kFirstChild = 0x20, kNextSibling = 0x30;
constexpr size_t kParent = 0x18, kPos = 0x114, kSize = 0x11C, kScale = 0x130, kMovie = 0x188;
constexpr size_t kMovieUserData = 0x13A0;  // MovieImpl: its UIFlashControl (SetUserData, vtable +0x120)

struct Known {
    void* movie = nullptr;
    uint64_t frame = 0;
    Kind kind = Kind::Other;
    Box first;
    int firstW = 0;  // the screen's width then
    bool logged = false;
    double grown = 1;         // SpanLayers: how much bigger than the game's
    int draws = 0, checkedW = 0;  // SelfCheck
    int barsW = 0, barTries = 0;  // ExtendBars: the screen width they were drawn for
    int levelUpW = 0, levelUpTries = 0;  // LevelUpSides: the same
    int spanW = 0, spanH = 0;  // the screen _root was last sized for (0 = the game's own)
};
Known g_known[16];
unsigned g_next = 0;
Seen g_last;

Kind KindOf(void* root) {
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return Kind::Other;
    return ::dialogwide::KindOf(url);
}

// A movie DS2Fix doesn't know that gets the 16:9 box at the left edge: named once in the log (the next off-centre screen).
void LogUnknown(void* root, const Box& box, int bufferW, int bufferH) {
    static std::string seen[12];
    static size_t n = 0;
    std::string url;
    if (n >= std::size(seen) || !gfx::GetString(root, "_root._url", url)) return;
    for (size_t i = 0; i < n; ++i)
        if (seen[i] == url) return;
    seen[n++] = url;
    logger::Info("Menus: '{}' has a 16:9 area at the left edge ({}x{} of {}x{}), left as it is", url, box.w, box.h, bufferW,
                 bufferH);
}

// What the movie is: read once per showing (again after 2 frames without a draw: the address may be another's by then).
Known& Identify(void* movie, void* root, const Box& box, int bufferW, uint64_t frame) {
    Known* k = nullptr;
    for (auto& e : g_known)
        if (e.movie == movie) k = &e;
    if (!k || k->frame + 2 < frame) {
        if (!k) k = &g_known[g_next++ % std::size(g_known)];
        *k = {movie, frame, KindOf(root), box, bufferW};
    }
    if (k->firstW != bufferW) k->first = box, k->firstW = bufferW;  // a movie's very first draw is a 1280x720 one
    k->frame = frame;
    return *k;
}

// The control's and its window's width: the whole screen (see the top). 0 = not recognised, nothing written; else how
// many were set.
int WidenControl(void* movie, const Box& box, int bufferW) {
    __try {
        auto field = [](uint8_t* c, size_t at) { return reinterpret_cast<float*>(c + at); };
        auto* ctl = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(movie) + kMovieUserData);
        if (!ctl || *reinterpret_cast<void**>(ctl + kMovie) != movie) return 0;
        const float old = *field(ctl, kSize), scale = *field(ctl, kScale);
        if (!(scale > 0) || std::fabs(old * scale - box.w) > 1.5f) return 0;
        const float width = bufferW / scale;
        int n = 0;
        for (uint8_t* c = ctl; c && n < 4; c = *reinterpret_cast<uint8_t**>(c + kParent)) {
            if (std::fabs(*field(c, kSize) - old) > 1 || *field(c, kPos) != 0) break;  // a window of another size
            *field(c, kSize) = width;
            ++n;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The shade's sides, once per movie. False while the movie isn't far enough to have its shade.
bool ShadeSides(void* root, Kind kind) {
    double done = 0;
    if (gfx::GetNumber(root, kDone, done) && done != 0) return true;
    std::string clip = "_root.m_PageMC";
    if (kind == Kind::List) {
        gfx::Value depth = gfx::Value::Number(1 - 16384.0), shade;  // timeline depth 1
        const bool ok = gfx::InvokeResult(root, "_root.m_PageMC.getInstanceAtDepth", &depth, 1, shade) &&
                        (shade.type & 0x8F) == 10 && gfx::SetValue(root, "_root.m_PageMC.ds2fixShade", shade);
        gfx::ReleaseValue(shade);
        if (!ok) return false;
        clip += ".ds2fixShade";
    }
    double w = 0;
    if (!gfx::GetNumber(root, (clip + "._width").c_str(), w) || w < kStageW - 1) return false;
    auto num = [](double v) { return gfx::Value::Number(v); };
    gfx::Call(root, clip + ".beginFill", {num(0), num(kind == Kind::List ? 100 : kPopupShadeAlpha)});
    for (const auto& [x0, x1] : {std::pair{-kReach, 0.0}, std::pair{kStageW, kStageW + kReach}}) {
        gfx::Call(root, clip + ".moveTo", {num(x0), num(0)});
        gfx::Call(root, clip + ".lineTo", {num(x1), num(0)});
        gfx::Call(root, clip + ".lineTo", {num(x1), num(kStageH)});
        gfx::Call(root, clip + ".lineTo", {num(x0), num(kStageH)});
        gfx::Call(root, clip + ".lineTo", {num(x0), num(0)});
    }
    gfx::Call(root, clip + ".endFill");
    // Scaleform softens every shape's edge over a pixel: where two meet, a lighter line showed. Off for the shade.
    gfx::SetNumber(root, (clip + ".edgeaaMode").c_str(), kEdgeSmoothingOff);
    return gfx::SetNumber(root, kDone, 1);
}
bool IsSkills(void* root) {
    std::string url;
    return gfx::GetString(root, "_root._url", url) && url.find("Skills") != std::string::npos;
}

// Page: the half black layer's sides in a clip of their own under the page's first layer (timeline depth 0), once per
// movie. Not on _root itself: its edge smoothing would count for the whole page.
// Black (or `color`) of `alpha` beside the stage, from `left` / `right` outwards, in a clip of its own at `depth` of _root (or of
// `parent`, a clip whose origin is at x0, y0 of the stage).
bool Sides(void* root, double left, double right, double alpha, int depth, int bufferW, int bufferH, double color = 0,
           const std::string& parent = "_root", double x0 = 0, double y0 = 0) {
    auto num = [](double v) { return gfx::Value::Number(v); };
    gfx::Call(root, parent + ".createEmptyMovieClip", {gfx::Value::String("ds2fixSides"), num(depth)});
    const std::string clip = parent + ".ds2fixSides";
    double x = 0;
    if (!gfx::GetNumber(root, (clip + "._x").c_str(), x)) return false;
    auto fill = [&](double l, double r, double opacity) {
        gfx::Call(root, clip + ".beginFill", {num(color), num(opacity * 100)});
        gfx::Call(root, clip + ".moveTo", {num(l - x0), num(-y0)});
        gfx::Call(root, clip + ".lineTo", {num(r - x0), num(-y0)});
        gfx::Call(root, clip + ".lineTo", {num(r - x0), num(kStageH - y0)});
        gfx::Call(root, clip + ".lineTo", {num(l - x0), num(kStageH - y0)});
        gfx::Call(root, clip + ".lineTo", {num(l - x0), num(-y0)});
        gfx::Call(root, clip + ".endFill");
    };
    const auto l = ::dialogwide::SeamAt(left, true, alpha, bufferW, bufferH);
    const auto r = ::dialogwide::SeamAt(right, false, alpha, bufferW, bufferH);
    for (const auto& m : {l, r})
        if (m.alpha > 0.002) fill(m.from, m.to, m.alpha);
    fill(l.rest - kReach, l.rest, alpha);
    fill(r.rest, r.rest + kReach, alpha);
    gfx::SetNumber(root, (clip + ".edgeaaMode").c_str(), kEdgeSmoothingOff);
    return true;
}

bool PageSides(void* root, int bufferW, int bufferH) {
    double done = 0;
    if (gfx::GetNumber(root, kDone, done) && done != 0) return true;
    // The layer itself is 1280 units wide on the Skills page and 1290, from -7, on the others.
    const bool skills = IsSkills(root);
    if (!Sides(root, skills ? 0 : -7, skills ? kStageW : 1283, kPageLayer, -16384, bufferW, bufferH)) return false;
    return gfx::SetNumber(root, kDone, 1);
}

// The credits (a black layer over the background, under the text) and the death screen (solid black): the same beside the
// stage, over everything there, as neither has anything of its own outside it.
void TopSides(void* root, double alpha, int bufferW, int bufferH) {
    double done = 0;
    if (gfx::GetNumber(root, kDone, done) && done != 0) return;
    if (Sides(root, 0, kStageW, alpha, 900, bufferW, bufferH)) gfx::SetNumber(root, kDone, 1);
}

// Cover / Stretch: _root sized for this screen, once per showing and screen size; the game's own again at 16:9.
void SpanRoot(Known& k, void* root, int bufferW, int bufferH) {
    const bool wide = ::dialogwide::Wide(bufferW, bufferH);
    if (wide ? k.spanW == bufferW && k.spanH == bufferH : k.spanW == 0) return;
    const auto s = ::dialogwide::Fill(bufferW, bufferH, k.kind == Kind::Cover);
    bool ok = gfx::SetNumber(root, "_root._xscale", s.sx) && gfx::SetNumber(root, "_root._yscale", s.sy) &&
              gfx::SetNumber(root, "_root._x", s.x) && gfx::SetNumber(root, "_root._y", s.y);
    k.spanW = wide ? bufferW : 0;
    k.spanH = wide ? bufferH : 0;
    static int logs = 0;
    if (wide && logs < 12) {
        ++logs;
        logger::Info("Menus: {} sized for {}x{}: {:.1f} x {:.1f} % at {:.1f},{:.1f}{}",
                     k.kind == Kind::Cover ? "background" : "menu wipe", bufferW, bufferH, s.sx, s.sy, s.x, s.y,
                     ok ? "" : " FAILED");
    }
}

// The clip at `depth` of `parent`'s timeline, reachable as `alias` from then on. False: none there (yet), or a plain shape.
bool ClipAt(void* root, const std::string& parent, int depth, const std::string& alias) {
    gfx::Value d = gfx::Value::Number(depth - 16384.0), clip;
    const bool ok = gfx::InvokeResult(root, (parent + ".getInstanceAtDepth").c_str(), &d, 1, clip) && (clip.type & 0x8F) == 10 &&
                    gfx::SetValue(root, alias.c_str(), clip);
    gfx::ReleaseValue(clip);
    return ok;
}

// Makes a clip `ratio` times as big about the point cx, cy of its parent.
void Grow(void* root, const std::string& clip, double cx, double cy, double ratio, bool height) {
    auto mul = [&](const char* scale, const char* pos, double centre) {
        double v = 0;
        if (gfx::GetNumber(root, (clip + scale).c_str(), v)) gfx::SetNumber(root, (clip + scale).c_str(), v * ratio);
        if (gfx::GetNumber(root, (clip + pos).c_str(), v)) gfx::SetNumber(root, (clip + pos).c_str(), centre + (v - centre) * ratio);
    };
    mul("._xscale", "._x", cx);
    if (height) mul("._yscale", "._y", cy);
}

// Backdrop: the background is _root's first layer (timeline depth 1), a clip as big as the stage. Start: that layer
// holds the whole animated picture with the logo (its parts can't be told apart well enough to leave the logo), and the
// white flash over everything; the button keeps its size.
void SpanLayers(Known& k, void* root, int bufferW, int bufferH) {
    const double want = ::dialogwide::Fill(bufferW, bufferH, true).sx / 100, ratio = want / k.grown;
    if (std::fabs(ratio - 1) < 0.001) return;
    int n = 0;
    if (k.kind == Kind::Start) {
        if (!ClipAt(root, "_root", 1, "_root.ds2fixLayer")) return;  // not far enough yet
        Grow(root, "_root.ds2fixLayer", kStageW / 2, kStageH / 2, ratio, true), ++n;
        if (ClipAt(root, "_root", 176, "_root.ds2fixLayer")) Grow(root, "_root.ds2fixLayer", kStageW / 2, 0, ratio, false), ++n;
    } else {
        double w = 0, h = 0;
        if (!ClipAt(root, "_root", 1, "_root.ds2fixLayer") || !gfx::GetNumber(root, "_root.ds2fixLayer._width", w) ||
            !gfx::GetNumber(root, "_root.ds2fixLayer._height", h))
            return;
        if (k.grown == 1 && (w < kStageW - 10 || h < kStageH - 10)) {
            if (!k.logged) logger::Info("Menus: first layer {:.1f} x {:.1f}, not a background: left as it is", w, h);
            k.logged = true;
            return;
        }
        Grow(root, "_root.ds2fixLayer", kStageW / 2, kStageH / 2, ratio, true);
        n = 1;
    }
    k.grown = want;
    std::string url;
    gfx::GetString(root, "_root._url", url);
    logger::Info("Menus: background of '{}' ({} layer(s)) x{:.2f} for {}x{}", url, n, want, bufferW, bufferH);
}

// MainMenu: the black it fades in from (m_PageMC, timeline depth 31) is as wide as the stage: the same beside it, inside
// that clip, so it fades along. Gone after the fade's 12 frames.
void FadeSides(Known& k, void* root) {
    if (k.logged) return;
    const std::string clip = "_root.m_PageMC.ds2fixFade";
    if (!ClipAt(root, "_root.m_PageMC", 31, clip)) return;
    auto num = [](double v) { return gfx::Value::Number(v); };
    gfx::Call(root, clip + ".beginFill", {num(0), num(100)});
    for (const auto& [x0, x1] : {std::pair{-kReach, 0.0}, std::pair{kStageW, kStageW + kReach}}) {
        gfx::Call(root, clip + ".moveTo", {num(x0), num(0)});
        gfx::Call(root, clip + ".lineTo", {num(x1), num(0)});
        gfx::Call(root, clip + ".lineTo", {num(x1), num(kStageH)});
        gfx::Call(root, clip + ".lineTo", {num(x0), num(kStageH)});
        gfx::Call(root, clip + ".lineTo", {num(x0), num(0)});
    }
    gfx::Call(root, clip + ".endFill");
    gfx::SetNumber(root, (clip + ".edgeaaMode").c_str(), kEdgeSmoothingOff);
    k.logged = true;
    logger::Info("Menus: the title menu's fade covers the whole screen");
}

// The map screen: the controls beside the movie's in its window. The plain background (no movie: another class) as high
// as the window is scaled to fill it (its size alone changes nothing: the material is drawn by its scale). Returns the number
// of controls seen; `h`: its height, `set`: its vertical scale now.
int MapBackground(void* movie, double grow, float& h, float& set) {
    __try {
        auto* ctl = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(movie) + kMovieUserData);
        if (!ctl || *reinterpret_cast<void**>(ctl + kMovie) != movie) return 0;
        auto* win = *reinterpret_cast<uint8_t**>(ctl + kParent);
        if (!win) return 0;
        const float winH = *reinterpret_cast<float*>(win + kSize + 4);
        int n = 0;
        for (auto* c = *reinterpret_cast<uint8_t**>(win + kFirstChild); c && n < 16;
             c = *reinterpret_cast<uint8_t**>(c + kNextSibling), ++n) {
            if (*reinterpret_cast<void**>(c) == *reinterpret_cast<void**>(ctl) || set > 0) continue;
            float& ch = *reinterpret_cast<float*>(c + kSize + 4);
            if (n == 0) h = ch;
            if (std::fabs(ch - winH) > 1) continue;
            float& scaleY = *reinterpret_cast<float*>(c + kScale + 4);
            if (std::fabs(scaleY - *reinterpret_cast<float*>(c + kScale)) < 0.001f) scaleY = static_cast<float>(scaleY * grow);
            set = scaleY;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// One bar's end, drawn in `clip`, whose origin is at x0, y0 of the stage and which is `scale` percent of its size.
void DrawBar(void* root, const std::string& clip, const ::dialogwide::Bar& b, double room, double x0, double y0, double scale) {
    auto num = [](double v) { return gfx::Value::Number(v); };
    constexpr double kStep = 5;
    const double dir = b.right ? 1 : -1, end = b.right ? kStageW + room + 20 : -room - 20;
    const int n = static_cast<int>(std::ceil(std::fabs(end - b.from) / kStep));
    auto at = [&](const char* fn, double x, double y) {
        gfx::Call(root, clip + fn, {num((x - x0) * 100 / scale), num((y - y0) * 100 / scale)});
    };
    gfx::Call(root, clip + ".beginFill", {num(0), num(100)});
    at(".moveTo", b.from, b.top);
    for (int p = 1; p <= n; ++p) at(".lineTo", b.from + dir * kStep * p, b.top - ::dialogwide::InkEdge(p));
    for (int p = n; p >= 1; --p) at(".lineTo", b.from + dir * kStep * p, b.bottom + ::dialogwide::InkEdge(p + 500));
    at(".lineTo", b.from, b.bottom);
    gfx::Call(root, clip + ".endFill");
}
// The veil of the inventory's level-up box beside the stage, once per showing and screen width; on it the title bar's end again,
// as the page has its own under the box.
void LevelUpSides(Known& k, void* movie, void* root, int bufferW, int bufferH) {
    if (k.levelUpW == bufferW || k.levelUpTries > 120 || !::dialogwide::Wide(bufferW, bufferH)) return;
    ++k.levelUpTries;
    const std::string box = "_root.m_LevelUp", sides = box + ".ds2fixSides", bars = sides + ".ds2fixBars";
    double x0 = 0, y0 = 0, v = 0;
    if (!gfx::GetNumber(root, (box + "._x").c_str(), x0) || !gfx::GetNumber(root, (box + "._y").c_str(), y0)) return;
    if (!Sides(root, ::dialogwide::kLevelUpLeft, ::dialogwide::kLevelUpRight, ::dialogwide::kLevelUpAlpha, ::dialogwide::kLevelUpDepth, bufferW,
               bufferH, 0xFFFFFF, box, x0, y0))
        return;
    k.levelUpW = bufferW;
    const double room = ::dialogwide::SideRoom(bufferW, bufferH);
    std::string url;
    gfx::GetString(root, "_root._url", url);
    const auto b = ::dialogwide::BarsOf(url);
    gfx::Call(root, sides + ".createEmptyMovieClip", {gfx::Value::String("ds2fixBars"), gfx::Value::Number(1)});
    if (gfx::GetNumber(root, (bars + "._x").c_str(), v))
        for (int i = 0; i < b.count; ++i) DrawBar(root, bars, b.bar[i], room, x0, y0, 100);
    // The feeding page's "next level" label, which the game keeps just outside a 16:9 picture (x 1308): a red spot here.
    gfx::SetBool(root, "_root.m_PossessedFeedInterface.m_PossessedMaxLevel._visible", false);
    if (!testinput::Active()) return;  // the regression suite: read back, like SelfCheck below
    double l = 0, t = 0, r = 0, bottom = 0;
    const bool ok = hud::ClipStageBounds(movie, sides.c_str(), l, t, r, bottom) && l <= -room && r >= kStageW + room && t <= 0 &&
                    bottom >= kStageH;
    logger::Info("Menus: check 'level-up box' {}x{}: {} ({:.0f}..{:.0f}, {:.0f}..{:.0f})", bufferW, bufferH, ok ? "ok" : "FAILED", l, r,
                 t, bottom);
}
// The menus' title and button bars on to the screen's edges (dialogwidelogic.h BarsOf), once per showing and screen width:
// black, with a rough edge like the ink of the bars, in a clip of its own under everything else of the movie.
void ExtendBars(Known& k, void* movie, void* root, int bufferW, int bufferH) {
    if (k.barsW == bufferW || k.barTries > 120 || !::dialogwide::Wide(bufferW, bufferH)) return;
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return;
    const auto bars = ::dialogwide::BarsOf(url);
    if (!bars.count) return void(k.barsW = bufferW);
    ++k.barTries;
    auto num = [](double v) { return gfx::Value::Number(v); };
    std::string parent = "_root";
    double x0 = 0, y0 = 0, scale = 100, v = 0;
    if (bars.inPage) {
        parent = "_root.m_PageMC";
        if (!gfx::GetNumber(root, "_root.m_PageMC._x", x0) || !gfx::GetNumber(root, "_root.m_PageMC._y", y0) ||
            !gfx::GetNumber(root, "_root.m_PageMC._xscale", scale) || !(scale > 1))
            return;
    } else if (k.kind == Kind::Page) {  // the lowest depth is the page layer's sides: inside that clip
        if (!gfx::GetNumber(root, "_root.ds2fixSides._x", v)) return;
        parent = "_root.ds2fixSides";
    }
    const std::string clip = parent + ".ds2fixBars";
    gfx::Call(root, parent + ".createEmptyMovieClip", {gfx::Value::String("ds2fixBars"), num(-16384)});
    if (!gfx::GetNumber(root, (clip + "._x").c_str(), v)) return;
    const double room = ::dialogwide::SideRoom(bufferW, bufferH);
    for (int i = 0; i < bars.count; ++i) DrawBar(root, clip, bars.bar[i], room, x0, y0, scale);
    k.barsW = bufferW;
    if (!testinput::Active()) return;  // the regression suite: read back, like SelfCheck below
    double l = 0, t = 0, r = 0, b = 0;
    bool ok = hud::ClipStageBounds(movie, clip.c_str(), l, t, r, b);
    for (int i = 0; i < bars.count; ++i) ok = ok && (bars.bar[i].right ? r >= kStageW + room : l <= -room);
    logger::Info("Menus: check '{} bars' {}x{}: {} ({:.0f}..{:.0f})", url, bufferW, bufferH, ok ? "ok" : "FAILED", l, r);
}

// Test sessions only (the regression suite counts these lines): what is on screen read back from the movie, once per showing
// and screen width: "Menus: check '<movie>' 2560x1080: ok". A background counts when it reaches both edges of the screen.
std::string g_seen;  // the bounds of the last check, for its line
bool Covers(void* movie, void* root, const char* clip, double room, bool ownScale) {
    double l, t, r, b;
    if (!hud::ClipStageBounds(movie, clip, l, t, r, b)) return g_seen += std::format(" {} no bounds", clip), false;
    if (ownScale) {  // _root's bounds come without its own scale
        double x = 0, s = 100;
        if (!gfx::GetNumber(root, "_root._x", x) || !gfx::GetNumber(root, "_root._xscale", s)) return false;
        l = x + l * s / 100, r = x + r * s / 100;
    }
    g_seen += std::format(" {} {:.1f}..{:.1f}", clip, l, r);
    return l <= -room + 2 && r >= kStageW + room - 2;  // the credits' own background is 1279 of 1280 wide
}
bool CheckNow(const Known& k, void* movie, void* root, bool whole, double room, std::string& what) {
    double done = 0;
    const bool sides = gfx::GetNumber(root, kDone, done) && done != 0;
    switch (k.kind) {
        case Kind::Panel:
        case Kind::List: what = "the whole screen's viewport"; return whole && (!sides || k.kind == Kind::List || Covers(movie, root, "_root.ds2fixSides", room, false));
        case Kind::Popup:
        case Kind::ShadedPanel: what = "viewport and shade"; return whole && Covers(movie, root, "_root.m_PageMC", room, false);
        case Kind::Cover:
        case Kind::Stretch: what = "background"; return Covers(movie, root, "_root", room, true);
        case Kind::Page: what = "page layer"; return sides && Covers(movie, root, "_root.ds2fixSides", room, false);
        case Kind::Backdrop:
        case Kind::Start:
            what = sides ? "background and layer" : "background";
            return Covers(movie, root, "_root.ds2fixLayer", room, false) && (!sides || Covers(movie, root, "_root.ds2fixSides", room, false));
        case Kind::MainMenu: what = "fade"; return Covers(movie, root, "_root.m_PageMC.ds2fixFade", room, false);
        case Kind::Map: what = "map background"; return k.grown > 1;
        default: return true;
    }
}
void SelfCheck(Known& k, void* movie, void* root, bool whole, int bufferW, int bufferH) {
    static const bool on = testinput::Active();
    if (!on || k.kind == Kind::Other || k.checkedW == bufferW || !::dialogwide::Wide(bufferW, bufferH)) return;
    std::string what, url;
    g_seen.clear();
    const bool ok = CheckNow(k, movie, root, whole, ::dialogwide::SideRoom(bufferW, bufferH), what);
    if (!ok && ++k.draws < 90) return;  // its layers come with its first frames
    k.checkedW = bufferW, k.draws = 0;
    gfx::GetString(root, "_root._url", url);
    logger::Info("Menus: check '{}' {}x{}: {} ({})", url, bufferW, bufferH, ok ? "ok" : "FAILED", what + g_seen);
}
bool Treat(Known& k, void* movie, void* root, const Box& box, int bufferW, int bufferH, uint64_t frame, Box& out);
}  // namespace

bool OnViewport(void* movie, void* root, const Box& box, int bufferW, int bufferH, Box& out) {
    // Both dialogs fill the screen's height from its corner; the HUD's small movies are not looked at.
    if (!movie || !root || box.l != 0 || box.t != 0 || box.h < bufferH - 1) return false;
    const uint64_t frame = framelimiter::Frame();
    Known& k = Identify(movie, root, box, bufferW, frame);
    const bool used = Treat(k, movie, root, box, bufferW, bufferH, frame, out);
    ExtendBars(k, movie, root, bufferW, bufferH);
    if (k.kind == Kind::Page) LevelUpSides(k, movie, root, bufferW, bufferH);
    SelfCheck(k, movie, root, (used ? out.w : box.w) >= bufferW - 1, bufferW, bufferH);
    return used;
}

namespace {
bool Treat(Known& k, void* movie, void* root, const Box& box, int bufferW, int bufferH, uint64_t frame, Box& out) {
    if (k.kind == Kind::Other) {
        if (!k.logged && ::dialogwide::Fix(box, bufferW, bufferH, out)) {
            k.logged = true;
            LogUnknown(root, box, bufferW, bufferH);
        }
        return false;
    }
    if (k.kind == Kind::Map) {
        if (!::dialogwide::Wide(bufferW, bufferH)) return false;
        float h = 0, set = 0;
        const int n = MapBackground(movie, bufferW * kStageH / (bufferH * kStageW), h, set);
        if (n > 0 && set > 0) k.grown = bufferW * kStageH / (bufferH * kStageW);
        if (!k.logged) {
            k.logged = true;
            logger::Info("Menus: map screen background: {} control(s), first {:.1f} high, scaled x{:.2f}", n, h, set);
        }
        return false;
    }
    if (k.kind == Kind::Page) {
        if (::dialogwide::Wide(bufferW, bufferH) && !k.logged && PageSides(root, bufferW, bufferH)) k.logged = true;
        return false;
    }
    if (k.kind == Kind::Cover || k.kind == Kind::Stretch) SpanRoot(k, root, bufferW, bufferH);
    if (k.kind == Kind::Backdrop || k.kind == Kind::Start) SpanLayers(k, root, bufferW, bufferH);
    if (k.kind == Kind::MainMenu && ::dialogwide::Wide(bufferW, bufferH)) FadeSides(k, root);
    if (k.kind == Kind::Start || k.kind == Kind::MainMenu) return false;
    if (k.kind == Kind::Cover) return false;
    if (k.kind == Kind::Panel || k.kind == Kind::ShadedPanel || k.kind == Kind::Stretch || k.kind == Kind::Backdrop) {
        if (!::dialogwide::Fix(box, bufferW, bufferH, out)) return false;
        const int set = WidenControl(movie, box, bufferW);
        if (k.kind == Kind::ShadedPanel) ShadeSides(root, k.kind);
        if (k.kind == Kind::Backdrop) TopSides(root, kCreditsLayer, bufferW, bufferH);  // only the credits get the 16:9 box
        if (!k.logged) {
            k.logged = true;
            std::string url;
            gfx::GetString(root, "_root._url", url);
            if (url.find("DeathMenu") != std::string::npos) TopSides(root, 1, bufferW, bufferH);
            logger::Info("Menus: '{}' {}x{} -> {}x{} (on the wide screen; {})", url, box.w, box.h, out.w, out.h,
                         set ? std::to_string(set) + " control(s) widened" : "its control was NOT recognised: picture only");
        }
        return true;
    }
    g_last = {movie, frame, k.kind == Kind::Popup, false, k.first, box, box, bufferW, bufferH};
    if (!::dialogwide::Wide(bufferW, bufferH)) return false;
    g_last.shaded = ShadeSides(root, k.kind);
    if (!::dialogwide::Fix(box, bufferW, bufferH, out)) return false;
    g_last.used = out;
    const int set = WidenControl(movie, box, bufferW);
    static int loggedW = 0, loggedH = 0;
    if (loggedW != bufferW || loggedH != bufferH) {
        loggedW = bufferW, loggedH = bufferH;
        logger::Info("Menus: dialog (pause menu, question) {},{} {}x{} -> {}x{} (centred on the wide screen; {})", box.l, box.t,
                     box.w, box.h, out.w, out.h,
                     set ? std::to_string(set) + " control(s) widened" : "its control was NOT recognised: picture only");
    }
    return true;
}
}  // namespace

void Forget(void* movie) {
    for (auto& e : g_known)
        if (e.movie == movie) e = {};
}

const Seen& Last() { return g_last; }
}  // namespace fixes::dialogwide
