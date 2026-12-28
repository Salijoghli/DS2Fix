// The native "Mod Settings" page: the game's own Options screen, filled with DS2Fix's settings.
//
// The Options screen is the movie ui_inventory/CharacterMenu_Options (dump <dumps>\swf2, decompiled AS in
// <dumps>\as2\CharacterMenu_Options), shown by the windows charactermenu_optionsfrompausemenu (pause menu) and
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
//   3. arranges the tab icons (seven: closer together than the game's, modpagelogic kSel*): Graphics = monitor
//      (Video), Controller = controller (Game), Interface = UI, General = speaker (Audio); the movie has only four, so
//      Controls ('movelist', the Key Bindings icon), Accessibility ('character') and Cheats ('stats') get one of the
//      character menu's category icons (CategoryIconMC from SH_CLIK_Library, which the movie imports) over an
//      invisible copy of the controller icon that does the click and the selection (a visible copy if the category
//      icon can't be shown, logged); no tab title above them, the icons' tooltips name the tabs; the strip's box is
//      stretched to hold all seven (WidenTabStrip);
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
// Grid (layout maths in src/modpagelogic.h, unit tested): the list area runs from under the tab icons to just above
// the button bar, and a tab's rows flow into columns side by side, as many as the visible part of the stage
// (Stage.visibleRect in movie units, clipped to the stage) has room for, up to 3 (3 at 16:9 and any wider screen),
// closer together or moved in where the movie is cropped. Positions are the SWF's (the Game pane at 320, 419, its rows
// at x -203, its Header at -212.5), never read back from the copies while they are built (fresh copies read _x / _y
// as 0 there: v0.6.0 put the rows 203 px right of their headings and its help box off the screen). Every row of a
// column has its body (the dark backing) at the same left and right edge (checkbox rows at the game's size, slider
// rows narrowed to their width; a slider's pointed ends reach past them), every row and heading takes one slot (kSlot)
// on the same Y lines in every column, and every column's first slot is its title slot (a heading, or empty above
// the rows of a section going on from the column before), so all columns' rows start on the same line. A tab spreads
// over the columns as short as it can: whole sections per column where that fits the list area, else sections split
// between rows, never leaving a single row of a section alone in a column where that can be helped. The tab strip
// is raised into the band its hidden title left (RaiseTabStrip), which gives the list a ninth slot. Settings that
// apply after a restart keep their "*" (their tooltip says what it means).
// A tab that still doesn't fit scrolls (all columns together, whole slots): only the rows inside the area are shown (a
// heading only together with its first row), plus per column the next focusable row above and below at alpha 0, so
// the movie's directional focus search (Selection.findFocus, which skips invisible clips: the left stick) can step
// onto them; when one gets the focus (every focus change ends in the movie's updateNavItem -> "A parent
// updateNavigationButton"), the rows move so it is inside.
// On a tab that scrolls, the mouse wheel moves the rows a slot per notch (the focus stays where it is) and the scroll
// indicator can be dragged.
// Keys: the arrow keys and the D-pad move the focus themselves (the movie's geometric search could jump between
// columns): Up / Down the row above / below in the column, past the end of a column on to the next / previous column
// (also W / S, and the mouse wheel on a tab that fits: fixes/menuscroll sends them as arrow presses); Left / Right
// to the nearest row of the column beside it, except on a slider, which keeps Left / Right for its value. A move is taken from the key /
// pad filter (the movie never sees that press or its release) and made on the next tick (`focused` = 1, the movie's own
// focus path: sound, nav prompts).
// Tooltip: while the mouse rests on a row for half a second, a small box right below the row shows the setting's short
// help (settings::Tip), above a tab icon the tab's name; with the controller the focused row's after a second; none for
// keyboard use. No permanent help text on the page
// (DS2Fix.ini has the full help). A Choice row with a colour per choice (the waypoint colour) shows the chosen colour as a swatch.
// The Controller tab's button rows show controller icons: the row's button left of its text, the button it sends at the
// right end (the game's own when its pad icon package is loaded, else drawn; see PadIconTick).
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
#include <cwchar>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "accessinputlogic.h"
#include "buildcheck.h"
#include "menucloselogic.h"
#include "fixes/padbinds.h"
#include "padbindslogic.h"
#include "config.h"
#include "diag/diag.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/narration.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "menu/menuclose.h"
#include "menu/menu.h"
#include "fixes/menutext.h"
#include "modpagelogic.h"
#include "narrationlogic.h"
#include "settings.h"
#include "testinput.h"
#include "timing.h"

namespace menu::modpage {
namespace {
using settings::Kind;

constexpr const char* kPage = "_root.m_PageMC";
constexpr const char* kPrefix = "ds2fix_";  // optionName of our rows: ds2fix_<index in settings::All()>
constexpr const char* kTitle = "Mod Settings";
namespace ml = modpagelogic;
// Tab icons: the game's four at x 161, 216, 271, 326 (y 189), ours at modpagelogic kSel*; the right arrow button 64 px
// after the last.
// The Game pane's own rows (sprite 69), hidden in our copies.
constexpr const char* kGameRows[] = {"m_AimSensitivity", "m_AutoCollect", "m_DamageIndicators",
                                     "m_Rumble",         "m_InvertAxis",  "m_Difficulty",
                                     "m_DifficultyText", "m_InvertXAxis", "m_CameraAutoCenter"};
constexpr ULONGLONG kPendingMs = 20000;  // a Request is used by an Options screen opening within this time
constexpr double kPadDimAlpha = 35;      // a controller button row's icons while the row is greyed out

// A row or a section heading; its place in the columns (col, y, h, hidden, focusable) is modpagelogic's.
struct Row : ml::Item {
    int setting = -1;  // index in settings::All(); -1 = section heading
    std::string path;
    std::string heading;  // a heading's text
    bool slider = false;
    bool disabled = false;
    double shownX = 1e9, shownY = 1e9;  // last placement sent to the movie
    int shown = -1;       // -1 unknown, 0 hidden, 1 shown, 2 focus stand-in (visible at alpha 0)
    // Controller button rows (Setting::padButton): the button whose icon each icon clip holds (0 the row's button at the
    // left, 1 the chosen one at the right; -1 none, -2 not made yet) and whether it was fitted to its square yet.
    int padIcon[3] = {-2, -2, -2};
    bool padFitted[3] = {false, false, false};
};

struct Tab {
    std::string name, pane;
    std::vector<Row> rows;
    ml::Fit fit;
    double scroll = 0;
    std::string oldTitle;     // the pane's own Header, kept out of sight (see HideOldTitle)
    std::string tabTitle;     // its copy, the source of the section headings, kept out of sight too
    double scrollDrawn = -1;  // the scroll position the scroll indicator was last drawn for
};

void* g_root = nullptr;  // the Options movie while it is the Mod Settings page (game thread)
std::atomic<bool> g_shown{false};  // Shown(): the page is up (any thread)
std::vector<Tab> g_tabs;
bool g_pending = false;
ULONGLONG g_pendingAt = 0;
const char* g_from = "";
bool g_test = false;
int g_captureTab = -1, g_captureRow = -1;  // Key row waiting for a key (or a controller action row for a button)
bool g_capturePad = false;                 // the capture is a controller action row's (Setting::padAction)
int g_padSwap = -1;                        // a taken button pressed once: pressing it again swaps
bool g_padArmed = false;                   // every pad button was up since the capture started
uint32_t g_padLast = 0;                    // pad buttons down at the last tick (pr::Pressed bits)
bool g_padEscDown = false;
uint32_t g_holdPadMask = 0;                // input stays blocked until these pad buttons are up
int g_holdVk = 0;                          // input stays blocked until this key (or pad B) is up
bool g_holdPadB = false;
// A row that was a focus stand-in (invisible) when it got the focus: a mouse press there focuses it (it scrolls in)
// and the release would then change it, so a change right after that is undone.
const Row* g_revealed = nullptr;
ULONGLONG g_revealedAt = 0;
double g_loadCheckAt = 0;  // when to check that the rows ran their CLIK init (onLoad)
double g_afterClose = 0;   // when to log the state after the page closed
double g_hideTitlesUntil = 0;  // keep the panes' own titles hidden every frame until then
// Page geometry from the visible stage (Measure): columns and list area (stage units).
ml::Area g_area;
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
    if (s.padAction >= 0 && !capturing) {  // a row on a gear stepping button says so (its icon: the button)
        int step = fixes::padbinds::GearStep(s.padAction);
        if (step) return modpagelogic::kGearStepText[step > 0 ? 1 : 0];
        const char* both = ::padbinds::HoldRowText(s.padAction);  // gear with the Wrath button held: both uses
        if (both && fixes::padbinds::GearModeNow() == ::padbinds::GearMode::Hold) return both;
    }
    if (s.padGear && fixes::padbinds::GearModeNow() != ::padbinds::GearMode::Off) return settings::PageLabel(s) + ":";  // then its icons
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
    bool dis = (s.enabled && !s.enabled()) || buildcheck::RowUnavailable(s.section, s.key);
    if (dis == r.disabled && !(force && dis)) return;
    r.disabled = dis;
    SetBool(r.path + ".disabled", dis);
    if (r.slider) SetBool(r.path + ".m_Slider.disabled", dis);
    if (s.padButton >= 0 || s.padAction >= 0 || s.padGear)
        for (const char* c : {".ds2fixPad0", ".ds2fixPad1", ".ds2fixPad2", ".ds2fixPadPlus"}) SetNum(r.path + c + "._alpha", dis ? kPadDimAlpha : 100);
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
    // An action row on a gear stepping button names DS2Fix's use from the start, not only after a refresh.
    SetText(r, s.padAction >= 0 || s.padGear ? RowText(r) : settings::PageText(s, v));
    UpdateDisabled(r, true);
}

// The pane's own Header (title "Game Options") and the tab title copied from it (the headings' source; no title shows
// above the tab icons: review in game 2026-12-03, the icons' tooltips name the tabs), see BuildTab.
void HideOldTitle(const Tab& t) {
    for (const std::string* clip : {&t.oldTitle, &t.tabTitle}) {
        if (clip->empty()) continue;
        SetBool(*clip + "._visible", false);
        SetNum(*clip + "._alpha", 0);
        SetNum(*clip + "._x", -5000);
    }
}

// ---- columns and scrolling (modpagelogic)
void SyncFocusable(Tab& t) {
    for (auto& r : t.rows) r.focusable = Focusable(r);
}

void Arrange(Tab& t) {
    SyncFocusable(t);
    t.fit = ml::Arrange(t.rows, g_area.cols, g_area.Slots());
}

// A scroll indicator right of the last column for a tab whose rows don't all fit (the Options movie has none): a dim
// track over the list area and a light thumb for the part shown (modpagelogic::Thumb). Drawn with the movie's drawing
// API into a clip of the pane. The mouse wheel scrolls the tab, and the indicator can be dragged (see WheelTick).

void Rect(const std::string& clip, double x0, double y0, double x1, double y1, unsigned color, double alpha) {
    gfx::Call(g_root, clip + ".beginFill", {gfx::Value::Number(color), gfx::Value::Number(alpha)});
    gfx::Call(g_root, clip + ".moveTo", {gfx::Value::Number(x0), gfx::Value::Number(y0)});
    gfx::Call(g_root, clip + ".lineTo", {gfx::Value::Number(x1), gfx::Value::Number(y0)});
    gfx::Call(g_root, clip + ".lineTo", {gfx::Value::Number(x1), gfx::Value::Number(y1)});
    gfx::Call(g_root, clip + ".lineTo", {gfx::Value::Number(x0), gfx::Value::Number(y1)});
    gfx::Call(g_root, clip + ".endFill");
}

// A Choice row with a colour per choice (Setting::swatch: the waypoint colour) shows the chosen colour as a small
// square at the right of its label line, inside the row's body (a clip of the row: it moves and hides with it).
void DrawSwatch(const Row& r) {
    if (r.setting < 0 || !SettingOf(r).swatch) return;
    auto& s = SettingOf(r);
    std::string clip = r.path + ".ds2fixSwatch";
    if (!Exists(clip))
        gfx::Call(g_root, r.path + ".createEmptyMovieClip", {gfx::Value::String("ds2fixSwatch"), gfx::Value::Number(1000)});
    gfx::Call(g_root, clip + ".clear");
    Rect(clip, 283, -4, 307, 18, 0x999999, 100);  // frame
    Rect(clip, 285, -2, 305, 16, s.swatch(settings::Read(s).text), 100);
}

// ---- controller button icons (the Controller tab, Setting::padButton). Each such row has two clips of its own,
// ds2fixPad0 (the row's button, left of its label) and ds2fixPad1 (the button its value names, at the right end of the
// label line; none for Nothing / Auto-run), made with createEmptyMovieClip. As clips of the row they move, scroll, hide
// and grey out with it; FitPadIcon fits each into its square (modpagelogic::PadIconOf), undoing the row's squashed scale.
// Their picture: the game's own pad icon (loadMovie("img://<package>/<texture>"), accessinputlogic.h padremap::kIcons,
// the way the Key Bindings rows load their skill icons) when its button package is in memory, else a glyph drawn here
// (padremap::GlyphOf). The game has one package per platform with the same texture names (ui_buttons_x360 for a pad on
// PC, _steam with Steam Input, _xbox, _pc) and keeps only the one of the device in use loaded: a texture of a package
// that isn't loaded comes back as the engine's 1 x 1 stand-in (2026-12-07: all fifteen icons "loaded" 1 x 1 from
// ui_buttons_xbox on keyboard, nothing drawn). So each time the page is built, one probe clip per package loads the A
// icon; the first package whose probe is bigger than 1 x 1 within kPadWait s gives the icons, else they are drawn.
constexpr const char* kPadPackages[] = {"ui_buttons_x360", "ui_buttons_steam", "ui_buttons_xbox", "ui_buttons_pc"};
constexpr int kPadPackageCount = static_cast<int>(sizeof(kPadPackages) / sizeof(kPadPackages[0]));
constexpr double kPadWait = 1.0;
constexpr int kPadProbing = -2, kPadDrawn = -1;
int g_padSource = kPadProbing;  // index into kPadPackages, kPadDrawn, or kPadProbing (not known yet)
double g_padProbeAt = 0;        // when the probes started loading (timing::Seconds)
constexpr double kGlyph = 40;   // a drawn glyph's box (its clip's units)

std::string PadClip(const Row& r, int side) { return r.path + ".ds2fixPad" + std::to_string(side); }
std::string PadProbe(int i) { return std::string(kPage) + ".ds2fixPadProbe" + std::to_string(i); }

// The button the row's icon `side` shows now (-1: none).
::padbinds::GearIcons GearIconsNow() {
    return ::padbinds::IconsOf(fixes::padbinds::GearModeNow(), fixes::padbinds::Current(), fixes::padbinds::GearButtons());
}
int PadButtonNow(const Row& r, int side) {
    auto& s = SettingOf(r);
    if (s.padGear) return GearIconsNow().button[side];
    if (side > 1) return -1;
    if (s.padAction >= 0) return side == 0 || s.padAction >= ::padbinds::kActions ? -1 : fixes::padbinds::Current().button[s.padAction];
    if (side == 0) return s.padButton;
    if (s.kind != Kind::Choice) return -1;
    return accessinput::padremap::ShownButton(s.padButton, settings::Read(s).text.c_str());
}

void Circle(const std::string& clip, double cx, double cy, double r, unsigned color, double alpha) {
    constexpr int kSeg = 8;
    constexpr double kPi = 3.14159265358979;
    const double c = r / std::cos(kPi / kSeg);  // control points of the quadratic arcs
    gfx::Call(g_root, clip + ".beginFill", {gfx::Value::Number(color), gfx::Value::Number(alpha)});
    gfx::Call(g_root, clip + ".moveTo", {gfx::Value::Number(cx + r), gfx::Value::Number(cy)});
    for (int i = 1; i <= kSeg; ++i) {
        double a0 = (i - 0.5) * 2 * kPi / kSeg, a1 = i * 2 * kPi / kSeg;
        gfx::Call(g_root, clip + ".curveTo",
                  {gfx::Value::Number(cx + c * std::cos(a0)), gfx::Value::Number(cy + c * std::sin(a0)),
                   gfx::Value::Number(cx + r * std::cos(a1)), gfx::Value::Number(cy + r * std::sin(a1))});
    }
    gfx::Call(g_root, clip + ".endFill");
}

// Centred letters over a drawn glyph (the tooltip's font; the text format set up as MakeTip does).
void GlyphText(const std::string& clip, const char* text, double size, unsigned color) {
    double h = size * 1.5;
    gfx::Call(g_root, clip + ".createTextField",
              {gfx::Value::String("t"), gfx::Value::Number(2), gfx::Value::Number(-10),
               gfx::Value::Number(kGlyph / 2 - h / 2 + size * 0.06), gfx::Value::Number(kGlyph + 20),
               gfx::Value::Number(h)});
    std::string t = clip + ".t", f = std::string(kPage) + ".ds2fixPadFmt";
    gfx::Value fmt;
    bool made = gfx::InvokeResult(g_root, (t + ".getTextFormat").c_str(), nullptr, 0, fmt) && IsObject(fmt) &&
                gfx::SetValue(g_root, f.c_str(), fmt);
    gfx::ReleaseValue(fmt);
    if (!made) return;
    SetStr(f + ".font", "$MenuFontLarge");  // the tooltips' font
    SetNum(f + ".size", size);
    SetNum(f + ".color", color);
    SetStr(f + ".align", "center");
    SetBool(f + ".bold", false);
    SetBool(t + ".embedFonts", true);
    SetBool(t + ".selectable", false);
    if (gfx::GetValue(g_root, f.c_str(), fmt) && IsObject(fmt)) gfx::Invoke(g_root, (t + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    SetStr(t + ".text", text);
}

// Button b drawn into the empty clip (0..kGlyph square; an invisible fill gives every glyph the same bounds).
void DrawGlyph(const std::string& clip, int b) {
    namespace pr = accessinput::padremap;
    pr::Glyph g = pr::GlyphOf(b);
    Rect(clip, 0, 0, kGlyph, kGlyph, 0, 0);
    const double m = kGlyph / 2;
    switch (g.shape) {
        case pr::GlyphShape::Face:
            Circle(clip, m, m, 19, 0x111111, 100);
            Circle(clip, m, m, 17, g.color, 100);
            GlyphText(clip, g.text, 24, 0x111111);
            break;
        case pr::GlyphShape::DPad: {
            const double a = 7, e = 19;  // half the arm's width, the arm's reach
            Rect(clip, m - a - 2, m - e - 2, m + a + 2, m + e + 2, 0x111111, 100);
            Rect(clip, m - e - 2, m - a - 2, m + e + 2, m + a + 2, 0x111111, 100);
            Rect(clip, m - a, m - e, m + a, m + e, 0x777777, 100);
            Rect(clip, m - e, m - a, m + e, m + a, 0x777777, 100);
            const double arms[4][4] = {{m - a, m - e, m + a, m - a}, {m + a, m - a, m + e, m + a},
                                       {m - a, m + a, m + a, m + e}, {m - e, m - a, m - a, m + a}};
            if (g.arm < 0) break;
            auto& r = arms[g.arm & 3];
            Rect(clip, r[0], r[1], r[2], r[3], 0xFFFFFF, 100);
            break;
        }
        case pr::GlyphShape::Cap: {
            size_t n = std::strlen(g.text);
            Rect(clip, 1, 6, kGlyph - 1, kGlyph - 6, 0xBBBBBB, 100);
            Rect(clip, 3, 8, kGlyph - 3, kGlyph - 8, 0x262626, 100);
            GlyphText(clip, g.text, n <= 2 ? 20 : n <= 4 ? 13 : 11, 0xFFFFFF);
            break;
        }
    }
}

// A picture (w x h in the clip's units at scale 100) fitted into its square, centred, its shape kept on screen.
void FitPadIcon(Row& r, int side, double w, double h) {
    const ml::Kind kind = r.slider ? ml::Kind::Slider : ml::Kind::Toggle;
    const double sx = ml::ClipScale(kind), sy = ml::ClipScaleY(kind);
    const auto gear = SettingOf(r).padGear ? GearIconsNow() : ::padbinds::GearIcons{};
    ml::Rect box = gear.n ? ml::PadIconOfGear(gear.button, side, gear.plus) : r.slider ? ml::PadIconOf(side == 1) : ml::PadIconOfToggle(r.padIcon[side]);
    ml::Rect at = ml::FitDrawn(box, g_padSource >= 0 ? ml::PadIconDrawn(r.padIcon[side]) : ml::Rect{0, 0, 1, 1}, w, h);
    std::string clip = PadClip(r, side);
    SetNum(clip + "._xscale", 100 * at.w() / w / sx);
    SetNum(clip + "._yscale", 100 * at.h() / h / sy);
    SetNum(clip + "._x", at.l / sx);
    SetNum(clip + "._y", at.t / sy);
    SetBool(clip + "._visible", true);
    r.padFitted[side] = true;
}

void LoadPadIcon(Row& r, int side, int b) {
    std::string clip = PadClip(r, side);
    if (Exists(clip)) gfx::Call(g_root, clip + ".removeMovieClip");  // a fresh clip: no picture or drawing left over
    gfx::Call(g_root, r.path + ".createEmptyMovieClip",
              {gfx::Value::String(("ds2fixPad" + std::to_string(side)).c_str()), gfx::Value::Number(1001 + side)});
    r.padIcon[side] = b;
    r.padFitted[side] = false;
    SetBool(clip + "._visible", false);  // until it is fitted
    if (b < 0 || g_padSource == kPadProbing || !Exists(clip)) return;
    SetNum(clip + "._alpha", r.disabled ? kPadDimAlpha : 100);
    if (g_padSource == kPadDrawn) {
        DrawGlyph(clip, b);
        FitPadIcon(r, side, kGlyph, kGlyph);
        return;
    }
    std::string url = std::string("img://") + kPadPackages[g_padSource] + "/" + accessinput::padremap::IconName(b);
    gfx::Call(g_root, clip + ".loadMovie", {gfx::Value::String(url.c_str())});
}

// The + between the held button and the D-pad in the gear row.
void DrawGearPlus(Row& r) {
    const auto gear = GearIconsNow();
    const std::string clip = r.path + ".ds2fixPadPlus";
    if (Exists(clip)) gfx::Call(g_root, clip + ".removeMovieClip");
    if (!gear.plus) return;
    gfx::Call(g_root, r.path + ".createEmptyMovieClip", {gfx::Value::String("ds2fixPadPlus"), gfx::Value::Number(1005)});
    const double sx = ml::ClipScale(ml::Kind::Slider), sy = ml::ClipScaleY(ml::Kind::Slider);
    const ml::Rect p = ml::PadPlusOf(gear.button);
    const double x = (p.l + p.r) / 2, y = (p.t + p.b) / 2;
    Rect(clip, p.l / sx, (y - 1) / sy, p.r / sx, (y + 1) / sy, 0xC8C8C8, 100);
    Rect(clip, (x - 1) / sx, p.t / sy, (x + 1) / sx, p.b / sy, 0xC8C8C8, 100);
    SetNum(clip + "._alpha", r.disabled ? kPadDimAlpha : 100);
}

// Row r's icons show its button and the button its value names (after the build and a value change).
void UpdatePadIcons(Row& r) {
    if (r.setting < 0 || (SettingOf(r).padButton < 0 && SettingOf(r).padAction < 0 && !SettingOf(r).padGear)) return;
    bool changed = false;
    for (int side = 0; side < 3; ++side) changed |= PadButtonNow(r, side) != r.padIcon[side];
    if (!changed) return;
    for (int side = 0; side < 3; ++side) {
        int b = PadButtonNow(r, side);
        if (b != r.padIcon[side] || SettingOf(r).padGear) LoadPadIcon(r, side, b);  // the gear row's places depend on how many
    }
    if (SettingOf(r).padGear) DrawGearPlus(r);
}

// At the build: one hidden probe clip per package loads its A icon (PadIconTick reads their sizes).
void StartPadProbe() {
    g_padSource = kPadProbing;
    g_padProbeAt = timing::Seconds();
    for (int i = 0; i < kPadPackageCount; ++i) {
        std::string clip = PadProbe(i);
        gfx::Call(g_root, std::string(kPage) + ".createEmptyMovieClip",
                  {gfx::Value::String(("ds2fixPadProbe" + std::to_string(i)).c_str()), gfx::Value::Number(6100 + i)});
        SetBool(clip + "._visible", false);
        std::string url = std::string("img://") + kPadPackages[i] + "/" +
                          accessinput::padremap::kIcons[accessinput::padremap::A];
        gfx::Call(g_root, clip + ".loadMovie", {gfx::Value::String(url.c_str())});
    }
}

// Every tick while the page is up: settles the probe (then (re)loads every row's icons from the package found or
// draws them) and fits the icons that have loaded.
void PadIconTick() {
    if (g_padSource == kPadProbing) {
        std::string sizes;
        int found = kPadDrawn;
        bool pending = false;
        for (int i = 0; i < kPadPackageCount; ++i) {
            double w = 0, h = 0;
            std::string clip = PadProbe(i);
            Num(clip + "._width", w);
            Num(clip + "._height", h);
            sizes += std::format("{}{} {:.0f} x {:.0f}", i ? ", " : "", kPadPackages[i], w, h);
            if (w > 1 && h > 1) {
                if (found == kPadDrawn && !pending) found = i;
            } else if (w <= 0 || h <= 0) {
                pending = true;  // not loaded yet: an earlier package wins over a later one only once it's known
            }
        }
        bool settled = found >= 0 || !pending || timing::Seconds() - g_padProbeAt >= kPadWait;
        if (!settled) return;
        if (found < 0 && pending) {  // timed out: the first package that did load, if any
            for (int i = 0; i < kPadPackageCount && found < 0; ++i) {
                double w = 0, h = 0;
                if (Num(PadProbe(i) + "._width", w) && Num(PadProbe(i) + "._height", h) && w > 1 && h > 1) found = i;
            }
        }
        g_padSource = found;
        for (int i = 0; i < kPadPackageCount; ++i) gfx::Call(g_root, PadProbe(i) + ".removeMovieClip");
        logger::Info("Mod Settings: controller icons {} (A icon per package: {})",
                     found >= 0 ? std::string("from ") + kPadPackages[found] : std::string("drawn (no pad icon package loaded)"),
                     sizes);
        for (auto& t : g_tabs)
            for (auto& r : t.rows)
                for (int side = 0; side < 3; ++side)
                    if (r.padIcon[side] >= 0) LoadPadIcon(r, side, r.padIcon[side]);
        return;
    }
    if (g_padSource < 0) return;
    for (auto& t : g_tabs)
        for (auto& r : t.rows)
            for (int side = 0; side < 3; ++side) {
                if (r.padIcon[side] < 0 || r.padFitted[side]) continue;
                double w = 0, h = 0;
                std::string clip = PadClip(r, side);
                if (!Num(clip + "._width", w) || !Num(clip + "._height", h) || w <= 1 || h <= 1) continue;
                FitPadIcon(r, side, w, h);
                if (g_test)
                    logger::Info("Mod Settings: controller icon {} ({}) loaded from {}: {:.0f} x {:.0f}",
                                 side, accessinput::padremap::IconName(r.padIcon[side]), kPadPackages[g_padSource], w, h);
            }
}

void DrawScrollBar(Tab& t) {
    std::string bar = t.pane + ".ds2fixScroll";
    if (!t.fit.scrolls) {
        if (t.scrollDrawn >= 0) {  // the tab fits now (HUD layout rows hidden again)
            gfx::Call(g_root, bar + ".clear");
            t.scrollDrawn = -2;
        }
        return;
    }
    if (t.scroll == t.scrollDrawn) return;
    if (t.scrollDrawn == -1)
        gfx::Call(g_root, t.pane + ".createEmptyMovieClip",
                  {gfx::Value::String("ds2fixScroll"), gfx::Value::Number(95)});
    t.scrollDrawn = t.scroll;
    gfx::Call(g_root, bar + ".clear");
    ml::Rect b = ml::Offset(ml::ScrollBar(g_area, t.fit.cols), -ml::kPaneX, -ml::kPaneY);
    ml::Rect th = ml::Offset(ml::Thumb(g_area, t.fit.cols, t.fit.height, t.scroll), -ml::kPaneX, -ml::kPaneY);
    Rect(bar, b.l, b.t, b.r, b.b, 0x000000, 45);
    Rect(bar, th.l, th.t, th.r, th.b, 0xC8C8C8, 85);
}

void Layout(Tab& t) {
    SyncFocusable(t);
    double room = g_area.Room();
    t.scroll = ml::ClampScroll(t.scroll, t.fit.height, room);
    std::vector<int> st = ml::States(t.rows, t.scroll, room);
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        Row& r = t.rows[i];
        int state = st[i];
        if (state != r.shown) {
            SetBool(r.path + "._visible", state != ml::kHidden);
            SetNum(r.path + "._alpha", state == ml::kStandIn ? 0 : 100);
            r.shown = state;
        }
        double x = ml::ClipX(g_area, r) - ml::kPaneX;  // the pane's coordinates
        if (x != r.shownX) {
            SetNum(r.path + "._x", x);
            r.shownX = x;
        }
        double y = ml::ClipY(g_area, r, t.scroll) - ml::kPaneY;
        if (y != r.shownY) {
            SetNum(r.path + "._y", y);
            r.shownY = y;
        }
    }
    DrawScrollBar(t);
}

// Moves the rows so row i is inside the area (with its section heading, if it is the section's first row in the
// column).
void ScrollTo(Tab& t, int i, bool mouse = false) {
    SyncFocusable(t);
    t.scroll = ml::ScrollTo(t.rows, i, t.scroll, g_area.Room(), t.fit.height, mouse);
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
    for (int c = from.col + step; c >= 0 && c < t.fit.cols; c += step) {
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

// ---- tooltip: the setting's short help (settings::Tip) while the mouse rests on its row (modpagelogic::TipFor), the tab's name
// while it rests on a tab icon; with the controller (used last) the help of the row that has the focus; nothing for keyboard
// use (a key press hides it until the mouse moves again). One clip on m_PageMC above the panes: a dark translucent backing and a text field with its own TextFormat in
// the Options movie's font ($MenuFontLarge, embedded: the only font its fields use; a new field's default format names
// a font the movie doesn't have and Scaleform then draws a box per letter). Glyph check at the build: "MMMMMMMM" must
// lay out much wider than "iiiiiiii", else no tooltips (logged). Placed right below the row (above it near the bottom;
// above a tab icon), at its left edge, never over the row's own text (modpagelogic::TipPlace).
constexpr const char* kTip = "_root.m_PageMC.ds2fixTip";
constexpr const char* kTipText = "_root.m_PageMC.ds2fixTip.txt";
constexpr const char* kTipFmt = "_root.m_PageMC.ds2fixTipFmt";
constexpr const char* kTipFont = "$MenuFontLarge";
constexpr double kTipColor = 0xDDDDDD, kTipSize = 15, kTipPad = 6;
constexpr int kIconKey = 100000;  // hover / tooltip key of tab icon k: kIconKey + k (rows: their index)
bool g_tipOk = false;          // the tooltip clip was made and draws letters
double g_tipScale = 1;         // the text size the tooltip field has (Accessibility > Text, [MenuText] Size)
int g_tipRow = -1, g_tipTab = -1;  // what the tooltip shows (a row, or kIconKey + icon; -1: hidden)
int g_hoverRow = -1;           // the row or icon under the mouse (controller: the focused row), and since when
double g_hoverSince = 0;
double g_mouseX = -1e9, g_mouseY = -1e9;
std::atomic<bool> g_tipBlocked{false};  // a key / button was pressed: no tooltip until the mouse moves
ml::Rect g_tipRect;            // where the tooltip is (stage), for the probe

// Tab icons beyond the game's four (BuildSelectors): one of the character menu's category icons over an invisible copy
// of a game icon (the copy keeps the click and the selection). The icon's lit version shows while the tab is selected
// or the mouse is on it.
struct TabIcon {
    int tab = 0;  // 0-based
    std::string normal, lit;  // lit empty: one of the game's icons, which lights up by itself
    int litShown = -1;
};
std::vector<TabIcon> g_icons;
// The two kinds of icons made alike: the game's (grey about 45 of 255 while not selected) brighter, the character menu's (about
// 150) darker, their purple light the blue of the game's.
constexpr double kGameIconBright = 2.2, kCategoryIconDim = 0.6;
constexpr double kCategoryLit[3] = {0.4, 0.72, 1.15};
void Tint(const std::string& clip, double red, double green, double blue);

double TextWidth(const char* text) {
    SetStr(std::string(kTipText) + ".text", text);
    double w = 0;
    Num(std::string(kTipText) + ".textWidth", w);
    return w;
}

void MakeTip() {
    g_tipOk = false;
    g_tipRow = g_tipTab = g_hoverRow = -1;
    gfx::Call(g_root, std::string(kPage) + ".createEmptyMovieClip",
              {gfx::Value::String("ds2fixTip"), gfx::Value::Number(5000)});
    if (!Exists(kTip)) {
        logger::Info("Mod Settings: no tooltips (clip not made)");
        return;
    }
    gfx::Call(g_root, std::string(kTip) + ".createTextField",
              {gfx::Value::String("txt"), gfx::Value::Number(2), gfx::Value::Number(kTipPad),
               gfx::Value::Number(kTipPad), gfx::Value::Number(ml::kTipTextW), gfx::Value::Number(100)});
    gfx::Value fmt;
    bool made = gfx::InvokeResult(g_root, (std::string(kTipText) + ".getTextFormat").c_str(), nullptr, 0, fmt) &&
                IsObject(fmt) && gfx::SetValue(g_root, kTipFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!made) {
        logger::Info("Mod Settings: no tooltips (text field or text format missing)");
        SetBool(std::string(kTip) + "._visible", false);
        return;
    }
    std::string f = kTipFmt, t = kTipText;
    SetStr(f + ".font", kTipFont);
    SetNum(f + ".size", kTipSize);
    g_tipScale = 1;
    SetNum(f + ".color", kTipColor);
    SetStr(f + ".align", "left");
    SetNum(f + ".leading", 1);
    SetBool(f + ".bold", false);
    SetBool(f + ".italic", false);
    SetBool(f + ".underline", false);
    SetBool(t + ".embedFonts", true);
    SetBool(t + ".html", false);
    SetBool(t + ".multiline", true);
    SetBool(t + ".wordWrap", true);
    SetBool(t + ".selectable", false);
    if (gfx::GetValue(g_root, kTipFmt, fmt) && IsObject(fmt)) gfx::Invoke(g_root, (t + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    double wm = TextWidth("MMMMMMMM"), wi = TextWidth("iiiiiiii");
    SetStr(t + ".text", "");
    SetBool(std::string(kTip) + "._visible", false);
    g_tipOk = ml::GlyphsDrawn(wm, wi);
    logger::Info("Mod Settings: tooltips {} (font {}: MMMMMMMM {:.1f}, iiiiiiii {:.1f})",
                 g_tipOk ? "on" : "OFF, the font draws no letters", kTipFont, wm, wi);
}

void HideTip() {
    if (g_tipRow < 0) return;
    g_tipRow = g_tipTab = -1;
    if (g_root) SetBool(std::string(kTip) + "._visible", false);
}

// The row's box (with a slider's pointed ends) and body on the stage, as the layout has them.
ml::Rect RowBox(const Tab& t, const Row& r) {
    return ml::Offset(ml::BoxOf(r.kind, ml::HeadingTextW(r.heading.size())), ml::ClipX(g_area, r),
                      ml::ClipY(g_area, r, t.scroll));
}
ml::Rect RowBody(const Tab& t, const Row& r) {
    return ml::Offset(ml::BodyOf(r.kind, ml::HeadingTextW(r.heading.size())), ml::ClipX(g_area, r),
                      ml::ClipY(g_area, r, t.scroll));
}

// Shows `text` in the tooltip on a row (`over`) or right above a tab icon `anchor` (stage); `key` / `tab`: what it belongs to.
bool ShowTipText(const std::string& text, const ml::Rect& anchor, int key, int tab, bool over) {
    if (text.empty()) return false;
    std::string f = kTipText;
    // Accessibility > Text: the tooltip's size and, with it, its width (the same words per line).
    double k = fixes::menutext::TextScale();
    if (std::fabs(k - g_tipScale) > 0.001) {
        gfx::Value fmt;
        SetNum(std::string(kTipFmt) + ".size", kTipSize * k);
        if (gfx::GetValue(g_root, kTipFmt, fmt) && IsObject(fmt)) gfx::Invoke(g_root, (f + ".setNewTextFormat").c_str(), &fmt, 1);
        gfx::ReleaseValue(fmt);
        SetNum(f + "._width", ml::kTipTextW * k);
        g_tipScale = k;
    }
    SetStr(f + ".text", text);
    double tw = 0, th = 0;
    Num(f + ".textWidth", tw);
    Num(f + ".textHeight", th);
    double w = std::min(ml::kTipTextW * g_tipScale, tw + 6) + 2 * kTipPad, h = th + 6 + 2 * kTipPad;
    SetNum(f + "._height", th + 8);
    g_tipRect = ml::TipPlace(over ? ml::TipRoom(g_area) : g_area.vis, anchor, w, h, over);
    std::string tip = kTip;
    gfx::Call(g_root, tip + ".clear");
    Rect(tip, 0, 0, w, h, 0x000000, 94);  // nearly opaque: rows under it don't show through (session 2026-12-08-4)
    SetNum(tip + "._x", g_tipRect.l);
    SetNum(tip + "._y", g_tipRect.t);
    SetBool(tip + "._visible", true);
    g_tipRow = key;
    g_tipTab = tab;
    return true;
}

// Shows row i's tooltip (also the probe's way of "hovering" a row). False if there is none to show.
bool ShowTip(int tab, int i) {
    if (!g_tipOk || tab < 0 || i < 0) return false;
    Tab& t = g_tabs[tab];
    Row& r = t.rows[i];
    if (r.setting < 0 || r.shown != ml::kShown) return false;
    std::string text = settings::Tip(SettingOf(r));
    // A feature this game version lacks says so instead of its usual hint (e.g. "Load a game to open the catalog").
    const char* hint = buildcheck::RowUnavailable(SettingOf(r).section, SettingOf(r).key) ? buildcheck::kRowHint
                                                                                        : SettingOf(r).disabledHint;
    if (r.disabled && hint) text += std::string("\n") + hint + ".";
    return ShowTipText(text, RowBody(t, r), i, tab, true);
}

// Tab icon k's tooltip: the tab's name (`tab`: the tab shown now).
bool ShowIconTip(int k, int tab) {
    if (!g_tipOk || k < 0 || k >= static_cast<int>(g_tabs.size())) return false;
    return ShowTipText(g_tabs[k].name, ml::IconRect(g_area, k), kIconKey + k, tab, false);
}

// Category icons: the lit one while the tab is selected or under the mouse (applied only when that changes).
void UpdateIcons(int current, int overIcon) {
    for (auto& ic : g_icons) {
        int lit = ic.tab == current || ic.tab == overIcon ? 1 : 0;
        if (lit == ic.litShown) continue;
        ic.litShown = lit;
        if (ic.lit.empty()) {  // the game's, nearly black while not selected: as bright as the others
            const double m = lit ? 1 : kGameIconBright;
            Tint(ic.normal, m, m, m);
            continue;
        }
        SetBool(ic.lit + "._visible", lit != 0);
        SetBool(ic.normal + "._visible", lit == 0);
    }
}

// Every tick while the page is up: the row or tab icon under the mouse, or with the controller the focused row, and the
// tooltip after it rested there.
void TipTick() {
    if (!g_root) return;
    double mx = 0, my = 0;
    if (!Num("_root._xmouse", mx) || !Num("_root._ymouse", my)) return;
    bool moved = std::fabs(mx - g_mouseX) > 1 || std::fabs(my - g_mouseY) > 1;
    g_mouseX = mx, g_mouseY = my;
    if (moved) g_tipBlocked = false;
    int k = CurrentTab();
    int overIcon = -1;
    for (int i = 0; i < static_cast<int>(g_tabs.size()) && overIcon < 0; ++i) {
        ml::Rect b = ml::IconRect(g_area, i);
        if (mx >= b.l && mx <= b.r && my >= b.t && my <= b.b) overIcon = i;
    }
    UpdateIcons(k, overIcon);
    if (!g_tipOk) return;
    const bool pad = input::PadUsedLast();
    int over = -1;
    if (!pad && !g_tipBlocked && g_captureTab < 0) {
        if (overIcon >= 0) {
            over = kIconKey + overIcon;
        } else if (k >= 0) {
            Tab& t = g_tabs[k];
            for (int i = 0; i < static_cast<int>(t.rows.size()) && over < 0; ++i) {
                const Row& r = t.rows[i];
                if (r.setting < 0 || r.shown != ml::kShown) continue;
                ml::Rect b = RowBox(t, r);
                if (mx >= b.l && mx <= b.r && my >= b.t && my <= b.b) over = i;
            }
        }
    }
    const ml::TipDue due = ml::TipFor(pad, g_captureTab >= 0, k >= 0 ? g_focusRow : -1, over, g_tipBlocked);
    over = due.key;
    double now = timing::Seconds();
    if (over != g_hoverRow) {
        g_hoverRow = over;
        g_hoverSince = now;
    }
    if (over < 0 || (g_tipRow >= 0 && (g_tipRow != over || g_tipTab != k))) HideTip();
    if (over >= 0 && g_tipRow < 0 && now - g_hoverSince >= due.delay) {
        if (over >= kIconKey) {
            ShowIconTip(over - kIconKey, k);
        } else if (ShowTip(k, over) && pad && testinput::Active()) {  // the regression suite counts these
            logger::Info("Mod Settings: controller tooltip of '{}' ({}, row {})", SettingOf(g_tabs[k].rows[over]).label,
                         ml::Str(g_tipRect), ml::Str(RowBody(g_tabs[k], g_tabs[k].rows[over])));
        }
    }
}

// ---- mouse wheel and scroll indicator: on a tab that scrolls, the wheel moves the rows a slot per notch (the focus
// stays; fixes/menuscroll sends no arrow presses for it then, see OwnsWheel), and a press on the indicator drags it.
// On a tab that fits, the wheel stays menuscroll's (Up / Down presses: the focus moves).
// (Reported in play 2026-12-03: the wheel did nothing on Cheats; its arrow presses only moved the focus, and the rows moved
// only once the focus left the area.)
long g_wheelSeen = 0;  // input::WheelTotal() taken so far (game thread)
bool g_barDrag = false, g_buttonWas = false;

Tab* ScrollingTab() {
    int k = CurrentTab();
    if (k < 0 || g_captureTab >= 0 || !g_tabs[k].fit.scrolls) return nullptr;
    return &g_tabs[k];
}

void ScrollTab(Tab& t, double scroll) {
    if (scroll == t.scroll) return;
    t.scroll = scroll;
    HideTip();
    Layout(t);
}

void WheelTick() {
    long w = input::WheelTotal();
    long d = w - g_wheelSeen;
    int notches = static_cast<int>(d / 120);
    if (notches == 0) return;
    g_wheelSeen = w - d % 120;
    if (Tab* t = ScrollingTab()) ScrollTab(*t, ml::WheelScroll(t->scroll, notches, t->fit.height, g_area.Room()));
}

void BarTick() {
    int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;  // the primary button
    bool down = input::KeyDown(button);
    bool pressed = down && !g_buttonWas;
    g_buttonWas = down;
    Tab* t = ScrollingTab();
    if (!down || !t) {
        g_barDrag = false;
        return;
    }
    ml::Rect bar = ml::ScrollBar(g_area, t->fit.cols);
    if (pressed && g_mouseX >= bar.l - 8 && g_mouseX <= bar.r + 8 && g_mouseY >= bar.t && g_mouseY <= bar.b)
        g_barDrag = true;
    if (g_barDrag) ScrollTab(*t, ml::ScrollAtPointer(g_area, t->fit.cols, t->fit.height, g_mouseY));
}

// Menu narration (fixes/narration.cpp): the focused row, with the tab's name when the tab changed. Each row once per
// focus (the movie reports the same focus more than once).
int g_spokenTab = -1, g_spokenRow = -1;

void NarrateFocus(int k) {
    if (!fixes::narration::Enabled() || k < 0 || g_focusRow < 0) return;
    if (k == g_spokenTab && g_focusRow == g_spokenRow) return;
    const Row& r = g_tabs[k].rows[g_focusRow];
    const auto& s = SettingOf(r);
    bool button = s.kind == Kind::Action;
    std::string text = narrationlogic::RowSpeech(s.label, button ? "" : settings::Format(s, settings::Read(s)), button);
    if (r.disabled) text += ", unavailable";
    if (k != g_spokenTab) text = g_tabs[k].name + " tab. " + text;
    g_spokenTab = k;
    g_spokenRow = g_focusRow;
    fixes::narration::Say(text);
}

// After a focus change: scroll the current tab to the focused row, work out where the keys go.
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
            ScrollTo(t, i, input::KeyDown(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON));
            break;
        }
    }
    Layout(t);
    UpdateNav();
    NarrateFocus(k);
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
    if (!(k.Flags & RI_KEY_BREAK) && g_shown) g_tipBlocked = true;  // keyboard use: no tooltip until the mouse moves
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
    if (held && g_shown) g_tipBlocked = true;  // pad use: no tooltip until the mouse moves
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
// The tab strip (sprite 50: the unnamed clip at timeline depth 1 of m_PageMC, two copies of one ragged dark box; the
// wider upper one, depth 3 in it, sat behind the pane title that is hidden now and left an empty band): the upper box
// hidden, the rest moved up kStripRaise with the icons (BuildSelectors) and the pad's arrow buttons, so the list starts
// higher (9 slots, modpagelogic::Measure). Left as it is if the clips aren't found (8 slots, logged).
bool g_stripRaised = false;
std::string g_stripBox;  // the strip's (lower) box clip, once found
double IconY() { return ml::kSelY - (g_stripRaised ? ml::kStripRaise : 0); }

void RaiseTabStrip() {
    g_stripRaised = false;
    g_stripBox.clear();
    std::string strip = InstanceAt(kPage, 1);
    std::string upper = strip.empty() ? std::string() : InstanceAt(strip, 3);
    std::string lower = strip.empty() ? std::string() : InstanceAt(strip, 1);
    if (upper.empty() || lower.empty()) {
        logger::Info("Mod Settings: tab strip NOT raised (its boxes were not found: '{}' '{}' '{}'), the list keeps the "
                     "game's top", strip, upper, lower);
        return;
    }
    SetBool(upper + "._visible", false);
    SetNum(strip + "._y", ml::kStripY - ml::kStripRaise);
    for (const char* b : {"m_LeftCategoryButton", "m_RightCategoryButton"})
        SetNum(std::string(kPage) + "." + b + "._y", ml::kCategoryButtonY - ml::kStripRaise);
    g_stripRaised = true;
    g_stripBox = lower;
    logger::Info("Mod Settings: tab strip raised {:.0f} px without its upper box ({}), icons at y {:.0f}",
                 ml::kStripRaise, upper, IconY());
}

// A clip's bounds on the stage (getBounds(_root)).
bool StageBounds(const std::string& clip, double& l, double& r) {
    gfx::Value root, b;
    std::string tmp = std::string(kPage) + ".ds2fixBounds";
    bool ok = gfx::GetValue(g_root, "_root", root) &&
              gfx::InvokeResult(g_root, (clip + ".getBounds").c_str(), &root, 1, b) && IsObject(b) &&
              gfx::SetValue(g_root, tmp.c_str(), b);
    gfx::ReleaseValue(b);
    gfx::ReleaseValue(root);
    return ok && Num(tmp + ".xMin", l) && Num(tmp + ".xMax", r) && r > l;
}

// The strip's box is drawn for the game's four tabs. It is placed and stretched so that its dark part holds all icons and,
// with controller prompts, both arrow buttons (modpagelogic::StripSpan).
void WidenTabStrip(int tabs) {
    if (g_stripBox.empty() || tabs < 1) return;
    double l = 0, r = 0, lk = 0, rk = 0, to = 0;
    if (!StageBounds(g_stripBox, l, r)) {
        logger::Info("Mod Settings: tab strip NOT widened (its box's bounds unknown)");
        return;
    }
    const bool pad = input::GamePromptsPad() && StageBounds(std::string(kPage) + ".m_LeftCategoryButton", lk, to) &&
                     StageBounds(std::string(kPage) + ".m_RightCategoryButton", rk, to);
    const ml::Span want = ml::StripPlace(ml::StripSpan(tabs, lk, rk, pad));
    double sx = 100, x = 0, ss = 100;
    Num(g_stripBox + "._xscale", sx);
    Num(g_stripBox + "._x", x);
    Num(InstanceAt(kPage, 1) + "._xscale", ss);
    SetNum(g_stripBox + "._xscale", sx * (want.r - want.l) / (r - l));
    double nl = l, nr = r;
    if (StageBounds(g_stripBox, nl, nr)) SetNum(g_stripBox + "._x", x + (want.l - nl) * 100 / (ss > 1 ? ss : 100));  // the strip's units
    StageBounds(g_stripBox, nl, nr);
    logger::Info("Mod Settings: tab strip box {:.0f}..{:.0f} -> {:.0f}..{:.0f}, last icon ends {:.0f}, arrow buttons {}", l, r, nl, nr,
                 ml::IconRight(tabs - 1), pad ? std::format("at {:.0f} and {:.0f}", lk, rk) : std::string("not shown"));
}

// Multiplies a clip's colours (the object transform.colorTransform hands out is a copy: changed, then given back).
void Tint(const std::string& clip, double red, double green, double blue) {
    const std::string tmp = std::string(kPage) + ".ds2fixTint";
    gfx::Value ct;
    if (gfx::GetValue(g_root, "_root.transform.colorTransform", ct) && IsObject(ct) && gfx::SetValue(g_root, tmp.c_str(), ct)) {
        SetNum(tmp + ".redMultiplier", red);
        SetNum(tmp + ".greenMultiplier", green);
        SetNum(tmp + ".blueMultiplier", blue);
        gfx::SetValue(g_root, (clip + ".transform.colorTransform").c_str(), ct);
    }
    gfx::ReleaseValue(ct);
}

// Shows the character menu's category icon `label` (CategoryIconMC / CategoryIconMC2: normal and lit, from
// SH_CLIK_Library, which the Options movie imports; frames character, inventory, quest, skills, movelist, stats) at tab
// icon k (0-based) on m_PageMC. False (nothing left behind) if the movie can't attach them or they draw nothing.
bool AttachCategoryIcon(int k, const char* label, TabIcon& out, std::string& why) {
    std::string page = kPage;
    std::string names[2] = {"ds2fixTabIcon" + std::to_string(k + 1), "ds2fixTabIconLit" + std::to_string(k + 1)};
    static const char* kSymbols[2] = {"CategoryIconMC", "CategoryIconMC2"};
    bool ok = true;
    double width[2] = {};
    for (int i = 0; i < 2; ++i) {
        gfx::Call(g_root, page + ".attachMovie",
                  {gfx::Value::String(kSymbols[i]), gfx::Value::String(names[i].c_str()),
                   gfx::Value::Number(450 + 2 * k + i)});
        std::string clip = page + "." + names[i];
        if (!Exists(clip)) {
            why = std::string(kSymbols[i]) + " could not be attached";
            ok = false;
            break;
        }
        gfx::Call(g_root, clip + ".gotoAndStop", {gfx::Value::String(label)});
        SetNum(clip + "._x", ml::kSelX + ml::kSelStep * k);
        SetNum(clip + "._y", IconY());
        SetBool(clip + "._visible", i == 0);
        Num(clip + "._width", width[i]);
        if (width[i] < 8) {
            why = std::format("{} '{}' draws nothing (width {:.0f})", kSymbols[i], label, width[i]);
            ok = false;
            break;
        }
    }
    if (!ok) {
        for (auto& n : names)
            if (Exists(page + "." + n)) gfx::Call(g_root, page + "." + n + ".removeMovieClip");
        return false;
    }
    out.tab = k;
    out.normal = page + "." + names[0];
    out.lit = page + "." + names[1];
    out.litShown = 0;
    Tint(out.normal, kCategoryIconDim, kCategoryIconDim, kCategoryIconDim);
    Tint(out.lit, kCategoryLit[0], kCategoryLit[1], kCategoryLit[2]);
    logger::Info("Mod Settings: tab icon {} is the character menu's '{}' icon ({:.0f} / {:.0f} px wide)", k + 1, label,
                 width[0], width[1]);
    return true;
}

// Arranges the tab icons for the tabs (see the top of the file). False if the movie's icons aren't there. Every tab
// has its own icon (review in game 2026-12-03: Cheats had a second controller): the game's four for the first four, the
// character menu's category icons for more (over an invisible copy of a game icon, which does the click and the
// selection); a copy of the controller only if the category icon can't be shown (logged).
bool BuildSelectors(const std::vector<const char*>& groups) {
    struct Icon {
        const char* tab;
        int game;               // the game's icon: 1 Game (controller), 2 UI, 3 Audio (speaker), 4 Video (monitor)
        const char* category;   // else: a category icon's frame label (AttachCategoryIcon)
    };
    static const Icon kIcons[] = {{"Graphics", 4, nullptr},
                                  {"Camera", 2, nullptr},
                                  {"Controller", 1, nullptr},
                                  {"Interface", 0, "quest"},
                                  {"General", 3, nullptr},
                                  {"Accessibility", 0, "stats"},
                                  {"Cheats", 0, "character"}};
    static const char* kNames[] = {"", "controller", "UI", "speaker", "monitor"};
    g_icons.clear();
    std::string cur[5];
    bool used[5] = {};
    for (int i = 1; i <= 4; ++i) {
        cur[i] = "ds2fixSel" + std::to_string(i);
        if (!Rename(std::string(kPage) + ".m_OptionPaneSelector" + std::to_string(i), cur[i])) return false;
    }
    std::string icons;
    for (int k = 1; k <= static_cast<int>(groups.size()); ++k) {
        const Icon* want = nullptr;
        for (auto& ic : kIcons)
            if (std::strcmp(ic.tab, groups[k - 1]) == 0) want = &ic;
        int game = want && want->game ? want->game : 1;
        std::string target = "m_OptionPaneSelector" + std::to_string(k);
        std::string what;
        if (want && want->game && !used[game]) {
            Rename(std::string(kPage) + "." + cur[game], target);
            cur[game] = target;
            used[game] = true;
            what = kNames[game];
            g_icons.push_back({k - 1, std::string(kPage) + "." + target, "", -1});
        } else {
            gfx::Call(g_root, std::string(kPage) + "." + cur[game] + ".duplicateMovieClip",
                      {gfx::Value::String(target.c_str()), gfx::Value::Number(400 + k)});
            TabIcon ic;
            std::string why = "no icon of its own";
            if (want && want->category && AttachCategoryIcon(k - 1, want->category, ic, why)) {
                SetNum(std::string(kPage) + "." + target + "._alpha", 0);  // clickable, the category icon shows
                g_icons.push_back(ic);
                what = std::string("character menu '") + want->category + "'";
            } else {
                what = std::string(kNames[game]) + " (copy)";
                logger::Info("Mod Settings: tab icon for '{}' NOT distinct ({}): a copy of the {} icon", groups[k - 1],
                             why, kNames[game]);
            }
        }
        icons += std::string(icons.empty() ? "" : ", ") + groups[k - 1] + " " + what;
        SetNum(std::string(kPage) + "." + target + "._x", ml::kSelX + ml::kSelStep * (k - 1));
        SetNum(std::string(kPage) + "." + target + "._y", IconY());
        SetBool(std::string(kPage) + "." + target + "._visible", true);
    }
    for (int i = 1; i <= 4; ++i)
        if (!used[i]) SetBool(std::string(kPage) + "." + cur[i] + "._visible", false);
    double lk = 112;
    Num(std::string(kPage) + ".m_LeftCategoryButton._x", lk);
    SetNum(std::string(kPage) + ".m_RightCategoryButton._x", ml::RightKeyX(lk, static_cast<int>(groups.size())));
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
    for (auto& s : all) {
        if (settings::TabOf(s.group) != name || !s.page) continue;  // page: see Setting::page
        auto sec = settings::SectionOf(s.group);
        if (std::find(sections.begin(), sections.end(), sec) == sections.end()) sections.push_back(sec);
    }
    std::vector<int> order;
    for (auto sec : sections)
        for (int i = 0; i < static_cast<int>(all.size()); ++i)
            if (settings::TabOf(all[i].group) == name && settings::SectionOf(all[i].group) == sec && all[i].page)
                order.push_back(i);
    // The tab title: a copy of the pane's Header (the Header itself is re-created with the pane copy and its
    // on(construct) "textID = $UI.Options.Game.Header" runs after DS2Fix set its text: it kept "Game Options").
    // The same on(construct) sets "visible = true" on it, so hiding it once didn't last (session 6: the copy was drawn
    // over "Game Options"): it is also made transparent and moved off the screen, which on(construct) doesn't touch,
    // and that is applied again for the first seconds and at every focus change (HideOldTitle).
    // The section headings are copies too: of the tab title copy, not of the hidden Header (duplicateMovieClip copies
    // the clip's position and alpha, so copies of the hidden one were off screen: session 7, headings missing). The
    // tab title itself is hidden once the headings are made (no title above the tab icons, see HideOldTitle).
    std::string headingSource = title;
    std::string tabTitle;
    if (!title.empty()) {
        tabTitle = t.pane + ".ds2fixTitle";
        gfx::Call(g_root, title + ".duplicateMovieClip", {gfx::Value::String("ds2fixTitle"), gfx::Value::Number(99)});
        if (Exists(tabTitle)) {
            SetLabel(tabTitle, name);
            headingSource = tabTitle;
            t.oldTitle = title;
            HideOldTitle(t);
        } else {
            tabTitle.clear();
            SetLabel(title, "");
        }
    }
    // The pane's m_DifficultyText (the Game pane's difficulty text) is renamed and hidden: the rest of OnPageStart
    // moves and fills m_OptionPane1.m_DifficultyText by name. (It held the "* after a restart" legend; the tooltip
    // says that for each setting now.)
    if (Rename(t.pane + ".m_DifficultyText", "ds2fixLegend")) SetBool(t.pane + ".ds2fixLegend._visible", false);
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
                    h.kind = ml::Kind::Heading;
                    h.heading = std::string(section);
                    SetLabel(h.path, h.heading);
                    SetNum(h.path + "._alpha", 100);
                    t.rows.push_back(h);
                }
            }
        }
        Row r;
        r.setting = i;
        r.slider = (s.kind == Kind::Float || s.kind == Kind::Int || s.kind == Kind::Choice) && s.padAction < 0;
        std::string clip = "ds2fixRow" + std::to_string(n);
        r.path = t.pane + "." + clip;
        gfx::Call(g_root, t.pane + (r.slider ? ".m_AimSensitivity" : ".m_Rumble") + ".duplicateMovieClip",
                  {gfx::Value::String(clip.c_str()), gfx::Value::Number(100 + n)});
        ++n;
        if (!Exists(r.path)) {
            logger::Info("Mod Settings: row for '{}' could not be made", s.label);
            continue;
        }
        r.kind = r.slider ? ml::Kind::Slider : ml::Kind::Toggle;
        // The grid's column width (modpagelogic): checkbox rows stretched, slider rows shrunk to fit their ends.
        SetNum(r.path + "._xscale", ml::ClipScale(r.kind) * 100);
        SetNum(r.path + "._yscale", ml::ClipScaleY(r.kind) * 100);
        SetupRow(r, rootObj);
        DrawSwatch(r);
        UpdatePadIcons(r);
        r.hidden = HiddenNow(r);
        t.rows.push_back(r);
    }
    t.tabTitle = tabTitle;
    HideOldTitle(t);
    Arrange(t);
    std::string def;
    for (auto& r : t.rows)
        if (Focusable(r)) {
            def = r.path.substr(r.path.rfind('.') + 1);
            break;
        }
    if (!def.empty()) SetStr("_root.defaultSelections.m_OptionPane" + std::to_string(k), def);
    Layout(t);
    int sliders = 0, checks = 0;
    for (auto& r : t.rows)
        if (r.setting >= 0) ++(r.slider ? sliders : checks);
    logger::Info("Mod Settings: tab {} '{}': {} rows ({} checkbox / button rows, {} sliders), {} column(s) ({}), "
                 "{} of {} slots, {} section(s) going on in the next column{}",
                 k, name, checks + sliders, checks, sliders, t.fit.cols, t.fit.how, t.fit.slots, g_area.Slots(),
                 t.fit.splits, t.fit.scrolls ? ", scrolls" : "");
    g_tabs.push_back(std::move(t));
}

// The page's geometry from the visible part of the stage (movie units): columns and list area. The pane's own
// position is the SWF's (see the top of the file; a fresh copy reads _x / _y as 0, confirmed in game).
void Measure() {
    double vx = 0, vy = 0, vw = 0, vh = 0;
    bool vr = Num("Stage.visibleRect.x", vx) && Num("Stage.visibleRect.y", vy) && Num("Stage.visibleRect.width", vw) &&
              Num("Stage.visibleRect.height", vh) && vw > 0 && vh > 0;
    g_area = ml::Measure(ml::VisibleStage(vr, vx, vy, vw, vh), g_stripRaised);
    logger::Info("Mod Settings: visible stage {}, {} column(s) {:.0f} px apart from x {:.0f}, list y {:.0f}..{:.0f} "
                 "({} slots of {:.2f} px)",
                 vr ? std::format("x {:.0f}..{:.0f} y {:.0f}..{:.0f}", vx, vx + vw, vy, vy + vh)
                    : std::string("unknown (taken as the whole 1280 x 720 stage)"),
                 g_area.cols, g_area.pitch, g_area.x0, g_area.top, g_area.bottom, g_area.Slots(), ml::kSlot);
}

// The title: "Mod Settings: <the open tab>" (TitleTick, when the tab changes), in the game's own title field, so it looks
// like every other title. The band behind it (a clip at depth 1 of the header, mc_menuHeader1BG) is too short for that:
// it moves right by modpagelogic::BandShift, and a copy under it, cut off before its scratches, fills its old place.
std::string g_titleText;  // the title's text field ("": not found)
int g_titledTab = -1;

void WidenTitleBand(const std::string& header, const std::string& text) {
    double hx = 0, x = 0, w = 0, longest = 0;
    Num(header + "._x", hx);
    Num(text + "._x", x);
    for (const auto& t : g_tabs) {
        SetStr(text + ".text", ml::TitleOf(kTitle, t.name));
        if (Num(text + ".textWidth", w)) longest = std::max(longest, w);
    }
    const double right = hx + x + 2 + longest, by = ml::BandShift(right);  // 2: a text field's gutter
    const std::string band = InstanceAt(header, 1);
    double bandX = 0;
    if (longest <= 0 || by <= 0 || band.empty() || !Num(band + "._x", bandX)) {
        logger::Info("Mod Settings: title band NOT widened (longest title {:.0f}, band '{}')", longest, band);
        return;
    }
    const std::string copy = header + ".ds2fixBand", mask = header + ".ds2fixBandMask";
    gfx::Call(g_root, band + ".duplicateMovieClip", {gfx::Value::String("ds2fixBand"), gfx::Value::Number(-16384)});
    gfx::Call(g_root, header + ".createEmptyMovieClip", {gfx::Value::String("ds2fixBandMask"), gfx::Value::Number(10)});
    gfx::Value m;
    if (!Exists(copy) || !Exists(mask) || !gfx::GetValue(g_root, mask.c_str(), m) || !IsObject(m)) {
        gfx::ReleaseValue(m);
        logger::Info("Mod Settings: title band NOT widened (its copy was not made)");
        return;
    }
    auto draw = [&](const char* fn, double px, double py) {
        gfx::Call(g_root, mask + fn, {gfx::Value::Number(px - hx), gfx::Value::Number(py)});
    };
    gfx::Call(g_root, mask + ".beginFill", {gfx::Value::Number(0), gfx::Value::Number(100)});
    draw(".moveTo", -200, -200);
    draw(".lineTo", ml::kBandClear, -200);
    draw(".lineTo", ml::kBandClear, 300);
    draw(".lineTo", -200, 300);
    gfx::Call(g_root, mask + ".endFill");
    gfx::Invoke(g_root, (copy + ".setMask").c_str(), &m, 1);
    gfx::ReleaseValue(m);
    SetNum(copy + "._x", bandX);
    SetNum(band + "._x", bandX + by);
    logger::Info("Mod Settings: title band {:.0f} px longer (the longest title ends at x {:.0f})", by, right);
}

// The tab's name in the title, characters from .. to, in the chosen tab icon's blue. Returns the colour the field has there
// afterwards (-1: not read).
double ColourTabName(size_t from, size_t to) {
    const char* kFmt = "_root.ds2fixTitleFmt";
    gfx::Value fmt;
    gfx::Value args[3] = {gfx::Value::Number(static_cast<double>(from)), gfx::Value::Number(static_cast<double>(to)),
                          gfx::Value{}};
    if (gfx::InvokeResult(g_root, (g_titleText + ".getTextFormat").c_str(), args, 2, fmt) && IsObject(fmt) &&
        gfx::SetValue(g_root, kFmt, fmt)) {
        SetNum(std::string(kFmt) + ".color", ml::kTabNameRgb);
        if (gfx::GetValue(g_root, kFmt, args[2])) gfx::Invoke(g_root, (g_titleText + ".setTextFormat").c_str(), args, 3);
        gfx::ReleaseValue(args[2]);
    }
    gfx::ReleaseValue(fmt);
    double rgb = -1;
    gfx::Value now;
    if (gfx::InvokeResult(g_root, (g_titleText + ".getTextFormat").c_str(), args, 2, now) && IsObject(now) &&
        gfx::SetValue(g_root, kFmt, now))
        Num(std::string(kFmt) + ".color", rgb);
    gfx::ReleaseValue(now);
    return rgb;
}

void TitleTick() {
    const int k = CurrentTab();
    if (g_titleText.empty() || k < 0 || k == g_titledTab) return;
    g_titledTab = k;
    const std::string want = ml::TitleOf(kTitle, g_tabs[k].name);
    std::string shown;
    SetStr(g_titleText + ".text", want);
    gfx::GetString(g_root, (g_titleText + ".text").c_str(), shown);
    const size_t from = ml::TabNameStart(kTitle, g_tabs[k].name);
    const double rgb = from < want.size() ? ColourTabName(from, want.size()) : -1;
    logger::Info("Mod Settings: title '{}'{}, tab name colour {:#x}{}", shown, shown == want ? "" : " NOT as wanted",
                 static_cast<int>(rgb), rgb == ml::kTabNameRgb ? "" : " NOT as wanted");
}

// The screen's header text ("Options": a text field inside the unnamed clip at depth 5 of m_PageMC).
void SetHeader() {
    std::string header = InstanceAt(kPage, 5);
    std::string text = header.empty() ? "" : InstanceAt(header, 2);
    std::string old;
    g_titleText.clear();
    g_titledTab = -1;
    if (!text.empty() && gfx::GetString(g_root, (text + ".text").c_str(), old)) {
        SetStr(text + ".text", kTitle);
        logger::Info("Mod Settings: header '{}' -> '{}'", old, kTitle);
        WidenTitleBand(header, text);
        SetStr(text + ".text", ml::TitleOf(kTitle, g_tabs.empty() ? "" : g_tabs[0].name));
        g_titleText = text;
    } else {
        logger::Info("Mod Settings: header text not found, left as is");
    }
}

// The DS2Fix version in the top right corner of the screen (modpagelogic::VersionPlace), in the tooltip's font
// ($MenuFontLarge, embedded). The bold is the text drawn twice, kVersionBold apart (an embedded font without a bold
// weight would draw nothing with .bold), over a dark copy that keeps it readable on the light parts of the background. Read back from the
// field and logged (the game test checks it).
constexpr const char* kVersionClip = "_root.m_PageMC.ds2fixVersion";
void MakeVersion() {
    gfx::Call(g_root, std::string(kPage) + ".createEmptyMovieClip",
              {gfx::Value::String("ds2fixVersion"), gfx::Value::Number(4990)});
    if (!Exists(kVersionClip)) {
        logger::Info("Mod Settings: no version line (clip not made)");
        return;
    }
    const std::string f = std::string(kPage) + ".ds2fixVersionFmt", want = "DS2Fix " + diag::DisplayVersion();
    double w = 0, h = 0;
    auto line = [&](const char* name, int depth, double off, double color) {
        std::string t = std::string(kVersionClip) + "." + name;
        gfx::Call(g_root, std::string(kVersionClip) + ".createTextField",
                  {gfx::Value::String(name), gfx::Value::Number(depth), gfx::Value::Number(off),
                   gfx::Value::Number(color == ml::kVersionShadow ? off : 0), gfx::Value::Number(500), gfx::Value::Number(40)});
        gfx::Value fmt;
        bool made = gfx::InvokeResult(g_root, (t + ".getTextFormat").c_str(), nullptr, 0, fmt) && IsObject(fmt) &&
                    gfx::SetValue(g_root, f.c_str(), fmt);
        gfx::ReleaseValue(fmt);
        if (!made) return false;
        SetStr(f + ".font", kTipFont);
        SetNum(f + ".size", ml::kVersionSize);
        SetNum(f + ".color", color);
        SetStr(f + ".align", "left");
        SetBool(f + ".bold", false);
        SetBool(f + ".italic", false);
        SetBool(t + ".embedFonts", true);
        SetBool(t + ".html", false);
        SetBool(t + ".multiline", false);
        SetBool(t + ".wordWrap", false);
        SetBool(t + ".selectable", false);
        if (gfx::GetValue(g_root, f.c_str(), fmt) && IsObject(fmt))
            gfx::Invoke(g_root, (t + ".setNewTextFormat").c_str(), &fmt, 1);
        gfx::ReleaseValue(fmt);
        SetStr(t + ".text", want);
        std::string shown;
        double tw = 0, th = 0;
        gfx::GetString(g_root, (t + ".text").c_str(), shown);
        Num(t + ".textWidth", tw);
        Num(t + ".textHeight", th);
        if (shown != want || tw <= 0 || th <= 0) return false;
        w = std::max(w, off + tw + 4);  // the field's 2 px gutter on each side
        h = std::max(h, off + th + 4);
        SetNum(t + "._width", tw + 6);
        SetNum(t + "._height", th + 4);
        return true;
    };
    if (!line("shadow", 1, ml::kVersionShadowOff, ml::kVersionShadow) || !line("txt", 2, 0, ml::kVersionColor) ||
        !line("bold", 3, ml::kVersionBold, ml::kVersionColor)) {
        logger::Info("Mod Settings: version line NOT shown (text field, format or text missing)");
        SetBool(std::string(kVersionClip) + "._visible", false);
        return;
    }
    ml::Rect r = ml::VersionPlace(g_area.vis, w, h);
    SetNum(std::string(kVersionClip) + "._x", r.l);
    SetNum(std::string(kVersionClip) + "._y", r.t);
    logger::Info("Mod Settings: version line '{}' at {}, top right", want, ml::Str(r));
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
    RaiseTabStrip();
    bool icons = BuildSelectors(groups);
    WidenTabStrip(static_cast<int>(groups.size()));
    StartPadProbe();
    Measure();
    gfx::Value rootObj;
    gfx::GetValue(g_root, "_root", rootObj);
    for (int k = 1; k <= count && k <= panes; ++k) BuildTab(k, groups[k - 1], rootObj);
    gfx::ReleaseValue(rootObj);
    SetHeader();
    MakeTip();
    MakeVersion();
    g_wheelSeen = input::WheelTotal();
    g_barDrag = false;
    int rows = 0, onPage = 0;
    for (auto& t : g_tabs) {
        rows += static_cast<int>(t.rows.size());
        for (auto& r : t.rows) onPage += r.setting >= 0;
    }
    int pageSettings = 0;
    for (auto& s : settings::All()) pageSettings += s.page;
    logger::Info("Mod Settings: {} of {} settings on the page{}", onPage, pageSettings,
                 onPage < pageSettings ? " (SOME MISSING, see the lines above)" : "");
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
                DrawSwatch(r);
                UpdatePadIcons(r);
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
    // Narration: the new value; the Voice / Rate / Volume rows speak it with a sample even while narration is off.
    bool sample = std::wcscmp(s.section, L"Narration") == 0 && std::wcscmp(s.key, L"Enabled") != 0;
    std::string said = settings::Format(s, v);
    if (sample) said += ". This is how the menus are read out.";
    fixes::narration::Say(said, sample);
}

void RefreshDisabled() {
    for (auto& t : g_tabs) {
        bool changed = false, flow = false;
        for (auto& r : t.rows) {
            if (r.setting < 0) continue;  // headings: hidden with their section (modpagelogic)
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

// ---- Controller action rows (Setting::padAction, the Controller tab): choose the row, press a controller button.
// While a row waits, input is blocked (the game and the page get no pad or keys) and DS2Fix reads the pad itself
// (input::ReadPad is not filtered): the first press after every button was up. A button another action has opens a
// popup in the tooltip's look ("X is used by Attack. Press X again to swap"); the same button again swaps
// (padbinds::Assign), another button asks again. Start / Back are refused in the popup, and so is a swap that would put
// DS2Fix's gear stepping on a trigger. The gear stepping rows ("DS2Fix: next gear") swap the same way (their hidden
// action and the gear button move together) and can be chosen with remapping off too.
// Back or Esc cancels. The button that ended it stays blocked until it is up (it must not reach the page as a press).
constexpr const char* kPop = "_root.m_PageMC.ds2fixPadPop";
constexpr const char* kPopText = "_root.m_PageMC.ds2fixPadPop.txt";

void HidePadPopup() {
    if (g_root && Exists(kPop)) SetBool(std::string(kPop) + "._visible", false);
}

void ShowPadPopup(const std::string& text) {
    if (!Exists(kPop)) {
        gfx::Call(g_root, std::string(kPage) + ".createEmptyMovieClip",
                  {gfx::Value::String("ds2fixPadPop"), gfx::Value::Number(5001)});
        gfx::Call(g_root, std::string(kPop) + ".createTextField",
                  {gfx::Value::String("txt"), gfx::Value::Number(2), gfx::Value::Number(18), gfx::Value::Number(14),
                   gfx::Value::Number(420), gfx::Value::Number(100)});
        std::string f = kTipFmt, t = kPopText;
        gfx::Value fmt;
        SetNum(f + ".size", 22);
        SetStr(f + ".align", "center");
        if (gfx::GetValue(g_root, kTipFmt, fmt) && IsObject(fmt)) gfx::Invoke(g_root, (t + ".setNewTextFormat").c_str(), &fmt, 1);
        gfx::ReleaseValue(fmt);
        SetNum(f + ".size", kTipSize * g_tipScale);  // the tooltip's own size back
        SetStr(f + ".align", "left");
        SetBool(t + ".embedFonts", true);
        SetBool(t + ".html", false);
        SetBool(t + ".multiline", true);
        SetBool(t + ".wordWrap", true);
        SetBool(t + ".selectable", false);
    }
    std::string t = kPopText, pop = kPop;
    SetStr(t + ".text", text);
    double th = 0;
    Num(t + ".textHeight", th);
    SetNum(t + "._height", th + 8);
    const double w = 456, h = th + 8 + 28;
    gfx::Call(g_root, pop + ".clear");
    Rect(pop, -3000, -3000, 3000, 3000, 0x000000, 45);  // a dimmer over the page
    Rect(pop, 0, 0, w, h, 0x7A7A7A, 95);                 // the box: a thin light edge, the tooltip's dark inside
    Rect(pop, 2, 2, w - 2, h - 2, 0x000000, 96);
    // Centred on the visible part of the stage.
    SetNum(pop + "._x", (g_area.vis.l + g_area.vis.r) / 2 - w / 2);
    SetNum(pop + "._y", (g_area.vis.t + g_area.vis.b) / 2 - h / 2);
    SetBool(pop + "._visible", true);
}

uint32_t PadDown() {
    XINPUT_STATE st{};
    if (input::ReadPad(0, &st) != ERROR_SUCCESS) return 0;
    accessinput::padremap::Pad p;
    p.buttons = st.Gamepad.wButtons;
    p.lt = st.Gamepad.bLeftTrigger;
    p.rt = st.Gamepad.bRightTrigger;
    return accessinput::padremap::Pressed(p);
}

void RefreshPadRows() {
    for (auto& t : g_tabs)
        for (auto& r : t.rows)
            if (r.setting >= 0 && SettingOf(r).padAction >= 0) {
                UpdatePadIcons(r);
                if (!(g_capturePad && &r == &g_tabs[g_captureTab].rows[g_captureRow])) SetText(r, RowText(r));
            } else if (r.setting >= 0 && SettingOf(r).get) {  // the gear buttons' choice: it names the buttons
                UpdatePadIcons(r);
                SetText(r, RowText(r));
                SetNum(r.path + ".sliderValue", SliderIndex(SettingOf(r), settings::Read(SettingOf(r))));
            }
    RefreshDisabled();
}

void StartPadCapture(int tab, int row) {
    g_captureTab = tab;
    g_captureRow = row;
    g_capturePad = true;
    g_padSwap = -1;
    g_padArmed = false;
    g_padLast = PadDown();
    g_padEscDown = input::KeyDown(VK_ESCAPE);
    Row& r = g_tabs[tab].rows[row];
    SetText(r, RowText(r, true));
    input::SetBlocked(true);
    HideTip();
    logger::Info("Mod Settings: '{}' waits for a controller button", SettingOf(r).label);
}

void EndPadCapture(const char* why) {
    Row& r = g_tabs[g_captureTab].rows[g_captureRow];
    logger::Info("Mod Settings: '{}' controller capture ended ({})", SettingOf(r).label, why);
    g_captureTab = g_captureRow = -1;
    g_capturePad = false;
    g_padSwap = -1;
    HidePadPopup();
    g_holdPadMask = PadDown();  // blocked until these are up
    g_holdVk = input::KeyDown(VK_ESCAPE) ? VK_ESCAPE : 0;
    if (!g_holdPadMask && !g_holdVk) input::SetBlocked(menu::IsOpen());
    if (Alive()) {
        SetText(r, RowText(r));
        RefreshPadRows();
    }
}

void PadCaptureTick() {
    namespace pb = ::padbinds;
    namespace pr = accessinput::padremap;
    if (!Alive()) {
        g_captureTab = g_captureRow = -1;
        g_capturePad = false;
        input::SetBlocked(menu::IsOpen());
        return;
    }
    const bool esc = input::KeyDown(VK_ESCAPE);
    const bool escPress = esc && !g_padEscDown;
    g_padEscDown = esc;
    const uint32_t down = PadDown();
    if (!g_padArmed) g_padArmed = down == 0;
    const uint32_t pressed = g_padArmed ? down & ~g_padLast : 0;
    g_padLast = down;
    if (escPress || (pressed & (1u << pr::Back))) return EndPadCapture("cancelled");
    if (!pressed) return;
    int b = 0;
    while (!(pressed & (1u << b))) ++b;
    auto& s = SettingOf(g_tabs[g_captureTab].rows[g_captureRow]);
    const int a = s.padAction;
    int other = -1;
    const pb::Layout cur = fixes::padbinds::Current();
    const pb::Gear gear = fixes::padbinds::GearButtons();
    const pb::Press p = pb::Check(cur, gear, a, b, &other);
    logger::Info("Mod Settings: '{}': {} pressed", s.label, pr::kLabels[b]);
    if (p == pb::Press::Same) return EndPadCapture("its own button");
    if (p == pb::Press::Menu || p == pb::Press::Trigger) {
        g_padSwap = -1;
        std::string why = p == pb::Press::Menu ? std::string(pr::Label(b)) + " stays the menu button."
                          : pb::StepOf(cur, gear, a) ? std::string("Gear stepping can't use a trigger (") + pr::Label(b) + ")."
                          : std::string(pr::Label(b)) + " steps through gear (DS2Fix), which can't move to a trigger.";
        ShowPadPopup(why + "\nPress another button, or Back to cancel.");
        logger::Info("Mod Settings: refused popup: {}", why);
        Sound("UI_options_value_confirm");
        return;
    }
    if (g_padSwap == b) {
        bool ok = fixes::padbinds::Assign(a, b);
        Sound("UI_options_value_confirm");
        return EndPadCapture(ok ? "swapped" : "swap refused");
    }
    g_padSwap = b;
    const int otherStep = pb::StepOf(cur, gear, other);
    std::string otherName = otherStep ? modpagelogic::kGearStepText[otherStep > 0 ? 1 : 0]
                            : other >= 0 ? settings::PageLabel(*settings::Find(L"Controller", pb::kInfo[other].key))
                                         : "?";
    ShowPadPopup(std::string(pr::Label(b)) + " is used by " + otherName + ".\nPress " + pr::Label(b) +
                 " again to swap, or Back to cancel.");
    logger::Info("Mod Settings: swap popup: {} is used by {}", pr::kLabels[b], otherName);
    Sound("UI_options_value_confirm");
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
    if (s.padAction >= 0) {  // a controller action row: wait for a controller button (its checkbox stays as it is)
        SetBool(r.path + ".toggled", false);
        StartPadCapture(tab, row);
        return;
    }
    settings::Value v = settings::Read(s);
    double d = 0;
    switch (s.kind) {
        case Kind::Bool:
            v.f = ((value->type & 0x8F) == 2 ? value->b : value->Num(d) && d != 0) ? 1.f : 0.f;
            Commit(s, v);
            RefreshPadRows();  // Controller remapping: the action rows' names and icons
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
            SetText(r, s.padGear ? RowText(r) : settings::PageText(s, v));
            if (settings::Format(s, v) != settings::Format(s, old) || v.text != old.text) Commit(s, v);
            DrawSwatch(r);
            UpdatePadIcons(r);
            if (std::wcscmp(s.key, L"ButtonPrompts") == 0) RefreshPadRows();  // rows that name buttons
            if (s.get) {  // the gear buttons: the action rows' names and icons, and the tooltip (it says what the
                RefreshPadRows();  // choice does: TipTick shows it again)
                HideTip();
            }
            break;
        }
        case Kind::Key:
            StartCapture(tab, row);
            break;
        case Kind::Action:
            logger::Info("Mod Settings: '{}' chosen", s.label);
            if (s.apply) s.apply();
            RefreshPadRows();  // Reset controller buttons: the action rows' icons, the gear buttons' choice (LB + D-pad)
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
// The page tours its tabs. Each is shown, then everything it shows is read back from the movie (each row's and
// heading's place and scale on the stage from getBounds, the continued headings too) and checked with
// modpagelogic::Check (on screen, inside the list area, on the grid, every column's rows with the same edges, nothing
// over anything else, every heading right above a row), each row's art (getBounds) must be on screen too, nothing else
// may show in the pane, and the tooltip is shown for the first, a middle and the last row ("hovered" through the same
// ShowTip the mouse uses): on screen, right below its row (above it near the bottom, kTipInset in), in a font that draws
// letters; the tab icon's tooltip above the icon. "ModMenuTest: tab k/N ..." ends
// in "layout ok" or "layout BAD: ...",
// then "ModMenuTest: SHOT tab<k>" for the test session's screenshot. A tab that scrolls is then scrolled to its end
// (the row that scrolls it furthest focused, as the keys would: the last one of the tallest column) and checked again,
// and that position must be the tab's end: "... scrolled to the end ...", "SHOT tab<k>_end".
struct Test {
    int tab = 0, phase = 0;  // phase: 0 show the tab, 1 check it, 2 scroll to its end, 3 check that, 4 next tab
    double next = 0;
    bool done = false;
    std::string wheelBad;  // phase 2: what the wheel / scroll indicator path did wrong
} g_testRun;

double Now() { return GetTickCount64() / 1000.0; }

// getBounds of a clip in the coordinates of `space` (a path): xMin, yMin, xMax, yMax.
bool Bounds(const std::string& clip, const std::string& space, double out[4]) {
    gfx::Value sp, b;
    bool ok = gfx::GetValue(g_root, space.c_str(), sp) && IsObject(sp) &&
              gfx::InvokeResult(g_root, (clip + ".getBounds").c_str(), &sp, 1, b) && IsObject(b) &&
              gfx::SetValue(g_root, "_root.ds2fixBounds", b);
    gfx::ReleaseValue(sp);
    gfx::ReleaseValue(b);
    static const char* kNames[4] = {"xMin", "yMin", "xMax", "yMax"};
    for (int i = 0; i < 4 && ok; ++i) ok = Num(std::string("_root.ds2fixBounds.") + kNames[i], out[i]);
    return ok && out[2] >= out[0] && out[3] >= out[1] && out[2] - out[0] < 1e5 && out[3] - out[1] < 1e5;
}

// A clip's origin on the stage and its horizontal scale there: its bounds in _root's coordinates against its bounds
// in its own (nothing on the way is turned; the pane and the page are not scaled, a checkbox row is stretched).
bool StageOrigin(const std::string& clip, double& x, double& y, double* sx = nullptr) {
    double own[4] = {}, st[4] = {};
    if (!Bounds(clip, clip, own) || !Bounds(clip, "_root", st)) return false;
    double scale = own[2] - own[0] > 0.5 ? (st[2] - st[0]) / (own[2] - own[0]) : 1;
    double scaleY = own[3] - own[1] > 0.5 ? (st[3] - st[1]) / (own[3] - own[1]) : 1;
    x = st[0] - own[0] * scale;
    y = st[1] - own[1] * scaleY;
    if (sx) *sx = scale;
    return true;
}

std::string Join(const std::vector<std::string>& v, size_t max) {
    std::string out;
    for (auto& x : v) {
        if (out.size() + x.size() > max) return out + std::format("; ... ({} in all)", v.size());
        out += (out.empty() ? "" : "; ") + x;
    }
    return out;
}

struct Probe {
    int items = 0, shown = 0, focusable = 0;
    std::vector<std::string> bad;
};

// Anything else the pane shows: its children at every depth (the SWF's timeline depths and the dynamic ones DS2Fix
// uses) that are visible, not transparent and not one of the tab's own clips (rows, headings, the scroll indicator).
// The game's own rows of the pane and the tab title (hidden: no title above the tab icons) must stay hidden too.
void ProbeStray(Tab& t, Probe& p) {
    std::vector<std::string> own = {"ds2fixScroll", "ds2fixBounds"};
    for (auto& r : t.rows) own.push_back(r.path.substr(r.path.rfind('.') + 1));
    auto check = [&](int depth) {
        gfx::Value clip;
        gfx::Value arg = gfx::Value::Number(depth);
        bool ok = gfx::InvokeResult(g_root, (t.pane + ".getInstanceAtDepth").c_str(), &arg, 1, clip) && IsObject(clip) &&
                  gfx::SetValue(g_root, "_root.ds2fixStray", clip);
        gfx::ReleaseValue(clip);
        std::string name;
        if (!ok || !gfx::GetString(g_root, "_root.ds2fixStray._name", name)) return;
        if (std::find(own.begin(), own.end(), name) != own.end()) return;
        double vis = 1, alpha = 100;
        Num(t.pane + "." + name + "._visible", vis);
        Num(t.pane + "." + name + "._alpha", alpha);
        if (vis == 0 || alpha <= 0) return;
        double b[4] = {};
        std::string where = Bounds(t.pane + "." + name, "_root", b)
                                ? std::format(" (x {:.0f}..{:.0f} y {:.0f}..{:.0f})", b[0], b[2], b[1], b[3])
                                : std::string();
        p.bad.push_back(std::format("stray '{}' shown at depth {}{}", name, depth, where));
    };
    for (int d = -16384; d < -16384 + 40; ++d) check(d);  // the pane's timeline (sprite 69: depths 1..10)
    for (int d = 0; d <= 100 + static_cast<int>(t.rows.size()) + 8; ++d) check(d);
}

Probe ProbeTab(Tab& t) {
    Probe p;
    std::vector<ml::Shown> shown;
    for (auto& r : t.rows) {
        p.items += !r.hidden;
        p.focusable += Focusable(r);
        if (r.shown != ml::kShown) continue;
        ++p.shown;
        ml::Shown s;
        s.kind = r.kind;
        s.col = r.col;
        s.name = r.setting < 0 ? r.heading : std::string(SettingOf(r).label);
        double sx = 1;
        if (!StageOrigin(r.path, s.x, s.y, &sx)) {
            p.bad.push_back(std::format("'{}' unreadable", s.name));
            continue;
        }
        double wantX = ml::ClipX(g_area, r), wantY = ml::ClipY(g_area, r, t.scroll);
        if (std::fabs(s.x - wantX) > 1 || std::fabs(s.y - wantY) > 1)
            p.bad.push_back(std::format("'{}' at x {:.0f} y {:.0f}, the layout has x {:.0f} y {:.0f}", s.name, s.x, s.y,
                                        wantX, wantY));
        if (r.setting >= 0 && std::fabs(sx - ml::ClipScale(r.kind)) > 0.01)
            p.bad.push_back(std::format("'{}' drawn at {:.0f}% width, the layout has {:.0f}%", s.name, sx * 100,
                                        ml::ClipScale(r.kind) * 100));
        double textW = 0;
        if (r.setting < 0 && (!Num(r.path + ".textField.textWidth", textW) || textW <= 0))
            textW = ml::HeadingTextW(r.heading.size());
        s.box = ml::Offset(ml::BoxOf(r.kind, textW), s.x, s.y);
        s.body = ml::Offset(ml::BodyOf(r.kind, textW), s.x, s.y);
        double art[4] = {};
        if (r.setting >= 0 && Bounds(r.path, "_root", art) && !ml::Inside({art[0], art[1], art[2], art[3]}, g_area.vis))
            p.bad.push_back(std::format("'{}' drawn past the screen's edge (x {:.0f}..{:.0f} y {:.0f}..{:.0f})", s.name,
                                        art[0], art[2], art[1], art[3]));
        shown.push_back(std::move(s));
    }
    ml::Rect bar;
    if (t.fit.scrolls) bar = ml::ScrollBar(g_area, t.fit.cols);
    for (auto& b : ml::Check(shown, g_area, t.fit.scrolls ? &bar : nullptr)) p.bad.push_back(b);
    ProbeStray(t, p);
    return p;
}

// The tooltip, "hovered" on the first, a middle and the last row shown (ShowTip, as the mouse would) and on the tab's
// icon (ShowIconTip): on screen and drawing letters; a row's right below the row (above it near the bottom, never over
// it, never under the page's bottom band; its left edge kTipInset in, moved in only to stay on screen), the icon's above the icon (not over it); hidden again after.
void ProbeTips(int k, Probe& p) {
    Tab& t = g_tabs[k];
    if (!g_tipOk) {
        p.bad.push_back("no tooltips (see the build's log line)");
        return;
    }
    std::vector<int> rows;
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i)
        if (t.rows[i].setting >= 0 && t.rows[i].shown == ml::kShown) rows.push_back(i);
    if (rows.empty()) return;
    for (int i : {rows.front(), rows[rows.size() / 2], rows.back()}) {
        const char* name = SettingOf(t.rows[i]).label;
        if (!ShowTip(k, i)) {
            p.bad.push_back(std::format("no tooltip for '{}'", name));
            continue;
        }
        double x = 0, y = 0, wi = 0, wm = 0;
        bool read = StageOrigin(kTip, x, y);
        // The row's body: what the tooltip is placed on (ShowTip); `in`: the screen less the margin it keeps.
        ml::Rect r = g_tipRect, row = RowBody(t, t.rows[i]);
        const ml::Rect& v = g_area.vis;
        ml::Rect in{v.l + ml::kMargin, v.t + ml::kMargin, v.r - ml::kMargin, v.b - ml::kMargin};
        if (!read || std::fabs(x - r.l) > 1 || std::fabs(y - r.t) > 1)
            p.bad.push_back(std::format("tooltip of '{}' not where it was put ({})", name, ml::Str(r)));
        if (!ml::Inside(r, g_area.vis)) p.bad.push_back(std::format("tooltip of '{}' off the screen ({})", name, ml::Str(r)));
        if (ml::Overlap(r, row))
            p.bad.push_back(std::format("tooltip of '{}' over its row ({}, row {})", name, ml::Str(r), ml::Str(row)));
        // Right below the row; right above it only when there is no room below.
        bool roomBelow = row.b + ml::kTipGap + r.h() <= std::min(in.b, g_area.bottom);
        double wantT = roomBelow ? row.b + ml::kTipGap : row.t - ml::kTipGap - r.h();
        if (std::fabs(r.t - wantT) > 1)
            p.bad.push_back(std::format("tooltip of '{}' not right {} its row ({}, row {})", name,
                                        roomBelow ? "below" : "above", ml::Str(r), ml::Str(row)));
        // Its left edge kTipInset in from the row's, unless moved in to stay on screen (then its right at the screen's).
        bool movedIn = r.l < row.l + ml::kTipInset - 0.5 && std::fabs(r.r - in.r) <= 1;
        if (std::fabs(r.l - (row.l + ml::kTipInset)) > 1 && !movedIn)
            p.bad.push_back(std::format("tooltip of '{}' left edge not {:.0f} in from its row's ({}, row {})", name,
                                        ml::kTipInset, ml::Str(r), ml::Str(row)));
        std::string text;
        gfx::GetString(g_root, (std::string(kTipText) + ".text").c_str(), text);
        if (text.empty()) p.bad.push_back(std::format("tooltip of '{}' empty", name));
        wm = TextWidth("MMMMMMMM");
        wi = TextWidth("iiiiiiii");
        if (!ml::GlyphsDrawn(wm, wi))
            p.bad.push_back(std::format("tooltip draws boxes, not letters (MMMMMMMM {:.1f}, iiiiiiii {:.1f})", wm, wi));
        HideTip();
    }
    if (!ShowIconTip(k, k)) {
        p.bad.push_back(std::format("no tooltip for the tab icon of '{}'", t.name));
    } else {
        ml::Rect r = g_tipRect, icon = ml::IconRect(g_area, k);
        if (!ml::Inside(r, g_area.vis) || ml::Overlap(r, icon))
            p.bad.push_back(
                std::format("tab icon tooltip of '{}' off the screen or over the icon ({})", t.name, ml::Str(r)));
        // Above the icon; below it only when there is no room above.
        bool roomAbove = icon.t - ml::kTipGap - r.h() >= g_area.vis.t + ml::kMargin;
        if (roomAbove && r.b > icon.t + 0.5)
            p.bad.push_back(std::format("tab icon tooltip of '{}' not above the icon ({}, icon {})", t.name, ml::Str(r),
                                        ml::Str(icon)));
        HideTip();
    }
}

// The game version notice row and the rows of features this game version lacks (buildcheck.h): each logged with its
// state and tooltip text; the first one's tooltip stays up for the tab's screenshot (the notice row's if it is there).
void ProbeBuildRows(int k) {
    Tab& t = g_tabs[k];
    int firstNotice = -1, firstOff = -1;
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        Row& r = t.rows[i];
        if (r.setting < 0 || r.shown != ml::kShown) continue;
        const auto& st = SettingOf(r);
        bool notice = std::wcscmp(st.section, L"BuildCheck") == 0;
        if (!notice && !buildcheck::RowUnavailable(st.section, st.key)) continue;
        std::string text = settings::Tip(st);
        const char* hint = buildcheck::RowUnavailable(st.section, st.key) ? buildcheck::kRowHint : st.disabledHint;
        if (r.disabled && hint) text += std::string(" / ") + hint + ".";
        logger::Info("ModMenuTest: build row '{}' ({}{}): tip '{}'", st.label, notice ? "notice" : "unavailable",
                     r.disabled ? ", greyed out" : ", NOT greyed out", text);
        int& first = notice ? firstNotice : firstOff;
        if (first < 0) first = i;
    }
    if (int show = firstNotice >= 0 ? firstNotice : firstOff; show >= 0) ShowTip(k, show);
}

// The focusable row that scrolls the tab furthest down (the last one of the tallest column, not necessarily the last
// in reading order): the tab's end as the keys / wheel reach it.
int DeepestFocusable(Tab& t) {
    SyncFocusable(t);
    int best = -1;
    double deepest = -1;
    for (int i = 0; i < static_cast<int>(t.rows.size()); ++i) {
        if (!Focusable(t.rows[i])) continue;
        double s = ml::ScrollTo(t.rows, i, 0, g_area.Room(), t.fit.height);
        if (s >= deepest) {
            deepest = s;
            best = i;
        }
    }
    return best;
}

void TestTick() {
    if (!g_test || g_testRun.done || !g_root || !Alive() || Now() < g_testRun.next) return;
    int count = static_cast<int>(g_tabs.size());
    if (g_testRun.tab < count) {
        int k = g_testRun.tab;
        Tab& t = g_tabs[k];
        switch (g_testRun.phase) {
            case 0:
                HideTip();
                gfx::Call(g_root, "_root.changeCategory", {gfx::Value::Number(k + 1)});
                g_testRun.phase = 1;
                g_testRun.next = Now() + 1.0;
                return;
            case 1:
            case 3: {
                bool end = g_testRun.phase == 3;
                Probe p = ProbeTab(t);
                if (!end) {
                    ProbeTips(k, p);
                    logger::Info("ModMenuTest: tab {}/{} '{}' shown: {} rows, {} on screen, {} focusable, current tab {}, "
                                 "{} column(s), scrolls {}, tooltips {}, layout {}",
                                 k + 1, count, t.name, p.items, p.shown, p.focusable, CurrentTab() + 1, t.fit.cols,
                                 t.fit.scrolls ? "yes" : "no", g_tipOk ? "yes" : "no",
                                 p.bad.empty() ? std::string("ok") : "BAD: " + Join(p.bad, 700));
                } else {
                    int last = DeepestFocusable(t);
                    if (last >= 0 && t.rows[last].shown != ml::kShown)
                        p.bad.push_back(std::format("the focused row '{}' is not shown", SettingOf(t.rows[last]).label));
                    if (t.scroll < t.fit.height - g_area.Room() - 0.5)
                        p.bad.push_back("the end of the tallest column can't be scrolled to by focusing a row");
                    if (!g_testRun.wheelBad.empty()) p.bad.push_back(g_testRun.wheelBad);
                    logger::Info("ModMenuTest: tab {}/{} '{}' scrolled to the end: {} on screen, scroll {:.0f} of "
                                 "{:.0f}, layout {}",
                                 k + 1, count, t.name, p.shown, t.scroll, t.fit.height - g_area.Room(),
                                 p.bad.empty() ? std::string("ok") : "BAD: " + Join(p.bad, 700));
                }
                if (!end) ProbeBuildRows(k);  // the game version notice / rows off in this game version
                logger::Info("ModMenuTest: SHOT tab{}{}", k + 1, end ? "_end" : "");
                g_testRun.phase = !end && t.fit.scrolls ? 2 : 4;
                g_testRun.next = Now() + 2.5;
                return;
            }
            case 2: {
                HideTip();  // ProbeBuildRows' tooltip
                // The wheel's and the indicator's way (WheelTick / BarTick): one notch down, then a drag to the end
                // and back to the top; the tab must take the wheel from menuscroll.
                g_testRun.wheelBad.clear();
                double room = g_area.Room(), end = t.fit.height - room, before = t.scroll;
                if (ScrollingTab() != &t) g_testRun.wheelBad = "the tab doesn't take the mouse wheel";
                ScrollTab(t, ml::WheelScroll(t.scroll, -1, t.fit.height, room));
                double wheel = t.scroll;
                ml::Rect bar = ml::ScrollBar(g_area, t.fit.cols);
                ScrollTab(t, ml::ScrollAtPointer(g_area, t.fit.cols, t.fit.height, bar.b));
                double dragEnd = t.scroll;
                ScrollTab(t, ml::ScrollAtPointer(g_area, t.fit.cols, t.fit.height, bar.t));
                if (std::fabs(wheel - std::min(end, before + ml::kSlot)) > 0.5 || std::fabs(dragEnd - end) > 0.5 ||
                    t.scroll != 0)
                    g_testRun.wheelBad += std::format("{}wheel notch {:.0f} -> {:.0f}, drag to the end {:.0f} of {:.0f}, "
                                                      "back to the top {:.0f}",
                                                      g_testRun.wheelBad.empty() ? "" : "; ", before, wheel, dragEnd,
                                                      end, t.scroll);
                logger::Info("ModMenuTest: tab {} '{}' wheel and scroll indicator {}", k + 1, t.name,
                             g_testRun.wheelBad.empty() ? std::string("ok") : "BAD: " + g_testRun.wheelBad);
                if (int last = DeepestFocusable(t); last >= 0) {
                    ScrollTo(t, last);  // shown before it takes the focus
                    Layout(t);
                    SetNum(t.rows[last].path + ".focused", 1);
                    OnFocus();
                }
                g_testRun.phase = 3;
                g_testRun.next = Now() + 1.0;
                return;
            }
            default:
                ++g_testRun.tab;
                g_testRun.phase = 0;
                return;
        }
    }
    // Every setting meant for the page (Setting::page) has a row, and no other; the HUD layout preset row where it is
    // (session 2026-12-01: reported missing).
    {
        std::string missing;
        int rows = 0, pageSettings = 0;
        for (int i = 0; i < static_cast<int>(settings::All().size()); ++i) {
            int tb = -1, rw = -1;
            bool found = FindRow(i, tb, rw);
            if (!settings::All()[i].page) {
                if (found && missing.size() < 300)
                    missing += std::string(missing.empty() ? "" : ", ") + settings::All()[i].label + " (not for the page)";
                continue;
            }
            ++pageSettings;
            if (found) {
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
        logger::Info("ModMenuTest: {} of {} settings have a row{}", rows, pageSettings,
                     missing.empty() ? "" : " (MISSING: " + missing + ")");
    }
    // The row the script toggles: Skip intro logo videos (only read at startup, so toggling it changes nothing in the
    // session).
    int tab = -1, row = -1;
    for (int i = 0; i < static_cast<int>(settings::All().size()); ++i) {
        auto& x = settings::All()[i];
        if (std::wcscmp(x.section, L"IntroVideos") == 0 && std::wcscmp(x.key, L"Skip") == 0) FindRow(i, tab, row);
    }
    g_testRun.done = true;
    if (tab < 0) {
        logger::Info("ModMenuTest: FAILED, the Skip intro logo videos row was not found");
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
    // Keys whose target is a slider: there Left / Right change the value, so the script doesn't use them to go back.
    std::string sliders;
    static const char* kDirNames[4] = {"up", "down", "left", "right"};
    for (int d = 0; d < 4; ++d)
        if (int to = NavTarget(g_tabs[tab], row, d); to >= 0 && g_tabs[tab].rows[to].slider)
            sliders += std::string(sliders.empty() ? "" : " ") + kDirNames[d];
    logger::Info("ModMenuTest: READY to toggle '{}' (tab {} '{}', focused {}, DS2Fix.ini [IntroVideos] Skip = {}) "
                 "column {} of {}, keys: left {}, right {}, up {}, down {}; slider targets: {}",
                 SettingOf(r).label, tab + 1, g_tabs[tab].name, f != 0 ? "yes" : "NO", IniText(SettingOf(r)),
                 r.col + 1, g_tabs[tab].fit.cols, target(kLeft), target(kRight), target(kUp), target(kDown),
                 sliders.empty() ? "none" : sliders);
}

// ---- hooks
// The camera editor / Appearance... close the menus directly (menu/menuclose.h, menucloselogic.h): the page gets the
// release of Esc its own handleInput takes (its sound and "A parent onExit", exactly what the player's Esc runs), no
// key event; again after a second if the page stays.
double g_edBackAt = -1;
void DirectCloseBack() {
    using MC = menu::menuclose::Do;
    const MC mc = menu::menuclose::Now();
    if (mc == MC::None) {
        g_edBackAt = -1;
        return;
    }
    bool sent = false;
    if (mc == MC::HideAndBack && g_captureTab < 0 && ::menuclose::BackDue(Now(), g_edBackAt)) {
        g_edBackAt = Now();
        logger::Info("Mod Settings: {} closes the menus: the page's own Back (its Esc release, no key)",
                     menu::menuclose::Who());
        sent = gfx::SendKeyUp(g_root, 27);  // DSConst.KEYBOARD_ESCAPE
        if (!sent) logger::Write("Mod Settings: the page's Back could not be called");
    }
    menu::menuclose::NoteMenu(0, sent);
}

void OnTick() {
    if (g_pending && GetTickCount64() - g_pendingAt > kPendingMs) {
        g_pending = false;
        logger::Info("Mod Settings: no Options screen opened after the {} request, request dropped", g_from);
    }
    if (g_holdPadMask && !(PadDown() & g_holdPadMask)) {
        g_holdPadMask = 0;
        if (!g_holdVk && !g_holdPadB) input::SetBlocked(menu::IsOpen());
    }
    if ((g_holdVk || g_holdPadB) && !(g_holdVk && input::KeyDown(g_holdVk)) && !(g_holdPadB && PadB())) {
        g_holdVk = 0;
        g_holdPadB = false;
        if (!g_holdPadMask) input::SetBlocked(menu::IsOpen());
    }
    if (g_captureTab >= 0 && g_capturePad) {
        PadCaptureTick();
    } else if (g_captureTab >= 0) {
        if (!Alive()) {
            g_captureTab = g_captureRow = -1;
            input::SetBlocked(menu::IsOpen());
        } else if (input::KeyDown(VK_ESCAPE)) {
            EndCapture(0, VK_ESCAPE, false);
        } else if (PadB()) {
            EndCapture(0, 0, true);
        } else if (int vk = input::PressedBindableKey()) {  // no Windows / Alt / modifier key, nothing during Alt+Tab
            EndCapture(vk, vk, false);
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
    if (g_root && g_shown && Alive()) DirectCloseBack();
    if (g_root && Alive()) {
        TitleTick();
        TipTick();
        WheelTick();
        BarTick();
        PadIconTick();
    }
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
        g_spokenTab = g_spokenRow = -1;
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
        if (which && std::strcmp(which, "accept") == 0) {
            OnFocus();
            if (int k = CurrentTab(); n >= 5 && a[3].Str() && *a[3].Str() && k >= 0 && g_focusRow >= 0) {  // the movie says "Toggle" for these too
                const auto& s = SettingOf(g_tabs[k].rows[g_focusRow]);
                if (s.padAction >= 0) a[3] = gfx::Value::String("Change button");
                else if (s.kind == Kind::Action) a[3] = gfx::Value::String("Accept");
            }
        }
        return false;
    }
    if (std::strcmp(fn, "onExit") == 0) {
        // Nothing of the page may outlive it: key capture, the input block it holds, the movie, the rows. The
        // ExternalInterface filter stays installed but only acts on a new Request or on this (now cleared) movie.
        bool capture = g_captureTab >= 0, hold = g_holdVk || g_holdPadB || g_holdPadMask;
        g_captureTab = g_captureRow = -1;
        g_capturePad = false;
        g_padSwap = -1;
        g_holdVk = 0;
        g_holdPadB = false;
        g_holdPadMask = 0;
        if (capture || hold) input::SetBlocked(menu::IsOpen());
        g_root = nullptr;
        g_shown = false;
        g_navOn = false;
        g_navPending = -1;
        g_focusRow = -1;
        g_spokenTab = g_spokenRow = -1;
        g_tipOk = false;  // the tooltip goes with the movie
        g_tipRow = g_tipTab = g_hoverRow = -1;
        g_icons.clear();
        g_barDrag = false;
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

bool OwnsWheel() { return g_root && g_shown && Alive() && ScrollingTab() != nullptr; }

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
