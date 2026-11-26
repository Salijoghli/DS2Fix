// "Mod Settings" entry in the game's own pause menu. Prototype: the entry is added and its selection is logged;
// the settings screen itself comes next (plan in docs/native-mod-menu.md).
//
// The pause menu is the script class PauseMenu (window ui_core/pausemenu in media/scripts.obsp). It shows its buttons
// through the generic list dialog ui_core/genericselection (movie ui_GenericSelection, script class
// GenericSelection): it sets the dialog's TitleText ("$UI.Paused"), ButtonText[] ("$UI.PauseMenu.Resume", "...Save",
// "...Options", "$UI.CombatMove.Header.Remappable" = Key Bindings, "$UI.PauseMenu.Quit"; some are left out in
// dialogue, cinematics or when saving is disabled) and DefaultButton, then calls initFlash, which invokes into the
// movie: Callback_SetTitleText(text), Callback_SetButtonCount(n), Callback_SetButtonText(i, text) for each button,
// Callback_SetDefaultButton(i), Callback_ShowDialog(). The movie reports the choice with
// ExternalInterface.call("A", "parent", "returnSelection", index) ("onSelectionChanged" on highlight, "returnCancel"
// on Back), which the script turns into WindowManager.dialogResult(index) -> PauseMenu.setDialogResults, compared
// with the indices it gave each button.
//
// DS2Fix watches those calls. When ShowDialog arrives for a list that holds the Quit button, it sends the list again
// with "Mod Settings" inserted before Quit, and maps the movie's indices back to the game's on the way out, so the
// game never sees the extra row. Choosing it is swallowed (and logged, for now).
//
// The movie has five row clips (m_Renderer1..5 next to the list m_List in _root.m_PageMC); a CLIK list with more
// items than rows scrolls. So all rows stay visible, DS2Fix duplicates the last row clip one row lower and registers
// it with the list (setUpRenderer + renderers.push, then a redraw). If that fails the list still works, scrolling.

#include "menu/native.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "gfx.h"
#include "log.h"

namespace menu::native {
namespace {
constexpr const char* kLabel = "Mod Settings";
constexpr const char* kQuitText = "$UI.PauseMenu.Quit";
// Rows that fit the dialog's frame: rows start at y 256 px, 37.25 px apart; the frame ends near y 532.
constexpr int kMaxRows = 7;

struct Dialog {
    void* root = nullptr;
    std::string title;
    std::vector<std::string> texts;
    int def = -1;
};
Dialog g_dlg;                 // the list the game last set up in a genericselection movie (game thread)
void* g_pauseRoot = nullptr;  // the pause menu movie while it shows our entry
int g_insertAt = -1;          // our entry's index in the movie's list

const char* FnName(const char* path) { return std::strncmp(path, "_root.", 6) == 0 ? path + 6 : path; }

int ArgInt(const gfx::Value* a, unsigned n, unsigned i, int def = -1) {
    double d;
    return i < n && a[i].Num(d) ? static_cast<int>(d) : def;
}

std::string ArgStr(const gfx::Value* a, unsigned n, unsigned i) {
    const char* s = i < n ? a[i].Str() : nullptr;
    return s ? s : "";
}

void SetNum(gfx::Value& v, int i) {
    if ((v.type & 0x8F) == 5) v.n = i;
    else v.i = i;
}

int ToMovie(int gameIndex) { return gameIndex >= g_insertAt ? gameIndex + 1 : gameIndex; }

void Call(void* root, const char* fn, std::initializer_list<gfx::Value> args) {
    gfx::Invoke(root, fn, args.size() ? args.begin() : nullptr, static_cast<unsigned>(args.size()));
}

void SetText(void* root, int i, const char* text) {
    Call(root, "_root.Callback_SetButtonText", {gfx::Value::Number(i), gfx::Value::String(text)});
}

// Gives the list at least `want` row clips (up to kMaxRows) by duplicating the last one.
void EnsureRows(void* root, int want) {
    if (want > kMaxRows) want = kMaxRows;
    char path[96];
    auto rowY = [&](int i, double& y) {
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Renderer%d._y", i);
        return gfx::GetNumber(root, path, y);
    };
    int have = 0;
    double y = 0, yLast = 0, yPrev = 0;
    while (have < kMaxRows && rowY(have + 1, y)) {
        yPrev = yLast;
        yLast = y;
        ++have;
    }
    if (have >= want) return;
    double step = yLast - yPrev;
    if (have < 2 || step <= 0) {
        logger::Info("Native menu: pause menu rows not found ({}), the list will scroll", have);
        return;
    }
    char dup[96];
    std::snprintf(dup, sizeof dup, "_root.m_PageMC.m_Renderer%d.duplicateMovieClip", have);
    int added = 0;
    for (int i = have + 1; i <= want; ++i) {
        char name[32];
        std::snprintf(name, sizeof name, "m_Renderer%d", i);
        Call(root, dup, {gfx::Value::String(name), gfx::Value::Number(100 + i)});
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Renderer%d._y", i);
        gfx::SetNumber(root, path, yLast + step * (i - have));
        gfx::Value clip;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Renderer%d", i);
        bool ok = gfx::GetValue(root, path, clip) && (clip.type & 0x8F) == 10;
        if (ok) {
            gfx::Invoke(root, "_root.m_PageMC.m_List.setUpRenderer", &clip, 1);
            gfx::Invoke(root, "_root.m_PageMC.m_List.renderers.push", &clip, 1);
            ++added;
        }
        gfx::ReleaseValue(clip);
        if (!ok) break;
    }
    Call(root, "_root.m_PageMC.m_List.invalidate", {});
    Call(root, "_root.m_PageMC.m_List.validateNow", {});
    double total = 0;
    gfx::GetNumber(root, "_root.m_PageMC.m_List.renderers.length", total);
    logger::Info("Native menu: added {} pause menu row(s), list has {} rows", added, total);
}

void LogDialog() {
    std::string s = "Native menu: dialog '" + g_dlg.title + "':";
    for (auto& t : g_dlg.texts) s += " [" + t + "]";
    logger::Write(s);
}

// The game finished setting up a genericselection list (before ShowDialog reaches the movie).
void OnShowDialog(void* root) {
    LogDialog();
    int count = static_cast<int>(g_dlg.texts.size());
    int k = -1;
    for (int i = 0; i < count; ++i)
        if (g_dlg.texts[i] == kQuitText) k = i;
    if (k < 0) return;  // not the pause menu

    EnsureRows(root, count + 1);
    g_insertAt = k;
    g_pauseRoot = root;
    Call(root, "_root.Callback_SetButtonCount", {gfx::Value::Number(count + 1)});
    for (int j = 0; j <= count; ++j)
        SetText(root, j, j < k ? g_dlg.texts[j].c_str() : j == k ? kLabel : g_dlg.texts[j - 1].c_str());
    if (g_dlg.def >= 0) Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(ToMovie(g_dlg.def))});
    logger::Info("Native menu: added '{}' to the pause menu (row {} of {})", kLabel, k + 1, count + 1);
}

// The game's calls into movies (game thread).
bool OnInvoke(void* root, const char* path, const gfx::Value* a, unsigned n) {
    const char* fn = FnName(path);
    if (std::strncmp(fn, "Callback_", 9) != 0) return false;
    fn += 9;
    if (std::strcmp(fn, "SetTitleText") == 0) {
        if (root != g_dlg.root) g_dlg = Dialog{root};
        g_dlg.title = ArgStr(a, n, 0);
        return false;
    }
    if (std::strcmp(fn, "SetButtonCount") == 0) {
        if (root != g_dlg.root) g_dlg = Dialog{root};
        int count = ArgInt(a, n, 0, 0);
        g_dlg.texts.assign(count > 0 && count < 64 ? count : 0, std::string());
        g_dlg.def = -1;
        if (root == g_pauseRoot) g_pauseRoot = nullptr;  // the game sets the list up again
        return false;
    }
    if (root != g_dlg.root) return false;
    if (std::strcmp(fn, "SetButtonText") == 0) {
        int i = ArgInt(a, n, 0);
        std::string text = ArgStr(a, n, 1);
        if (i >= 0 && i < static_cast<int>(g_dlg.texts.size())) g_dlg.texts[i] = text;
        if (root != g_pauseRoot || i < 0) return false;
        SetText(root, ToMovie(i), text.c_str());  // a later change to a shown button: skip our row
        return true;
    }
    if (std::strcmp(fn, "SetDefaultButton") == 0) {
        g_dlg.def = ArgInt(a, n, 0);
        if (root != g_pauseRoot || g_dlg.def < 0) return false;
        Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(ToMovie(g_dlg.def))});
        return true;
    }
    if (std::strcmp(fn, "ShowDialog") == 0 && root != g_pauseRoot) OnShowDialog(root);
    return false;
}

// The movies' calls to the game (game thread).
bool OnExternal(void* root, const char* method, gfx::Value* a, unsigned n) {
    if (root != g_pauseRoot || g_insertAt < 0 || std::strcmp(method, "A") != 0 || n < 3) return false;
    const char* target = a[0].Str();
    const char* fn = a[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0) return false;
    bool select = std::strcmp(fn, "returnSelection") == 0;
    if (!select && std::strcmp(fn, "onSelectionChanged") != 0) return false;
    double d;
    if (!a[2].Num(d)) return false;
    int i = static_cast<int>(d);
    if (i == g_insertAt && select) {
        logger::Info("Native menu: '{}' selected", kLabel);
        return true;
    }
    // Highlighting our row reports the next one (Quit) so the game plays its cursor sound.
    if (i > g_insertAt) SetNum(a[2], i - 1);
    return false;
}
}  // namespace

void Install() {
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("Native menu: NOT applied");
        return;
    }
    gfx::AddInvokeFilter(OnInvoke);
    gfx::AddExternalFilter(OnExternal);
}
}  // namespace menu::native
