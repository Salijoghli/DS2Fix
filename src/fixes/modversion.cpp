// DS2Fix's version while playing (see modversion.h): two text fields in the game's HUD movie (hudcanvas), the line and a
// dark copy under it, in the lock-on reticle's font. Part of the HUD: gone in menus and scenes, with the HUD key and with
// Hide the whole HUD.

#include "fixes/modversion.h"

#include <atomic>
#include <string>

#include "config.h"
#include "diag/diag.h"
#include "enemyinfologic.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "timing.h"

namespace fixes::modversion {
namespace {
constexpr double kSize = 13, kMargin = 8, kTop = 5, kShadowOff = 1;  // stage units (1280 x 720)
constexpr double kColor = 0xC8C8C8, kAlpha = 85;
struct Field {
    const char* path;
    double depth, color, off;
};
constexpr Field kFields[] = {{"_root.ds2VersionShadow", 15895, 0x000000, kShadowOff}, {"_root.ds2Version", 15896, kColor, 0}};
constexpr const char* kFmt = "_root.ds2VersionFmt";

std::atomic<bool> g_on{true};  // [HUD] ShowVersion
// Game thread:
void* g_root = nullptr;  // the movie the fields are in
bool g_shown = false, g_failed = false;
double g_width = 0, g_checkAt = 0, g_x = -1, g_y = -1;

bool Exists(void* root) {
    double x = 0;
    return gfx::GetNumber(root, (std::string(kFields[1].path) + "._x").c_str(), x);
}

void SetVisible(void* root, bool on) {
    for (const Field& f : kFields) gfx::SetValue(root, (std::string(f.path) + "._visible").c_str(), gfx::Value::Bool(on));
    g_shown = on;
}

bool MakeOne(void* root, const Field& d, const std::string& text) {
    const std::string f = d.path, fmtPath = kFmt;
    gfx::Value a[6] = {gfx::Value::String(d.path + 6), gfx::Value::Number(d.depth), gfx::Value::Number(0),
                       gfx::Value::Number(0),          gfx::Value::Number(500),     gfx::Value::Number(24)};
    gfx::Invoke(root, "_root.createTextField", a, 6);
    gfx::SetValue(root, (f + "._visible").c_str(), gfx::Value::Bool(false));
    for (const char* p : {".selectable", ".multiline", ".wordWrap", ".html"})
        gfx::SetValue(root, (f + p).c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (f + ".embedFonts").c_str(), gfx::Value::Bool(true));
    gfx::Value fmt;
    bool ok = gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
              gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    gfx::SetString(root, (fmtPath + ".font").c_str(), ::enemyinfo::kReticleFont);
    gfx::SetNumber(root, (fmtPath + ".size").c_str(), kSize);
    gfx::SetNumber(root, (fmtPath + ".color").c_str(), d.color);
    gfx::SetString(root, (fmtPath + ".align").c_str(), "left");
    if (!gfx::GetValue(root, kFmt, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        return false;
    }
    gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    gfx::SetNumber(root, (f + "._alpha").c_str(), kAlpha);
    gfx::SetString(root, (f + ".text").c_str(), text.c_str());
    return gfx::GetNumber(root, (f + ".textWidth").c_str(), g_width) && g_width > 0;
}

bool Ensure(void* root) {
    double now = timing::Seconds();
    if (root == g_root && (now < g_checkAt || Exists(root))) {
        if (now >= g_checkAt) g_checkAt = now + 1;
        return !g_failed;
    }
    g_root = root;
    g_checkAt = now + 1;
    g_shown = false;
    g_x = g_y = -1;
    const std::string text = "DS2Fix " + diag::DisplayVersion();
    g_failed = !MakeOne(root, kFields[0], text) || !MakeOne(root, kFields[1], text);
    static int logs = 0;
    if (logs < 5 && ++logs)
        logger::Info("ModVersion: '{}' {}", text, g_failed ? "NOT added to the HUD movie" : "added to the HUD movie");
    return !g_failed;
}

void OnHudUpdate(void*, void* movie) {
    void* root = movie ? *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18) : nullptr;
    if (!root) return;
    if (root != g_root) g_shown = false;  // another HUD movie: the old fields went with the old one
    if (!g_on || !gamestate::InGameplay() || framelimiter::Loading() || hud::HiddenNow()) {
        if (g_shown) SetVisible(root, false);
        return;
    }
    if (!Ensure(root)) return;
    hud::MeasuredRect mr[hud::kMeasuredRects];
    int sw = 0, sh = 0;
    uint64_t frame = 0;
    if (!hud::Measured(mr, sw, sh, frame) || sw <= 0 || sh <= 0) sw = 1280, sh = 720;
    ::enemyinfo::StageMap map(sw, sh);
    double x = (sw - map.ox) / map.s - kMargin - g_width - 4, y = map.TopVisible() + kTop;  // the field's 2 px gutters
    if (x != g_x || y != g_y) {
        for (const Field& f : kFields) {
            gfx::SetNumber(root, (std::string(f.path) + "._x").c_str(), x + f.off);
            gfx::SetNumber(root, (std::string(f.path) + "._y").c_str(), y + f.off);
        }
        g_x = x, g_y = y;
    }
    if (!g_shown) SetVisible(root, true);
}
}  // namespace

void Reload() { g_on = config::GetBool(L"HUD", L"ShowVersion", true); }
void Install() {
    Reload();
    hud::AddUpdateListener(&OnHudUpdate);
}
}  // namespace fixes::modversion
