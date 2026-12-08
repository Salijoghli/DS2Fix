// Larger menu text (Accessibility > Text, [MenuText] Size) and the item name tags ([ItemPanel]).
//
// The game's menus are fixed layouts of fixed-size text fields (the inventory's property cells, the Options rows, the
// character stats), so text there can't grow without being cut or running into the next element. DS2Fix enlarges it
// only where the layout has room:
//   - the item description (More Info) and DS2Fix's own ability / scaling text in the item panel (fixes/itemhelp.cpp:
//     the description scrolls, DS2Fix's field steps down or extends the panel's backing when it doesn't fit);
//   - the Mod Settings page's tooltips (menu/modpage.cpp);
//   - the game's list dialog (ui_GenericSelection: the pause menu and the other list dialogs), here: the whole dialog
//     (frame, title and rows) is zoomed about its centre, at most as far as it stays on the stage. Applied once its
//     intro animation (m_PageMC frames 1-10) has played, so the zoom doesn't fight the animation; the dim behind it
//     (outside m_PageMC) is not touched. Mouse hits follow the zoomed rows (the movie's own hit tests).
// The HUD's parts have their own sizes (Interface > HUD layout, preset Custom).
#include "fixes/menutext.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <format>
#include <string>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"

namespace fixes::menutext {
namespace {
constexpr double kStageW = 1280, kStageH = 720, kMargin = 8;
constexpr double kIntroEndFrame = 11, kOutroFrame = 18;  // m_PageMC: intro 1-10, OnPageLoop at 11, outro 18-22
constexpr const char* kPage = "_root.m_PageMC";

std::atomic<float> g_scale{1};
std::atomic<bool> g_rarity{false}, g_level{false};
std::atomic<int> g_serial{1};
std::atomic<DWORD> g_gameThread{0};

// The list dialog DS2Fix zoomed last. One "open" lasts from the intro's start to the next intro (or another root).
struct Dialog {
    void* root = nullptr;
    double baseX = 0, baseY = 0;  // m_PageMC's place at 100 %
    double applied = 1;           // zoom set
    double lastFrame = 0;
    bool loggedWhy = false;       // why it isn't zoomed, logged once per open
};
Dialog g_dlg;
int g_zoomLogs = 0;

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
void SetNum(void* root, const std::string& path, double v) { gfx::SetNumber(root, path.c_str(), v); }

void Why(const std::string& why) {
    if (g_dlg.loggedWhy) return;
    g_dlg.loggedWhy = true;
    logger::Info("MenuText: list dialog NOT zoomed: {}", why);
}

// clip.getBounds(_root), read through a variable DS2Fix keeps in the movie.
bool StageBounds(void* root, const std::string& clip, double& l, double& t, double& r, double& b) {
    gfx::Value space, res;
    if (!gfx::GetValue(root, "_root", space)) return false;
    bool ok = gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &space, 1, res) && (res.type & 0x8F) >= 8 &&
              gfx::SetValue(root, "_root.ds2fixBounds", res);
    gfx::ReleaseValue(space);
    gfx::ReleaseValue(res);
    return ok && Num(root, "_root.ds2fixBounds.xMin", l) && Num(root, "_root.ds2fixBounds.yMin", t) &&
           Num(root, "_root.ds2fixBounds.xMax", r) && Num(root, "_root.ds2fixBounds.yMax", b) && r > l && b > t;
}

// The dialog's box on the stage: its frame (the unnamed clip at depth 3 of m_PageMC) and, with fixes::native's longer
// pause menu, the frame's lower piece ds2fixFrameLow. Not m_PageMC's own bounds: the full-screen dim behind the frame
// is m_PageMC's depth 1 (2026-12-06 session: the bounds were the whole screen, so nothing was zoomed).
bool FrameBox(void* root, double& l, double& t, double& r, double& b) {
    gfx::Value depth = gfx::Value::Number(3 - 16384), clip;
    bool frame = gfx::InvokeResult(root, (std::string(kPage) + ".getInstanceAtDepth").c_str(), &depth, 1, clip) &&
                 (clip.type & 0x8F) == 10 && gfx::SetValue(root, "_root.m_PageMC.ds2fixZoomFrame", clip);
    gfx::ReleaseValue(clip);
    if (!frame || !StageBounds(root, "_root.m_PageMC.ds2fixZoomFrame", l, t, r, b)) return false;
    double vis = 0, l2, t2, r2, b2;
    if (Num(root, "_root.m_PageMC.ds2fixFrameLow._visible", vis) && vis != 0 &&
        StageBounds(root, "_root.m_PageMC.ds2fixFrameLow", l2, t2, r2, b2)) {
        l = std::min(l, l2), t = std::min(t, t2), r = std::max(r, r2), b = std::max(b, b2);
    }
    return true;
}

void Draw(void* root) {
    double want = g_scale.load();
    bool ours = root == g_dlg.root && std::fabs(g_dlg.applied - 1) > 0.001;
    if (std::fabs(want - 1) < 0.001 && !ours) return;
    double len = 0, frame = 0, sx = 0;
    // The list dialog: its button list (g_ButtonDataProvider) and m_PageMC.m_List.
    if (!Num(root, "_root.g_ButtonDataProvider.length", len) || !Num(root, std::string(kPage) + ".m_List._x", sx)) return;
    if (!Num(root, std::string(kPage) + "._currentframe", frame)) return;
    if (root != g_dlg.root || frame < g_dlg.lastFrame) {  // another dialog, or its intro started again
        bool same = root == g_dlg.root;
        Dialog next{root};
        if (same) next.applied = g_dlg.applied, next.baseX = g_dlg.baseX, next.baseY = g_dlg.baseY;  // still zoomed
        else next.applied = 0;  // read below
        g_dlg = next;
    }
    g_dlg.lastFrame = frame;
    if (frame < kIntroEndFrame || frame >= kOutroFrame) return;  // its intro / outro animates m_PageMC
    if (!Num(root, std::string(kPage) + "._xscale", sx) || sx <= 0) return Why("m_PageMC's scale not readable");
    if (g_dlg.applied <= 0 || std::fabs(sx / 100.0 - g_dlg.applied) > 0.001) g_dlg.applied = sx / 100.0;  // the movie's
    double x = 0, y = 0;
    if (!Num(root, std::string(kPage) + "._x", x) || !Num(root, std::string(kPage) + "._y", y))
        return Why("m_PageMC's place not readable");
    if (std::fabs(g_dlg.applied - 1) < 0.001) g_dlg.baseX = x, g_dlg.baseY = y;  // the game's place
    double l, t, r, b;
    if (!FrameBox(root, l, t, r, b)) return Why("its frame (m_PageMC depth 3) not found");
    // The box at 100 %, from the current one.
    double a = g_dlg.applied;
    double cx0 = g_dlg.baseX + ((l + r) / 2 - x) / a, cy0 = g_dlg.baseY + ((t + b) / 2 - y) / a;
    double w0 = (r - l) / a, h0 = (b - t) / a;
    double most = std::min((kStageW - 2 * kMargin) / w0, (kStageH - 2 * kMargin) / h0);
    double k = std::max(1.0, std::min(want, most));
    if (std::fabs(k - a) < 0.005) {
        if (k < want - 0.005 && k < 1.005)
            Why(std::format("the dialog ({:.0f} x {:.0f}) already fills the screen", w0, h0));
        return;
    }
    // Zoom about the frame's centre (cx0, cy0 stay put), kept on the stage.
    double nx = cx0 + (g_dlg.baseX - cx0) * k, ny = cy0 + (g_dlg.baseY - cy0) * k;
    double nl = cx0 - w0 * k / 2, nt = cy0 - h0 * k / 2;
    if (nl < kMargin) nx += kMargin - nl;
    if (nl + w0 * k > kStageW - kMargin) nx -= nl + w0 * k - (kStageW - kMargin);
    if (nt < kMargin) ny += kMargin - nt;
    if (nt + h0 * k > kStageH - kMargin) ny -= nt + h0 * k - (kStageH - kMargin);
    SetNum(root, std::string(kPage) + "._xscale", 100 * k);
    SetNum(root, std::string(kPage) + "._yscale", 100 * k);
    SetNum(root, std::string(kPage) + "._x", nx);
    SetNum(root, std::string(kPage) + "._y", ny);
    g_dlg.applied = k;
    if (g_zoomLogs++ < 8)
        logger::Info("MenuText: list dialog zoomed to {:.0f}% (asked {:.0f}%; frame {:.0f} x {:.0f} at 100%, centre "
                     "({:.0f}, {:.0f}); m_PageMC frame {:.0f})",
                     k * 100, want * 100, w0, h0, cx0, cy0, frame);
}

bool g_failed = false;
bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (g_failed || !root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!SafeDraw(root)) {
        g_failed = true;
        logger::Write("MenuText: exception while zooming the list dialog; the zoom is off for this session");
    }
}

void OnTick() { g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed); }
}  // namespace

double TextScale() { return g_scale.load(); }
bool RarityName() { return g_rarity.load(); }
bool LevelMarker() { return g_level.load(); }
int Serial() { return g_serial.load(); }

void Reload() {
    g_scale = std::clamp(config::GetFloat(L"MenuText", L"Size", 100), 100.0f, 150.0f) / 100.0f;
    g_rarity = kItemTagsAvailable && config::GetBool(L"ItemPanel", L"RarityName", false);
    g_level = kItemTagsAvailable && config::GetBool(L"ItemPanel", L"LevelMarker", false);
    g_serial.fetch_add(1);
}

void Install() {
    Reload();
    if (gfx::Install()) {
        framelimiter::AddTickListener(OnTick);
        hud::AddDrawListener(OnDraw);
    }
    if (!kItemTagsAvailable)
        logger::Info("MenuText: item name tags not installed: being designed, disabled for now ([ItemPanel] in DS2Fix.ini "
                     "is ignored)");
    logger::Info("MenuText: installed (menu text {:.0f}%, rarity names {}, level marker {})", g_scale.load() * 100,
                 g_rarity.load() ? "on" : "off", g_level.load() ? "on" : "off");
}
}  // namespace fixes::menutext
