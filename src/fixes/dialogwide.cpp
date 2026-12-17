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
constexpr double kEdgeSmoothingOff = 2;  // Scaleform's edgeaaMode: 0 inherit, 1 on, 2 off, 3 disable
constexpr double kReach = 4000;          // drawn this far out (stage units); the viewport cuts it
constexpr const char* kDone = "_root.ds2fixShadeSides";

// UI control fields (UIFlashControl and its window; the draw at 0x140A0458C reads them through its getters).
constexpr size_t kParent = 0x18, kPos = 0x114, kSize = 0x11C, kScale = 0x130, kMovie = 0x188;
constexpr size_t kMovieUserData = 0x13A0;  // MovieImpl: its UIFlashControl (SetUserData, vtable +0x120)

struct Known {
    void* movie = nullptr;
    uint64_t frame = 0;
    Kind kind = Kind::Other;
    Box first;
    int firstW = 0;  // the screen's width then
    bool logged = false;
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
    if (k.kind == Kind::Panel) {
        if (!::dialogwide::Fix(box, bufferW, bufferH, out)) return false;
        const int set = WidenControl(movie, box, bufferW);
        if (!k.logged) {
            k.logged = true;
            std::string url;
            gfx::GetString(root, "_root._url", url);
            logger::Info("Menus: '{}' {}x{} -> {}x{} (centred on the wide screen; {})", url, box.w, box.h, out.w, out.h,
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

const Seen& Last() { return g_last; }
}  // namespace fixes::dialogwide
