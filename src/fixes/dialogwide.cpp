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
#include "fixes/dialogwide.h"

#include <windows.h>
#include <cmath>
#include <iterator>
#include <string>
#include <utility>

#include "fixes/framelimiter.h"
#include "gfx.h"
#include "log.h"

namespace fixes::dialogwide {
namespace {
using ::dialogwide::Box;
using ::dialogwide::Kind;
using ::dialogwide::kStageH;
using ::dialogwide::kStageW;

constexpr double kPopupShadeAlpha = 60;  // shape 7 of ui_genericpopup: black, alpha 153 / 255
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
bool PageSides(void* root, int bufferW, int bufferH) {
    double done = 0;
    if (gfx::GetNumber(root, kDone, done) && done != 0) return true;
    auto num = [](double v) { return gfx::Value::Number(v); };
    gfx::Call(root, "_root.createEmptyMovieClip", {gfx::Value::String("ds2fixSides"), num(-16384)});
    const std::string clip = "_root.ds2fixSides";
    double x = 0;
    if (!gfx::GetNumber(root, (clip + "._x").c_str(), x)) return false;
    auto fill = [&](double x0, double x1, double alpha) {
        gfx::Call(root, clip + ".beginFill", {num(0), num(alpha * 100)});
        gfx::Call(root, clip + ".moveTo", {num(x0), num(0)});
        gfx::Call(root, clip + ".lineTo", {num(x1), num(0)});
        gfx::Call(root, clip + ".lineTo", {num(x1), num(kStageH)});
        gfx::Call(root, clip + ".lineTo", {num(x0), num(kStageH)});
        gfx::Call(root, clip + ".lineTo", {num(x0), num(0)});
        gfx::Call(root, clip + ".endFill");
    };
    // The layer itself is 1280 units wide on the Skills page and 1290, from -7, on the others.
    const bool skills = IsSkills(root);
    const auto l = ::dialogwide::SeamAt(skills ? 0 : -7, true, kPageLayer, bufferW, bufferH);
    const auto r = ::dialogwide::SeamAt(skills ? kStageW : 1283, false, kPageLayer, bufferW, bufferH);
    for (const auto& m : {l, r})
        if (m.alpha > 0.002) fill(m.from, m.to, m.alpha);
    fill(l.rest - kReach, l.rest, kPageLayer);
    fill(r.rest, r.rest + kReach, kPageLayer);
    gfx::SetNumber(root, (clip + ".edgeaaMode").c_str(), kEdgeSmoothingOff);
    return gfx::SetNumber(root, kDone, 1);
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
}  // namespace

bool OnViewport(void* movie, void* root, const Box& box, int bufferW, int bufferH, Box& out) {
    // Both dialogs fill the screen's height from its corner; the HUD's small movies are not looked at.
    if (!movie || !root || box.l != 0 || box.t != 0 || box.h < bufferH - 1) return false;
    const uint64_t frame = framelimiter::Frame();
    Known& k = Identify(movie, root, box, bufferW, frame);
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
    if (k.kind == Kind::Cover) return false;
    if (k.kind == Kind::Panel || k.kind == Kind::Stretch) {
        if (!::dialogwide::Fix(box, bufferW, bufferH, out)) return false;
        const int set = WidenControl(movie, box, bufferW);
        if (!k.logged) {
            k.logged = true;
            std::string url;
            gfx::GetString(root, "_root._url", url);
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

void Forget(void* movie) {
    for (auto& e : g_known)
        if (e.movie == movie) e = {};
}

const Seen& Last() { return g_last; }
}  // namespace fixes::dialogwide
