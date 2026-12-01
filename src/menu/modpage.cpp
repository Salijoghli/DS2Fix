// The native "Mod Settings" page: the game's own Options screen, filled with DS2Fix's settings.
//
// The Options screen is the movie ui_inventory/CharacterMenu_Options (dump D:\dev\re\swf2, decompiled AS in
// D:\dev\re\as2\CharacterMenu_Options), shown by the windows charactermenu_optionsfrompausemenu (pause menu) and
// charactermenu_optionsonly (title menu), both from charactermenu_optionsbase. Its ActionScript does all the work
// itself; the window only answers queries:
//   - m_PageMC holds four panes m_OptionPane1..4 (Game, UI, Audio, Video), each with a Header label (the pane's
//     title) and hand-placed rows: ClickableSubHeader (label + checkbox: properties text, enableToggle, toggled; event
//     "toggle" on click) and SliderSubHeader (label + slider + value text: text, sliderMin / Max / Value / Interval,
//     CustomSliderText(row) for the value text, drawn in a text field that is invisible (colour alpha 0); event
//     "change"). Both are CLIK buttons from SH_CLIK_Library. Their label text field is a different instance in each
//     button state (up / over / disabled, fixed width: 248 px checkbox rows, 275 px sliders), so it can't be widened
//     or scaled; the page's rows use labels that fit (settings::PageText, checked by a unit test).
//   - The tab icons m_OptionPaneSelector1..4 (Button_Game / UI / Audio / Video); changeCategory(n) shows pane n,
//     highlights icon n and focuses defaultSelections["m_OptionPane" + n] in it. Clicking an icon, L2 / R2 (pad) or the
//     arrow buttons step through m_OptionPane<n> / m_OptionPaneSelector<n> for n = 1, 2, ... until one is missing.
//   - Values go out with ExternalInterface "A parent setOption (optionName, value)" from onToggleOptionChange /
//     onSliderOptionChange (the rows' listeners), Back (Esc, B, Start) calls "A parent onExit".
//   - OnPageStart (frame 1 of m_PageMC) builds g_OptionLookup from the rows, then asks
//     "A parent querySupportPCOptions" and, after that, wires the tab icons, sets g_LastCategory, shows the first tab
//     and adds focusIn listeners to everything in g_OptionLookup.
//
// DS2Fix takes over that movie when the Options screen opens right after the Mod Settings row (pause menu or title
// menu, see native.cpp: the game is handed its own Options choice). At querySupportPCOptions, in the middle of
// OnPageStart, it
//   1. makes one copy of the Game pane per DS2Fix tab (settings::Groups()) and gives them the pane names (the game's
//      panes are renamed and hidden), the copy's own rows hidden;
//   2. puts its rows into each copy: copies of the pane's checkbox row (m_Rumble) for Bool, Key and Action settings,
//      of its slider row (m_AimSensitivity) for Float, Int and Choice settings, and of its Header for the section
//      headings (settings::SectionOf), each with optionName "ds2fix_<index>", in g_OptionLookup, with the movie's own
//      toggle / change listeners;
//   3. arranges the tab icons: Graphics = monitor (Video), Controls = controller (Game), Interface = UI, General =
//      speaker (Audio), more tabs get copies of the controller icon (the movie has only four icons);
//   4. drops the query (the game's PC graphics rows stay out: they would point the Video pane's default selection at
//      a row the copies don't have).
// The rest of OnPageStart then wires the new tabs, shows the first one and adds the focus listeners, as for its own
// rows. Navigation (keyboard, pad, mouse, the tab icons) is the movie's own.
//
// setOption calls for "ds2fix_<i>" are kept from the game and go through settings::Write (ini + apply, as the F2
// menu). Sliders run over whole steps (settings::StepIndex); their label shows the value ("Draw distance: 1.00"), as
// the game's own value fields would (the slider's value text field is invisible by design). Key rows ask for the next key (input blocked meanwhile, as the F2 menu's key capture); Action rows (cheat
// buttons) run their action. Settings that are disabled (Setting::enabled) are greyed out and skipped by the focus.
//
// Columns: the list area runs from under the tab icons to just above the button bar, and a tab's rows flow into columns side by side (kColW apart: as many as the visible part of the stage has
// room for, Stage.visibleRect in movie units, so 3 at 16:9 and any wider screen, fewer where the movie is cropped).
// A tab uses as few columns as it needs: whole sections move to the next column when they don't fit the rest of one
// (sections split between rows only when that is what makes the tab fit), and a heading never ends a column without
// its first row. The "* after a restart" legend sits above the list at the right, so every tab has the full height.
// A tab that still doesn't fit scrolls (all columns together, at the height that fits the tab into the columns): only
// the rows inside the area are shown, plus per column the next focusable row above and below at alpha 0, so the
// movie's directional focus search (Selection.findFocus, which skips invisible clips: the left stick) can step onto
// them; when one gets the focus (every focus change ends in the movie's updateNavItem -> "A parent
// updateNavigationButton"), the rows move so it is inside.
// Keys: the arrow keys and the D-pad move the focus themselves (the movie's geometric search could jump between
// columns): Up / Down the row above / below in the column, past the end of a column on to the next / previous column
// (also the mouse wheel and W / S: fixes/menuscroll sends them as arrow presses); Left / Right to the nearest row of
// the column beside it, except on a slider, which keeps Left / Right for its value. A move is taken from the key /
// pad filter (the movie never sees that press or its release) and made on the next tick (`focused` = 1, the movie's own
// focus path: sound, nav prompts).
// Help: right of the tab icons, a text box shows the focused setting's name and help text (a field made with
// createTextField in the legend's text format, so in the game's font), where the visible stage has room for it.
// Back leaves the page like the game's Options: back to the pause menu, or to the title menu.

#include "menu/modpage.h"

#include <windows.h>
#include <xinput.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "settings.h"
#include "timing.h"

namespace menu::modpage {
namespace {
using settings::Kind;

constexpr const char* kPage = "_root.m_PageMC";
constexpr const char* kPrefix = "ds2fix_";  // optionName of our rows: ds2fix_<index in settings::All()>
constexpr const char* kTitle = "Mod Settings";
// Our rows' area in the pane's coordinates (the pane copies sit where the Game pane does, (320, 419) in m_PageMC; its
// title is at y -259, its first row at -160 and its last slider row ends near +213).
// The list starts where the game's first row does (y -160, right under the tab icons: stage y 189..253) and ends just
// above the button bar (SH_NavigationBar: its backing starts at stage y 610).
constexpr double kTop = -160, kBottom = 190;
// Columns: kColW apart (a slider row is 361 px wide, the scroll bar 5 px right of it). The stage is 1280 x 720
// (CharacterMenu_Options); what is visible of it comes from Stage.visibleRect. kEdge: room kept at its right edge.
constexpr double kColW = 385, kEdge = 40, kStageW = 1280;
constexpr int kMaxCols = 3;
// Stage coordinates of the free area right of the tab icons (the title backing, sprite 50, ends at x 571; the header
// text above ends at y 120): the help box, and under it the legend "* after a restart" for tabs with restart-only
// settings (the pane's m_DifficultyText field: 18 px, right-aligned, the game's grey).
constexpr double kHelpX = 600, kHelpY = 134, kHelpH = 98, kHelpMinW = 300, kHelpSize = 16, kHelpSmall = 13;
constexpr double kLegendY = 234, kLegendW = 300;
// The rows' visible boxes relative to the clip (from the in-game screenshots): checkbox rows -1..30, slider rows
// -5..40 (label above the bar), headings 0..30. Every box gets the same gap to the next one (the clips' own heights
// differ, so equal steps left a checkbox row almost touching a slider row below it); a heading gets more above it.
struct Box {
    double top, bottom;
};
constexpr Box kToggleBox{-1, 30}, kSliderBox{-5, 40}, kHeadingBox{0, 30};
constexpr double kRowGap = 10, kHeadingGap = 22;
// Tab icons: the game's four at x 161, 216, 271, 326 (y 189); the right arrow button 64 px after the last.
constexpr double kSelX = 161, kSelStep = 55, kSelY = 189, kRightButtonGap = 64;
// The Game pane's own rows (sprite 69), hidden in our copies.
constexpr const char* kGameRows[] = {"m_AimSensitivity", "m_AutoCollect", "m_DamageIndicators",
                                     "m_Rumble",         "m_InvertAxis",  "m_Difficulty",
                                     "m_DifficultyText", "m_InvertXAxis", "m_CameraAutoCenter"};
constexpr ULONGLONG kPendingMs = 20000;  // a Request is used by an Options screen opening within this time

struct Row {
    int setting = -1;  // index in settings::All(); -1 = section heading
    std::string path;
    int col = 0;          // column
    double y = 0, h = 0;  // the visible box's place in its column's content
    double gap = 0;       // space above the box when it isn't the first in its column
    double clipOffset = 0;  // clip y = box top + clipOffset
    double x0 = 0;          // the clip's x in the first column
    bool slider = false;
    bool disabled = false;
    bool hidden = false;  // settings::Visible false (HUD layout part rows outside Custom): no place in the columns
    double shownX = 1e9, shownY = 1e9;  // last placement sent to the movie
    int shown = -1;       // -1 unknown, 0 hidden, 1 shown, 2 focus stand-in (visible at alpha 0)
};

struct Tab {
    std::string name, pane;
    std::vector<Row> rows;
    int cols = 1;
    double height = 0, scroll = 0;  // height: the tallest column
    double bottom = kBottom;  // end of the list area
    const char* how = "";     // how the rows were put into columns (logged)
    std::string oldTitle;     // the pane's own Header, kept out of sight (see HideOldTitle)
    std::string help;         // the help box (createTextField), "" if none
    double scrollDrawn = -1;  // the scroll position the scroll indicator was last drawn for
};

void* g_root = nullptr;  // the Options movie while it is the Mod Settings page (game thread)
std::atomic<bool> g_shown{false};  // Shown(): the page is up (any thread)
std::vector<Tab> g_tabs;
bool g_pending = false;
ULONGLONG g_pendingAt = 0;
const char* g_from = "";
bool g_test = false;
int g_captureTab = -1, g_captureRow = -1;  // Key row waiting for a key
int g_holdVk = 0;                          // input stays blocked until this key (or pad B) is up
bool g_holdPadB = false;
// A row that was a focus stand-in (invisible) when it got the focus: a mouse press there focuses it (it scrolls in)
// and the release would then change it, so a change right after that is undone.
const Row* g_revealed = nullptr;
ULONGLONG g_revealedAt = 0;
double g_loadCheckAt = 0;  // when to check that the rows ran their CLIK init (onLoad)
double g_afterClose = 0;   // when to log the state after the page closed
double g_hideTitlesUntil = 0;  // keep the panes' own titles hidden every frame until then
// Page geometry from the visible stage (Build): columns that fit, the right edge in pane coordinates, the pane's place.
int g_maxCols = 1;
double g_paneX = 320, g_paneY = 419, g_right = kStageW - kEdge;  // g_right: stage x
// Focus and keys (see the top of the file). g_focusRow: the focused row of the current tab (game thread). The key / pad
// filters read g_navOn and g_navTarget (a target per direction: up, down, left, right; -1 = the movie's own handling)
// and hand a move to the next tick through g_navPending.
enum Dir { kUp, kDown, kLeft, kRight };
int g_focusRow = -1;
std::atomic<bool> g_navOn{false};
std::atomic<int> g_navTarget[4] = {-1, -1, -1, -1};
std::atomic<int> g_navPending{-1};
std::atomic<unsigned> g_hiddenKeys{0};  // arrow keys whose press was taken (their release is hidden too)

// ---- movie access (g_root)
bool Num(const std::string& path, double& out) { return gfx::GetNumber(g_root, path.c_str(), out); }
void SetNum(const std::string& path, double v) { gfx::SetNumber(g_root, path.c_str(), v); }
void SetStr(const std::string& path, const std::string& v) { gfx::SetString(g_root, path.c_str(), v.c_str()); }
void SetBool(const std::string& path, bool v) { gfx::SetBool(g_root, path.c_str(), v); }

bool IsObject(const gfx::Value& v) {
    unsigned t = v.type & 0x8F;
    return t >= 8 && t <= 11;  // object, array, display object, closure
}

bool Exists(const std::string& path) {
    gfx::Value v;
    bool ok = gfx::GetValue(g_root, path.c_str(), v) && IsObject(v);
    gfx::ReleaseValue(v);
    return ok;
}

bool Rename(const std::string& path, const std::string& name) {
    if (!Exists(path)) return false;
    SetStr(path + "._name", name);
    return true;
}

std::string Pane(int k) { return std::string(kPage) + ".m_OptionPane" + std::to_string(k); }

// The unnamed clip at a timeline depth of `parent`, as a path through its instance name ("" if none).
std::string InstanceAt(const std::string& parent, int timelineDepth) {
    gfx::Value clip;
    gfx::Value arg = gfx::Value::Number(timelineDepth - 16384);
    bool ok = gfx::InvokeResult(g_root, (parent + ".getInstanceAtDepth").c_str(), &arg, 1, clip) && IsObject(clip) &&
              gfx::SetValue(g_root, (parent + ".ds2fixRef").c_str(), clip);
    gfx::ReleaseValue(clip);
    std::string name;
    if (!ok || !gfx::GetString(g_root, (parent + ".ds2fixRef._name").c_str(), name) || name.empty()) return "";
    return parent + "." + name;
}

bool ContainsI(const char* s, const char* what) {
    for (; s && *s; ++s)
        if (_strnicmp(s, what, std::strlen(what)) == 0) return true;
    return false;
}

// The page's movie is still up: the Options window is in front. Needed before calling into it from the frame tick
// (inside its own ExternalInterface calls it is up by definition).
// Without a known window name (the WindowManager hooks missing), a call from the movie in the last few seconds counts.
ULONGLONG g_lastCall = 0;  // last ExternalInterface call from the page's movie
bool Alive() {
    if (!g_root) return false;
    const char* w = fixes::gamestate::ActiveWindowName();
    if (w && *w) return ContainsI(w, "option");
    return GetTickCount64() - g_lastCall < 5000;
}

// ---- rows
const settings::Setting& SettingOf(const Row& r) { return settings::All()[r.setting]; }

std::string RowText(const Row& r, bool capturing = false) {
    auto& s = SettingOf(r);
    return settings::PageText(s, settings::Read(s), capturing);
}

void SetText(Row& r, const std::string& text) { SetStr(r.path + ".text", text); }

// A Header label's text (the pane title, section headings): the property, and its field directly (the pane title
// kept "Game Options" with the property alone).
void SetLabel(const std::string& path, const std::string& text) {
    SetStr(path + ".text", text);
    SetStr(path + "._text", text);
    SetStr(path + ".textField.text", text);
}

void UpdateDisabled(Row& r, bool force) {
    if (r.setting < 0) return;
    auto& s = SettingOf(r);
    bool dis = s.enabled && !s.enabled();
    if (dis == r.disabled && !(force && dis)) return;
    r.disabled = dis;
    SetBool(r.path + ".disabled", dis);
    if (r.slider) SetBool(r.path + ".m_Slider.disabled", dis);
}

bool Focusable(const Row& r) { return r.setting >= 0 && !r.disabled && !r.hidden; }

bool HiddenNow(const Row& r) { return r.setting >= 0 && !settings::Visible(SettingOf(r)); }

int SliderIndex(const settings::Setting& s, const settings::Value& v) {
    if (s.kind == Kind::Choice) return std::max(0, settings::ChoiceIndex(s, v.text));
    return settings::StepIndex(s, v.f);
}

void Listen(const std::string& path, const char* event, const char* handler, const gfx::Value& rootObj) {
    gfx::Value a[3] = {gfx::Value::String(event), rootObj, gfx::Value::String(handler)};
    gfx::Invoke(g_root, (path + ".addEventListener").c_str(), a, 3);
}

void SetupRow(Row& r, const gfx::Value& rootObj) {
    auto& s = SettingOf(r);
    std::string name = kPrefix + std::to_string(r.setting);
    SetBool(r.path + "._visible", true);
    SetStr(r.path + ".optionName", name);
    gfx::Value row;
    if (gfx::GetValue(g_root, r.path.c_str(), row) && IsObject(row)) {
        gfx::SetValue(g_root, ("_root.g_OptionLookup." + name).c_str(), row);  // focus listener, slider lookups
        if (!r.slider) gfx::Invoke(g_root, "_root.g_ToggleOptions.push", &row, 1);  // "Toggle" in the button bar
    }
    gfx::ReleaseValue(row);
    settings::Value v = settings::Read(s);
    if (r.slider) {
        int steps = s.kind == Kind::Choice ? static_cast<int>(s.choices.size()) - 1 : settings::Steps(s);
        SetNum(r.path + ".sliderMin", 0);
        SetNum(r.path + ".sliderMax", std::max(1, steps));
        SetNum(r.path + ".sliderInterval", 1);
        SetBool(r.path + ".m_Slider.snapping", true);  // whole steps with the mouse too
        SetNum(r.path + ".sliderValue", SliderIndex(s, v));
        Listen(r.path, "change", "onSliderOptionChange", rootObj);
    } else {
        SetBool(r.path + ".enableToggle", s.kind == Kind::Bool);
        if (s.kind == Kind::Bool) SetBool(r.path + ".toggled", v.f != 0);
        Listen(r.path, "toggle", "onToggleOptionChange", rootObj);
    }
    SetText(r, settings::PageText(s, v));
    UpdateDisabled(r, true);
}

// The pane's own Header (title "Game Options"), see BuildTab.
void HideOldTitle(const Tab& t) {
    if (t.oldTitle.empty()) return;
    SetBool(t.oldTitle + "._visible", false);
    SetNum(t.oldTitle + "._alpha", 0);
    SetNum(t.oldTitle + "._x", -5000);
}

// ---- columns and scrolling
// Puts the rows into columns of `room` px (room <= 0: one column, any height); sets each row's col and y. keepSections:
// a section that doesn't fit the rest of a column but fits a column of its own starts the next one. A heading always
// starts a column together with its first row.
struct Flow {
    int cols = 1;
    double height = 0;  // the tallest column
};
Flow FlowRows(Tab& t, double room, bool keepSections) {
    Flow f;
    int col = 0;
    double y = 0;
    bool empty = true;
    auto& rows = t.rows;
    for (size_t i = 0; i < rows.size(); ++i) {
        Row& r = rows[i];
        if (r.hidden) {  // takes no room
            r.col = col;
            r.y = y;
            continue;
        }
        bool next = false;
        if (room > 0 && !empty) {
            double need = r.gap + r.h;
            if (r.setting < 0 && i + 1 < rows.size()) need += rows[i + 1].gap + rows[i + 1].h;
            next = y + need > room + 0.5;
            if (!next && keepSections && r.setting < 0) {
                double section = r.h;  // the section as the top of a column
                for (size_t j = i + 1; j < rows.size() && rows[j].setting >= 0; ++j)
                    if (!rows[j].hidden) section += rows[j].gap + rows[j].h;
                next = y + r.gap + section > room + 0.5 && section <= room + 0.5;
            }
        }
        if (next) {
            ++col;
            y = 0;
            empty = true;
        }
        if (!empty) y += r.gap;
        r.col = col;
        r.y = y;
        y += r.h;
        empty = false;
        f.height = std::max(f.height, y);
    }
    f.cols = col + 1;
    return f;
}

// Picks the columns for a tab: the fewest that hold it with sections kept together, else split between rows; if it
// doesn't fit g_maxCols columns at all, the lowest column height that does (the tab then scrolls).
void Arrange(Tab& t) {
    double room = t.bottom - kTop;
    Flow f = FlowRows(t, room, true);
    t.how = "sections kept together";
    if (f.cols > g_maxCols) {
        f = FlowRows(t, room, false);
        t.how = "sections split";
    }
    if (f.cols > g_maxCols) {
        double lo = room, hi = std::max(room, FlowRows(t, 0, false).height);
        for (int i = 0; i < 40 && hi - lo > 1; ++i) {
            double mid = (lo + hi) / 2;
            if (FlowRows(t, mid, false).cols <= g_maxCols) hi = mid;
            else lo = mid;
        }
        f = FlowRows(t, hi, false);
        t.how = "scrolls";
    }
    t.cols = f.cols;
    t.height = f.height;
}

// A scroll indicator right of the last column for a tab whose rows don't all fit (the Options movie has none): a dim
// track over the list area and a light thumb for the part shown. Drawn with the movie's drawing API into a clip of the
// pane.
constexpr double kBarX = 140, kBarW = 5, kMinThumb = 24;

void Rect(const std::string& clip, double x0, double y0, double x1, double y1, unsigned color, double alpha) {
    gfx::Call(g_root, clip + ".beginFill", {gfx::Value::Number(color), gfx::Value::Number(alpha)});
    gfx::Call(g_root, clip + ".moveTo", {gfx::Value::Number(x0), gfx::Value::Number(y0)});
    gfx::Call(g_root, clip + ".lineTo", {gfx::Value::Number(x1), gfx::Value::Number(y0)});
    gfx::Call(g_root, clip + ".lineTo", {gfx::Value::Number(x1), gfx::Value::Number(y1)});
    gfx::Call(g_root, clip + ".lineTo", {gfx::Value::Number(x0), gfx::Value::Number(y1)});
    gfx::Call(g_root, clip + ".endFill");
}

void DrawScrollBar(Tab& t) {
    double room = t.bottom - kTop;
    if (t.height <= room + 0.5 || t.scroll == t.scrollDrawn) return;
    std::string bar = t.pane + ".ds2fixScroll";
    if (t.scrollDrawn < 0)
        gfx::Call(g_root, t.pane + ".createEmptyMovieClip",
                  {gfx::Value::String("ds2fixScroll"), gfx::Value::Number(95)});
    t.scrollDrawn = t.scroll;
    gfx::Call(g_root, bar + ".clear");
    double thumb = std::max(kMinThumb, room * room / t.height);
    double y = kTop + (room - thumb) * t.scroll / (t.height - room);
    double x = kBarX + (t.cols - 1) * kColW;
    Rect(bar, x, kTop, x + kBarW, t.bottom, 0x000000, 45);
    Rect(bar, x, y, x + kBarW, y + thumb, 0xC8C8C8, 85);
}

void Layout(Tab& t) {
    double room = t.bottom - kTop;
    t.scroll = std::max(0.0, std::min(t.scroll, t.height - room));
    int above[kMaxCols], below[kMaxCols];
    std::fill(std::begin(above), std::end(above), -1);
    std::fill(std::begin(below), std::end(below), -1);
    auto inside = [&](const Row& r) { return r.y >= t.scroll - 0.5 && r.y + r.h <= t.scroll + room + 0.5; };
    // (r.y / r.h: the visible box; the clip sits clipOffset from its top)
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        const Row& r = t.rows[i];
        if (!Focusable(r) || inside(r) || r.col >= kMaxCols) continue;
        if (r.y < t.scroll) above[r.col] = i;
        else if (below[r.col] < 0) below[r.col] = i;
    }
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        Row& r = t.rows[i];
        bool standIn = r.col < kMaxCols && (i == above[r.col] || i == below[r.col]);
        int state = r.hidden ? 0 : inside(r) ? 1 : standIn ? 2 : 0;
        if (state != r.shown) {
            SetBool(r.path + "._visible", state != 0);
            SetNum(r.path + "._alpha", state == 2 ? 0 : 100);
            r.shown = state;
        }
        double x = r.x0 + r.col * kColW;
        if (x != r.shownX) {
            SetNum(r.path + "._x", x);
            r.shownX = x;
        }
        double y = kTop + r.y - t.scroll + r.clipOffset;
        if (y != r.shownY) {
            SetNum(r.path + "._y", y);
            r.shownY = y;
        }
    }
    DrawScrollBar(t);
}

// Moves the rows so row i is inside the area (with its section heading, if it is the section's first row in the
// column).
void ScrollTo(Tab& t, int i) {
    double room = t.bottom - kTop;
    const Row& r = t.rows[i];
    double top = r.y;
    for (int j = i - 1; j >= 0 && t.rows[j].setting < 0 && t.rows[j].col == r.col; --j) top = t.rows[j].y;
    bool first = true;
    for (int j = 0; j < i; ++j) first &= !(Focusable(t.rows[j]) && t.rows[j].col == r.col);
    if (first) top = 0;
    if (top < t.scroll) t.scroll = top;
    else if (r.y + r.h > t.scroll + room) t.scroll = r.y + r.h - room;
}

int CurrentTab() {
    double cat = 0;
    if (!Num("_root.g_SelectedCategory", cat)) return -1;
    int k = static_cast<int>(cat) - 1;
    return k >= 0 && k < static_cast<int>(g_tabs.size()) ? k : -1;
}

// ---- keys: where Up / Down / Left / Right go from row i (-1: nowhere / the movie's own handling)
int NavTarget(const Tab& t, int i, int dir) {
    const auto& rows = t.rows;
    int n = static_cast<int>(rows.size());
    if (i < 0 || i >= n) return -1;
    const Row& from = rows[i];
    if (dir == kUp || dir == kDown) {
        // Rows are in reading order (column by column, top to bottom): the previous / next focusable one, also across
        // the end of a column.
        int step = dir == kDown ? 1 : -1;
        for (int j = i + step; j >= 0 && j < n; j += step)
            if (Focusable(rows[j])) return j;
        return -1;
    }
    if (from.slider) return -1;  // Left / Right change the slider's value
    int step = dir == kRight ? 1 : -1;
    for (int c = from.col + step; c >= 0 && c < t.cols; c += step) {
        int best = -1;
        double bestD = 1e18, mid = from.y + from.h / 2;
        for (int j = 0; j < n; ++j) {
            const Row& r = rows[j];
            if (r.col != c || !Focusable(r)) continue;
            double d = std::fabs(r.y + r.h / 2 - mid);
            if (d < bestD) {
                bestD = d;
                best = j;
            }
        }
        if (best >= 0) return best;
    }
    return -1;
}

void UpdateNav() {
    int k = CurrentTab();
    bool on = k >= 0 && g_focusRow >= 0 && g_captureTab < 0 && !input::Blocked();
    for (int d = 0; d < 4; ++d) g_navTarget[d] = on ? NavTarget(g_tabs[k], g_focusRow, d) : -1;
    g_navOn = on;
}

// The help box: the focused setting's name and help text (and why it is greyed out, or that it applies after a
// restart). The text format is made smaller when the text doesn't fit.
void ShowHelp(Tab& t, const Row* r) {
    if (t.help.empty()) return;
    std::string text;
    if (r && r->setting >= 0) {
        auto& s = SettingOf(*r);
        text = s.label;
        if (s.help && *s.help) text += std::string("\n") + s.help;
        if (r->disabled && s.disabledHint) text += std::string("\n") + s.disabledHint + ".";
        if (s.restart) text += "\n(* after a restart)";
    }
    SetNum(t.pane + ".ds2fixFmt.size", kHelpSize);
    gfx::Value fmt;
    bool haveFmt = gfx::GetValue(g_root, (t.pane + ".ds2fixFmt").c_str(), fmt) && IsObject(fmt);
    if (haveFmt) gfx::Invoke(g_root, (t.help + ".setNewTextFormat").c_str(), &fmt, 1);
    SetStr(t.help + ".text", text);
    double h = 0;
    if (haveFmt && Num(t.help + ".textHeight", h) && h > kHelpH - 4) {
        SetNum(t.pane + ".ds2fixFmt.size", kHelpSmall);
        gfx::ReleaseValue(fmt);
        if (gfx::GetValue(g_root, (t.pane + ".ds2fixFmt").c_str(), fmt) && IsObject(fmt))
            gfx::Invoke(g_root, (t.help + ".setTextFormat").c_str(), &fmt, 1);
    }
    gfx::ReleaseValue(fmt);
}

// After a focus change: scroll the current tab to the focused row, show its help, work out where the keys go.
void OnFocus() {
    int k = CurrentTab();
    g_focusRow = -1;
    if (k < 0) {
        UpdateNav();
        return;
    }
    Tab& t = g_tabs[k];
    HideOldTitle(t);
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        double f = 0;
        if (t.rows[i].setting >= 0 && Num(t.rows[i].path + "._focused", f) && f != 0) {
            if (t.rows[i].shown == 2) {
                g_revealed = &t.rows[i];
                g_revealedAt = GetTickCount64();
            }
            g_focusRow = i;
            ScrollTo(t, i);
            break;
        }
    }
    Layout(t);
    ShowHelp(t, g_focusRow >= 0 ? &t.rows[g_focusRow] : nullptr);
    UpdateNav();
}

// Makes a key move (game thread, from the tick): the target is worked out again from the focus now.
void Navigate(int dir) {
    int k = CurrentTab();
    if (k < 0 || g_focusRow < 0 || g_captureTab >= 0) return;
    Tab& t = g_tabs[k];
    int from = g_focusRow, to = NavTarget(t, from, dir);
    if (to < 0) return;
    ScrollTo(t, to);  // shown before it takes the focus
    Layout(t);
    SetNum(t.rows[to].path + ".focused", 1);
    OnFocus();
    if (t.rows[to].col != t.rows[from].col || g_test)
        logger::Info("Mod Settings: {} from '{}' (column {}) to '{}' (column {}){}",
                     dir == kUp ? "Up" : dir == kDown ? "Down" : dir == kLeft ? "Left" : "Right",
                     SettingOf(t.rows[from]).label, t.rows[from].col + 1, SettingOf(t.rows[to]).label,
                     t.rows[to].col + 1, g_focusRow == to ? "" : ", NOT focused");
}

// Raw keyboard (window thread): arrow key presses with a target are taken for Navigate, with their releases.
void OnKey(RAWKEYBOARD& k) {
    int dir = k.VKey == VK_UP     ? kUp
              : k.VKey == VK_DOWN ? kDown
              : k.VKey == VK_LEFT ? kLeft
              : k.VKey == VK_RIGHT ? kRight
                                   : -1;
    if (dir < 0) return;
    unsigned bit = 1u << dir;
    if (k.Flags & RI_KEY_BREAK) {
        if (!(g_hiddenKeys.fetch_and(~bit) & bit)) return;
    } else {
        if (!g_navOn || g_navTarget[dir] < 0) {
            g_hiddenKeys.fetch_and(~bit);  // the movie gets this press, and its release
            return;
        }
        g_hiddenKeys.fetch_or(bit);
        int none = -1;
        g_navPending.compare_exchange_strong(none, dir);  // one move per tick; key repeats meanwhile are dropped
    }
    k.VKey = 0xFF;
    k.MakeCode = 0;
}

// Pad (the game's XInputGetState): the D-pad the same way, with its own repeat while held (the movie doesn't see the
// button meanwhile).
constexpr double kPadDelay = 0.4, kPadRepeat = 0.11;
void OnPad(DWORD user, WORD& buttons) {
    static constexpr WORD kBits[4] = {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT,
                                      XINPUT_GAMEPAD_DPAD_RIGHT};
    static WORD last = 0, taken = 0;
    static double repeatAt[4] = {};
    if (user != 0) return;
    WORD held = buttons;
    double now = timing::Seconds();
    for (int d = 0; d < 4; ++d) {
        WORD b = kBits[d];
        if (!(held & b)) {
            taken &= static_cast<WORD>(~b);
            continue;
        }
        if (taken & b) {
            buttons &= static_cast<WORD>(~b);
            if (now >= repeatAt[d] && g_navOn && g_navTarget[d] >= 0) {
                int none = -1;
                g_navPending.compare_exchange_strong(none, d);
                repeatAt[d] = now + kPadRepeat;
            }
        } else if (!(last & b) && g_navOn && g_navTarget[d] >= 0) {
            taken |= b;
            buttons &= static_cast<WORD>(~b);
            int none = -1;
            g_navPending.compare_exchange_strong(none, d);
            repeatAt[d] = now + kPadDelay;
        }
    }
    last = held;
}

// ---- building the page
// Arranges the tab icons for the tabs (see the top of the file). False if the movie's icons aren't there.
bool BuildSelectors(const std::vector<const char*>& groups) {
    struct Icon {
        const char* tab;
        int game;  // the game's icon: 1 Game (controller), 2 UI, 3 Audio (speaker), 4 Video (monitor)
    };
    static const Icon kIcons[] = {{"Graphics", 4}, {"Controls", 1}, {"Interface", 2}, {"General", 3}};
    std::string cur[5];
    bool used[5] = {};
    for (int i = 1; i <= 4; ++i) {
        cur[i] = "ds2fixSel" + std::to_string(i);
        if (!Rename(std::string(kPage) + ".m_OptionPaneSelector" + std::to_string(i), cur[i])) return false;
    }
    std::string icons;
    for (int k = 1; k <= static_cast<int>(groups.size()); ++k) {
        int game = 1;
        for (auto& ic : kIcons)
            if (std::strcmp(ic.tab, groups[k - 1]) == 0) game = ic.game;
        std::string target = "m_OptionPaneSelector" + std::to_string(k);
        static const char* kNames[] = {"", "controller", "UI", "speaker", "monitor"};
        if (!used[game]) {
            Rename(std::string(kPage) + "." + cur[game], target);
            cur[game] = target;
            used[game] = true;
            icons += std::string(icons.empty() ? "" : ", ") + groups[k - 1] + " " + kNames[game];
        } else {
            gfx::Call(g_root, std::string(kPage) + "." + cur[game] + ".duplicateMovieClip",
                      {gfx::Value::String(target.c_str()), gfx::Value::Number(400 + k)});
            icons += std::string(icons.empty() ? "" : ", ") + groups[k - 1] + " " + kNames[game] + " (copy)";
        }
        SetNum(std::string(kPage) + "." + target + "._x", kSelX + kSelStep * (k - 1));
        SetNum(std::string(kPage) + "." + target + "._y", kSelY);
        SetBool(std::string(kPage) + "." + target + "._visible", true);
    }
    for (int i = 1; i <= 4; ++i)
        if (!used[i]) SetBool(std::string(kPage) + "." + cur[i] + "._visible", false);
    SetNum(std::string(kPage) + ".m_RightCategoryButton._x", kSelX + kSelStep * (groups.size() - 1) + kRightButtonGap);
    logger::Info("Mod Settings: tab icons {}", icons);
    return true;
}

void BuildTab(int k, const char* name, const gfx::Value& rootObj) {
    Tab t;
    t.name = name;
    t.pane = Pane(k);
    for (auto* r : kGameRows) SetBool(t.pane + "." + r + "._visible", false);
    std::string title = InstanceAt(t.pane, 6);  // the pane's Header label (timeline depth 6 of sprite 69)
    auto& all = settings::All();
    // The tab's settings section by section, sections in the order they first appear (the registry interleaves some,
    // e.g. Graphics: Detail, Display, Detail).
    std::vector<std::string_view> sections;
    bool restart = false;
    for (auto& s : all) {
        if (settings::TabOf(s.group) != name) continue;
        restart |= s.restart;
        auto sec = settings::SectionOf(s.group);
        if (std::find(sections.begin(), sections.end(), sec) == sections.end()) sections.push_back(sec);
    }
    std::vector<int> order;
    for (auto sec : sections)
        for (int i = 0; i < static_cast<int>(all.size()); ++i)
            if (settings::TabOf(all[i].group) == name && settings::SectionOf(all[i].group) == sec) order.push_back(i);
    // The tab title: a copy of the pane's Header (the Header itself is re-created with the pane copy and its
    // on(construct) "textID = $UI.Options.Game.Header" runs after DS2Fix set its text: it kept "Game Options").
    // The same on(construct) sets "visible = true" on it, so hiding it once didn't last (session 6: the copy was drawn
    // over "Game Options"): it is also made transparent and moved off the screen, which on(construct) doesn't touch,
    // and that is applied again for the first seconds and at every focus change (HideOldTitle).
    // The section headings are copies too: of the tab title copy, not of the hidden Header (duplicateMovieClip copies
    // the clip's position and alpha, so copies of the hidden one were off screen: session 7, headings missing).
    std::string headingSource = title;
    double titleX = 0;
    if (!title.empty()) Num(title + "._x", titleX);
    if (!title.empty()) {
        std::string tabTitle = t.pane + ".ds2fixTitle";
        gfx::Call(g_root, title + ".duplicateMovieClip", {gfx::Value::String("ds2fixTitle"), gfx::Value::Number(99)});
        if (Exists(tabTitle)) {
            SetLabel(tabTitle, name);
            headingSource = tabTitle;
            t.oldTitle = title;
            HideOldTitle(t);
        } else {
            SetLabel(title, name);
        }
    }
    // "* after a restart" above the list at the right, for a tab with restart-only settings. The field is renamed
    // first: the rest of OnPageStart moves and fills m_OptionPane1.m_DifficultyText (the Game pane's difficulty text)
    // by name.
    std::string legend = t.pane + ".ds2fixLegend";
    bool hasLegend = Rename(t.pane + ".m_DifficultyText", "ds2fixLegend");
    if (hasLegend) {
        if (restart) {
            SetStr(legend + ".text", "* after a restart");
            SetNum(legend + "._width", kLegendW);
            SetNum(legend + "._x", g_right - kLegendW - g_paneX);
            SetNum(legend + "._y", kLegendY - g_paneY);
        }
        SetBool(legend + "._visible", restart);
    } else if (restart) {
        logger::Info("Mod Settings: tab '{}': no field for the \"* after a restart\" legend", name);
    }
    // The help box: a new text field in the legend's text format (the game's font, embedded), at the size wanted.
    if (hasLegend && g_right - kHelpX >= kHelpMinW) {
        std::string help = t.pane + ".ds2fixHelp";
        gfx::Call(g_root, t.pane + ".createTextField",
                  {gfx::Value::String("ds2fixHelp"), gfx::Value::Number(97), gfx::Value::Number(kHelpX - g_paneX),
                   gfx::Value::Number(kHelpY - g_paneY), gfx::Value::Number(g_right - kHelpX),
                   gfx::Value::Number(kHelpH)});
        gfx::Value fmt;
        bool made = Exists(help) && gfx::InvokeResult(g_root, (legend + ".getTextFormat").c_str(), nullptr, 0, fmt) &&
                    IsObject(fmt) && gfx::SetValue(g_root, (t.pane + ".ds2fixFmt").c_str(), fmt);
        gfx::ReleaseValue(fmt);
        if (made) {
            double embed = 1;
            Num(legend + ".embedFonts", embed);
            SetBool(help + ".embedFonts", embed != 0);
            SetBool(help + ".multiline", true);
            SetBool(help + ".wordWrap", true);
            SetBool(help + ".selectable", false);
            SetStr(t.pane + ".ds2fixFmt.align", "left");
            SetNum(t.pane + ".ds2fixFmt.leading", 2);
            t.help = help;
        } else {
            logger::Info("Mod Settings: tab '{}': no help box (text field or text format missing)", name);
        }
    }
    auto place = [&](Row& r, const Box& box, double gap) {
        r.gap = gap;
        r.h = box.bottom - box.top;
        r.clipOffset = -box.top;
        Num(r.path + "._x", r.x0);
    };
    const std::string_view* lastSection = nullptr;
    int n = 0;
    for (int i : order) {
        auto& s = all[i];
        auto section = settings::SectionOf(s.group);
        if (!lastSection || *lastSection != section) {
            lastSection = &*std::find(sections.begin(), sections.end(), section);
            if (!section.empty() && !title.empty()) {
                Row h;
                std::string clip = "ds2fixRow" + std::to_string(n);
                h.path = t.pane + "." + clip;
                gfx::Call(g_root, headingSource + ".duplicateMovieClip",
                          {gfx::Value::String(clip.c_str()), gfx::Value::Number(100 + n)});
                ++n;
                if (Exists(h.path)) {
                    SetLabel(h.path, std::string(section));
                    SetNum(h.path + "._x", titleX);
                    SetNum(h.path + "._alpha", 100);
                    place(h, kHeadingBox, kHeadingGap);
                    t.rows.push_back(h);
                }
            }
        }
        Row r;
        r.setting = i;
        r.slider = s.kind == Kind::Float || s.kind == Kind::Int || s.kind == Kind::Choice;
        std::string clip = "ds2fixRow" + std::to_string(n);
        r.path = t.pane + "." + clip;
        gfx::Call(g_root, t.pane + (r.slider ? ".m_AimSensitivity" : ".m_Rumble") + ".duplicateMovieClip",
                  {gfx::Value::String(clip.c_str()), gfx::Value::Number(100 + n)});
        ++n;
        if (!Exists(r.path)) {
            logger::Info("Mod Settings: row for '{}' could not be made", s.label);
            continue;
        }
        bool afterHeading = !t.rows.empty() && t.rows.back().setting < 0;
        place(r, r.slider ? kSliderBox : kToggleBox, afterHeading ? kRowGap - 2 : kRowGap);
        SetupRow(r, rootObj);
        r.hidden = HiddenNow(r);
        t.rows.push_back(r);
    }
    Arrange(t);
    std::string def;
    for (auto& r : t.rows)
        if (Focusable(r)) {
            def = r.path.substr(r.path.rfind('.') + 1);
            break;
        }
    if (!def.empty()) SetStr("_root.defaultSelections.m_OptionPane" + std::to_string(k), def);
    Layout(t);
    ShowHelp(t, nullptr);
    int sliders = 0, checks = 0;
    for (auto& r : t.rows)
        if (r.setting >= 0) ++(r.slider ? sliders : checks);
    logger::Info("Mod Settings: tab {} '{}': {} rows ({} checkbox / button rows, {} sliders), {} column(s) ({}), "
                 "tallest {:.0f} px of {:.0f} px{}",
                 k, name, checks + sliders, checks, sliders, t.cols, t.how, t.height, t.bottom - kTop,
                 t.help.empty() ? "" : ", help box");
    g_tabs.push_back(std::move(t));
}

// The page's geometry from the visible part of the stage (movie units): how many columns fit, where the right edge is.
void Measure() {
    double vx = 0, vy = 0, vw = 0, vh = 0;
    bool vr = Num("Stage.visibleRect.x", vx) && Num("Stage.visibleRect.y", vy) && Num("Stage.visibleRect.width", vw) &&
              Num("Stage.visibleRect.height", vh) && vw > 0 && vh > 0;
    double right = vr ? std::min(kStageW, vx + vw) : kStageW;
    g_right = right - kEdge;
    g_paneX = 320, g_paneY = 419;
    Num(Pane(1) + "._x", g_paneX);
    Num(Pane(1) + "._y", g_paneY);
    // Column c reaches to the scroll bar's right edge: pane x kBarX + kBarW + c * kColW.
    double room = g_right - (g_paneX + kBarX + kBarW);
    g_maxCols = std::clamp(1 + static_cast<int>(std::floor(room / kColW)), 1, kMaxCols);
    logger::Info("Mod Settings: visible stage {}, up to {} column(s), right edge x {:.0f}, help box {}",
                 vr ? std::format("x {:.0f}..{:.0f} y {:.0f}..{:.0f}", vx, vx + vw, vy, vy + vh)
                    : std::string("unknown (taken as the whole 1280 x 720 stage)"),
                 g_maxCols, g_right, g_right - kHelpX >= kHelpMinW ? "fits" : "doesn't fit");
}

// The screen's header text ("Options": a text field inside the unnamed clip at depth 5 of m_PageMC).
void SetHeader() {
    std::string header = InstanceAt(kPage, 5);
    std::string text = header.empty() ? "" : InstanceAt(header, 2);
    std::string old;
    if (!text.empty() && gfx::GetString(g_root, (text + ".text").c_str(), old)) {
        SetStr(text + ".text", kTitle);
        logger::Info("Mod Settings: header '{}' -> '{}'", old, kTitle);
    } else {
        logger::Info("Mod Settings: header text not found, left as is");
    }
}

bool Build(void* root) {
    g_root = root;
    g_tabs.clear();
    g_captureTab = g_captureRow = -1;
    const char* window = fixes::gamestate::ActiveWindowName();
    std::string src = Pane(1);
    if (!Exists(src + ".m_Rumble") || !Exists(src + ".m_AimSensitivity") ||
        !Exists(std::string(kPage) + ".m_OptionPaneSelector4")) {
        logger::Info("Mod Settings: the Options screen's rows were not found, it stays the game's Options");
        g_root = nullptr;
        return false;
    }
    auto groups = settings::Groups();
    int count = static_cast<int>(groups.size());
    for (int k = 1; k <= count; ++k)
        gfx::Call(g_root, src + ".duplicateMovieClip",
                  {gfx::Value::String(("ds2fixPane" + std::to_string(k)).c_str()), gfx::Value::Number(300 + k)});
    for (int k = 1; k <= 4; ++k)
        if (Rename(Pane(k), "ds2fixGamePane" + std::to_string(k)))
            SetBool(std::string(kPage) + ".ds2fixGamePane" + std::to_string(k) + "._visible", false);
    int panes = 0;
    for (int k = 1; k <= count; ++k)
        panes += Rename(std::string(kPage) + ".ds2fixPane" + std::to_string(k), "m_OptionPane" + std::to_string(k));
    bool icons = BuildSelectors(groups);
    Measure();
    gfx::Value rootObj;
    gfx::GetValue(g_root, "_root", rootObj);
    for (int k = 1; k <= count && k <= panes; ++k) BuildTab(k, groups[k - 1], rootObj);
    gfx::ReleaseValue(rootObj);
    SetHeader();
    int rows = 0, onPage = 0;
    for (auto& t : g_tabs) {
        rows += static_cast<int>(t.rows.size());
        for (auto& r : t.rows) onPage += r.setting >= 0;
    }
    logger::Info("Mod Settings: {} of {} settings on the page{}", onPage, settings::All().size(),
                 onPage < static_cast<int>(settings::All().size()) ? " (SOME MISSING, see the lines above)" : "");
    logger::Info("Mod Settings: page built from the Options screen ({}; window '{}'): {} tabs, {} rows{}{}", g_from,
                 window ? window : "", g_tabs.size(), rows, panes < count ? ", SOME PANES MISSING" : "",
                 icons ? "" : ", tab icons NOT arranged");
    g_shown = true;
    return true;
}

// ---- values
std::string IniText(const settings::Setting& s) {
    return settings::Narrow(config::GetString(s.section, s.key));
}

void Sound(const char* name) {
    gfx::Value a[3] = {gfx::Value::String("Sound"), gfx::Value::String("playUISoundByName"), gfx::Value::String(name)};
    gfx::CallGame("A", a, 3);
}

// Every row shows its setting's current value again (after a graphics preset changed several at once).
void RefreshValues() {
    for (auto& t : g_tabs)
        for (auto& r : t.rows) {
            if (r.setting < 0) continue;
            auto& s = SettingOf(r);
            settings::Value v = settings::Read(s);
            if (r.slider) {
                SetStr(r.path + "._label", settings::Format(s, v));
                SetNum(r.path + ".sliderValue", SliderIndex(s, v));
            } else if (s.kind == Kind::Bool) {
                SetBool(r.path + ".toggled", v.f != 0);
            }
        }
}

void Commit(const settings::Setting& s, const settings::Value& v) {
    unsigned gen = settings::Generation();
    bool restart = settings::Write(s, v);
    logger::Info("Mod Settings: '{}' = {} (DS2Fix.ini [{}] {} = {}){}", s.label, settings::Format(s, v),
                 settings::Narrow(s.section), settings::Narrow(s.key), IniText(s), restart ? ", after a restart" : "");
    if (settings::Generation() != gen) RefreshValues();
}

void RefreshDisabled() {
    for (auto& t : g_tabs) {
        bool changed = false, flow = false;
        for (auto& r : t.rows) {
            bool was = r.disabled;
            UpdateDisabled(r, false);
            changed |= was != r.disabled;
            bool hid = HiddenNow(r);
            if (hid != r.hidden) {  // the HUD layout preset went to / left Custom: the columns are made again
                r.hidden = hid;
                flow = true;
            }
        }
        if (flow) Arrange(t);
        if (flow || changed) Layout(t);
    }
    UpdateNav();
}

bool FindRow(int setting, int& tab, int& row) {
    for (int k = 0; k < static_cast<int>(g_tabs.size()); ++k)
        for (int i = 0; i < static_cast<int>(g_tabs[k].rows.size()); ++i)
            if (g_tabs[k].rows[i].setting == setting) {
                tab = k;
                row = i;
                return true;
            }
    return false;
}

void StartCapture(int tab, int row) {
    g_captureTab = tab;
    g_captureRow = row;
    Row& r = g_tabs[tab].rows[row];
    SetText(r, RowText(r, true));
    input::SetBlocked(true);
    logger::Info("Mod Settings: '{}' waits for a key", SettingOf(r).label);
}

// "A parent setOption (name, value)" from one of our rows.
void OnChange(const char* name, const gfx::Value* value) {
    int idx = std::atoi(name + std::strlen(kPrefix));
    int tab = -1, row = -1;
    if (idx < 0 || idx >= static_cast<int>(settings::All().size()) || !FindRow(idx, tab, row)) return;
    Row& r = g_tabs[tab].rows[row];
    auto& s = settings::All()[idx];
    if (r.disabled) return;
    if (&r == g_revealed && GetTickCount64() - g_revealedAt < 600 && s.kind != Kind::Key) {
        // A click on the invisible row below / above the area: it only scrolls in, the value stays.
        settings::Value cur = settings::Read(s);
        if (s.kind == Kind::Bool) SetBool(r.path + ".toggled", cur.f != 0);
        else if (r.slider) SetNum(r.path + ".sliderValue", SliderIndex(s, cur));
        g_revealed = nullptr;
        logger::Info("Mod Settings: '{}' was clicked while scrolled out, only scrolled in", s.label);
        return;
    }
    g_revealed = nullptr;
    settings::Value v = settings::Read(s);
    double d = 0;
    switch (s.kind) {
        case Kind::Bool:
            v.f = ((value->type & 0x8F) == 2 ? value->b : value->Num(d) && d != 0) ? 1.f : 0.f;
            Commit(s, v);
            Sound("UI_options_value_confirm");
            break;
        case Kind::Float:
        case Kind::Int:
        case Kind::Choice: {
            if (!value->Num(d)) return;
            int k = static_cast<int>(std::lround(d));
            settings::Value old = v;
            if (s.kind == Kind::Choice) {
                int n = static_cast<int>(s.choices.size());
                k = std::max(0, std::min(k, n - 1));
                if (!settings::ChoiceOffered(s, static_cast<size_t>(k), old.text)) {
                    // Not offered (an armor look the player doesn't have): the next offered one in the direction the
                    // slider moved, else stay.
                    int cur = std::max(0, settings::ChoiceIndex(s, old.text));
                    int dir = k >= cur ? 1 : -1, j = k;
                    while (j >= 0 && j < n && !settings::ChoiceOffered(s, static_cast<size_t>(j), old.text)) j += dir;
                    k = j >= 0 && j < n ? j : cur;
                    SetNum(r.path + ".sliderValue", k);
                }
                v.text = s.choices[k];
            } else {
                v.f = settings::StepValue(s, k);
            }
            SetText(r, settings::PageText(s, v));
            if (settings::Format(s, v) != settings::Format(s, old) || v.text != old.text) Commit(s, v);
            break;
        }
        case Kind::Key:
            StartCapture(tab, row);
            break;
        case Kind::Action:
            logger::Info("Mod Settings: '{}' chosen", s.label);
            if (s.apply) s.apply();
            if (s.pageStatus)
                if (const char* st = s.pageStatus(); st && *st && std::strlen(st) <= settings::kPageCheckChars)
                    SetText(r, st);
            Sound("UI_options_value_confirm");
            break;
    }
    RefreshDisabled();
}

void EndCapture(int vk, int holdVk, bool padB) {
    Row& r = g_tabs[g_captureTab].rows[g_captureRow];
    auto& s = SettingOf(r);
    if (vk > 0) {
        settings::Value v;
        v.text = config::KeyName(vk);
        Commit(s, v);
    } else {
        logger::Info("Mod Settings: '{}' key capture cancelled", s.label);
    }
    if (Alive()) SetText(r, RowText(r));
    g_captureTab = g_captureRow = -1;
    g_holdVk = holdVk;
    g_holdPadB = padB;
}

bool PadB() {
    XINPUT_STATE st{};
    return input::ReadPad(0, &st) == ERROR_SUCCESS && (st.Gamepad.wButtons & XINPUT_GAMEPAD_B);
}

// ---- test mode (tools/modmenutest.ps1)
struct Test {
    int step = 0;  // 0 waiting, 1.. tabs shown, then the toggle row, then done
    double next = 0;
    bool done = false;
} g_testRun;

double Now() { return GetTickCount64() / 1000.0; }

void TestTick() {
    if (!g_test || g_testRun.done || !g_root || !Alive() || Now() < g_testRun.next) return;
    int count = static_cast<int>(g_tabs.size());
    int s = g_testRun.step++;
    if (s < count) {
        gfx::Call(g_root, "_root.changeCategory", {gfx::Value::Number(s + 1)});
        Tab& t = g_tabs[s];
        int shown = 0, focusable = 0;
        std::string bad;
        for (auto& r : t.rows) {
            shown += r.shown == 1;
            focusable += Focusable(r);
            if (r.shown != 1) continue;
            // The movie has the row where the layout put it, inside the list area and the visible stage.
            double x = 0, y = 0;
            bool read = Num(r.path + "._x", x) && Num(r.path + "._y", y);
            double top = y - r.clipOffset, right = g_paneX + x + (r.setting < 0 ? 0 : r.slider ? 339 : 310);
            const char* why = !read                                          ? "unreadable"
                              : std::fabs(x - r.shownX) > 0.5 || std::fabs(y - r.shownY) > 0.5 ? "moved"
                              : top < kTop - 0.5 || top + r.h > t.bottom + 0.5               ? "outside the area"
                              : right > g_right + kEdge + 0.5                                ? "past the right edge"
                                                                                             : nullptr;
            if (why && bad.size() < 200)
                bad += std::format("{}'{}' {} (x {:.0f} y {:.0f})", bad.empty() ? "" : "; ",
                                   r.setting < 0 ? "heading" : SettingOf(r).label, why, x, y);
        }
        logger::Info("ModMenuTest: tab {}/{} '{}' shown: {} rows, {} on screen, {} focusable, current tab {}, {} "
                     "column(s), scrolls {}, help box {}, layout {}",
                     s + 1, count, t.name, t.rows.size(), shown, focusable, CurrentTab() + 1, t.cols,
                     t.height > t.bottom - kTop + 0.5 ? "yes" : "no", t.help.empty() ? "no" : "yes",
                     bad.empty() ? "ok" : "BAD: " + bad);
        g_testRun.next = Now() + 3.0;
        return;
    }
    // Every setting has a row (the F2 menu lists them all); the HUD layout preset row where it is (session 2026-12-01:
    // reported missing).
    {
        std::string missing;
        int rows = 0;
        for (int i = 0; i < static_cast<int>(settings::All().size()); ++i) {
            int tb = -1, rw = -1;
            if (FindRow(i, tb, rw)) {
                ++rows;
                auto& x = settings::All()[i];
                if (std::wcscmp(x.section, L"HUDLayout") == 0 && std::wcscmp(x.key, L"Preset") == 0) {
                    Row& pr = g_tabs[tb].rows[rw];
                    std::string text;
                    double vis = 0, alpha = 0;
                    gfx::GetString(g_root, (pr.path + ".text").c_str(), text);
                    Num(pr.path + "._visible", vis);
                    Num(pr.path + "._alpha", alpha);
                    logger::Info("ModMenuTest: '{}' row: tab {} '{}', column {}, y {:.0f}, text '{}', visible {}, "
                                 "alpha {:.0f}, disabled {}",
                                 x.label, tb + 1, g_tabs[tb].name, pr.col + 1, pr.y, text, vis != 0 ? 1 : 0, alpha,
                                 pr.disabled ? 1 : 0);
                }
            } else if (missing.size() < 300) {
                missing += std::string(missing.empty() ? "" : ", ") + settings::All()[i].label;
            }
        }
        logger::Info("ModMenuTest: {} of {} settings have a row{}", rows, settings::All().size(),
                     missing.empty() ? "" : " (MISSING: " + missing + ")");
    }
    // The row the script toggles: Crash log (only read at startup, so toggling it changes nothing in the session).
    int tab = -1, row = -1;
    for (int i = 0; i < static_cast<int>(settings::All().size()); ++i) {
        auto& x = settings::All()[i];
        if (std::wcscmp(x.section, L"CrashLog") == 0 && std::wcscmp(x.key, L"Enabled") == 0) FindRow(i, tab, row);
    }
    g_testRun.done = true;
    if (tab < 0) {
        logger::Info("ModMenuTest: FAILED, the Crash log row was not found");
        return;
    }
    gfx::Call(g_root, "_root.changeCategory", {gfx::Value::Number(tab + 1)});
    Row& r = g_tabs[tab].rows[row];
    ScrollTo(g_tabs[tab], row);  // shown before it takes the focus
    Layout(g_tabs[tab]);
    SetNum(r.path + ".focused", 1);
    OnFocus();
    double f = 0;
    Num(r.path + "._focused", f);
    auto target = [&](int dir) {
        int to = NavTarget(g_tabs[tab], row, dir);
        return to < 0 ? std::string("none") : "'" + std::string(SettingOf(g_tabs[tab].rows[to]).label) + "'";
    };
    logger::Info("ModMenuTest: READY to toggle '{}' (tab {} '{}', focused {}, DS2Fix.ini [CrashLog] Enabled = {}) "
                 "column {} of {}, keys: left {}, right {}, up {}, down {}",
                 SettingOf(r).label, tab + 1, g_tabs[tab].name, f != 0 ? "yes" : "NO", IniText(SettingOf(r)),
                 r.col + 1, g_tabs[tab].cols, target(kLeft), target(kRight), target(kUp), target(kDown));
}

// ---- hooks
void OnTick() {
    if (g_pending && GetTickCount64() - g_pendingAt > kPendingMs) {
        g_pending = false;
        logger::Info("Mod Settings: no Options screen opened after the {} request, request dropped", g_from);
    }
    if ((g_holdVk || g_holdPadB) && !(g_holdVk && input::KeyDown(g_holdVk)) && !(g_holdPadB && PadB())) {
        g_holdVk = 0;
        g_holdPadB = false;
        input::SetBlocked(menu::IsOpen());
    }
    if (g_captureTab >= 0) {
        if (!Alive()) {
            g_captureTab = g_captureRow = -1;
            input::SetBlocked(menu::IsOpen());
        } else if (input::KeyDown(VK_ESCAPE)) {
            EndCapture(0, VK_ESCAPE, false);
        } else if (PadB()) {
            EndCapture(0, 0, true);
        } else {
            for (int vk = 3; vk < 255; ++vk) {  // not the left / right mouse buttons (used to click the row)
                if (vk == VK_ESCAPE || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
                if (input::KeyDown(vk)) {
                    EndCapture(vk, vk, false);
                    break;
                }
            }
        }
    }
    if (g_loadCheckAt > 0 && Now() >= g_loadCheckAt && Alive()) {
        // The CLIK rows initialise in onLoad (checkbox click handler, slider setup). Copies made with
        // duplicateMovieClip get it from the player; if one didn't, it is run here.
        g_loadCheckAt = 0;
        int missing = 0, total = 0;
        for (auto& t : g_tabs)
            for (auto& r : t.rows) {
                double init = 0;
                ++total;
                if (gfx::GetNumber(g_root, (r.path + ".initialized").c_str(), init) && init != 0) continue;
                ++missing;
                gfx::Call(g_root, r.path + ".onLoad");
            }
        logger::Info("Mod Settings: {} of {} rows initialised by the player{}", total - missing, total,
                     missing ? std::format(", onLoad called for {}", missing) : std::string());
    }
    if (g_hideTitlesUntil > 0 && Alive()) {  // the pane copies' deferred on(construct) runs after the build
        for (auto& t : g_tabs) HideOldTitle(t);
        if (Now() >= g_hideTitlesUntil) g_hideTitlesUntil = 0;
    }
    if (g_afterClose > 0 && Now() >= g_afterClose) {
        g_afterClose = 0;
        const char* w = fixes::gamestate::ActiveWindowName();
        logger::Info("Mod Settings: 3 s after closing: window '{}', {}, input blocked {}, F2 menu open {}, page movie {}, "
                     "request pending {}",
                     w ? w : "", fixes::gamestate::InGameplay() ? "gameplay" : fixes::gamestate::Reason(),
                     input::Blocked() ? 1 : 0, menu::IsOpen() ? 1 : 0, g_root ? "STILL SET" : "none", g_pending ? 1 : 0);
    }
    if (g_navOn && (!g_root || !Alive())) g_navOn = false;  // the page went away without its Back: keys are the game's
    if (int dir = g_navPending.exchange(-1); dir >= 0 && g_root && Alive()) Navigate(dir);
    if (g_root && g_focusRow >= 0 && g_navOn == (input::Blocked() || g_captureTab >= 0) && Alive())
        UpdateNav();  // off during a key capture / input hold (the keys are the capture's), on again after
    TestTick();
}

bool OnExternal(void* root, const char* method, gfx::Value* a, unsigned n) {
    if (std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = a[0].Str();
    const char* fn = a[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0) return false;
    if (std::strcmp(fn, "querySupportPCOptions") == 0) {
        if (root == g_root) {  // a new Options screen in the same movie root
            g_root = nullptr;
            g_shown = false;
        }
        if (!g_pending) return false;  // the game's own Options
        g_pending = false;
        g_testRun = Test{};
        g_testRun.next = Now() + 2.0;
        g_lastCall = GetTickCount64();
        g_loadCheckAt = Now() + 0.5;
        g_hideTitlesUntil = Now() + 3.0;
        g_revealed = nullptr;
        g_navOn = false;
        g_navPending = -1;
        g_focusRow = -1;
        return Build(root);  // the query is dropped (see the top of the file); kept if the page couldn't be built
    }
    if (root != g_root) return false;
    g_lastCall = GetTickCount64();
    if (std::strcmp(fn, "setOption") == 0 && n >= 4) {
        const char* name = a[2].Str();
        if (!name || std::strncmp(name, kPrefix, std::strlen(kPrefix)) != 0) return false;
        OnChange(name, &a[3]);
        return true;
    }
    if (std::strcmp(fn, "updateNavigationButton") == 0) {
        const char* which = n >= 3 ? a[2].Str() : nullptr;
        if (which && std::strcmp(which, "accept") == 0) OnFocus();
        return false;
    }
    if (std::strcmp(fn, "onExit") == 0) {
        // Nothing of the page may outlive it: key capture, the input block it holds, the movie, the rows. The
        // ExternalInterface filter stays installed but only acts on a new Request or on this (now cleared) movie.
        bool capture = g_captureTab >= 0, hold = g_holdVk || g_holdPadB;
        g_captureTab = g_captureRow = -1;
        g_holdVk = 0;
        g_holdPadB = false;
        if (capture || hold) input::SetBlocked(menu::IsOpen());
        g_root = nullptr;
        g_shown = false;
        g_navOn = false;
        g_navPending = -1;
        g_focusRow = -1;
        g_tabs.clear();
        g_revealed = nullptr;
        g_loadCheckAt = 0;
        g_hideTitlesUntil = 0;
        g_pending = false;
        g_afterClose = Now() + 3.0;
        logger::Info("Mod Settings: page closed (key capture {}, input hold {}, now: input blocked {}, F2 menu open {}; "
                     "the game's Back goes on)",
                     capture ? "cancelled" : "none", hold ? "released" : "none", input::Blocked() ? 1 : 0,
                     menu::IsOpen() ? 1 : 0);
    }
    return false;
}
}  // namespace

void Request(const char* from) {
    g_pending = true;
    g_pendingAt = GetTickCount64();
    g_from = from;
    logger::Info("Mod Settings: requested from the {}, the next Options screen becomes the page", from);
}

void SetTest(bool on) { g_test = on; }

bool Shown() { return g_shown.load(); }

void Install() {
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("Mod Settings: page NOT available (Scaleform hooks missing)");
        return;
    }
    gfx::AddExternalFilter(OnExternal);
    fixes::framelimiter::AddTickListener(&OnTick);
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
}
}  // namespace menu::modpage
