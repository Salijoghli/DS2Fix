#pragma once
// Every user-facing setting, described once. The in-game menu is generated from this list, and a unit test
// checks that every key in the shipped DS2Fix.ini is listed here (and the other way round), so a new setting
// can't be added to the ini without showing up in the menu.
#include <string>
#include <string_view>
#include <vector>

namespace settings {
// Action: a menu button that calls `apply` when clicked. It has no ini value (`key` only identifies it).
enum class Kind { Bool, Float, Int, Key, Choice, Action };

struct Setting {
    const char* group;      // "Tab/Section" in the menu
    const wchar_t* section; // ini section
    const wchar_t* key;     // ini key
    const char* label;
    const char* help;
    Kind kind;
    float def = 0;          // default for Bool/Float/Int (Bool: 0/1)
    float min = 0, max = 0; // Float/Int range
    const char* format = nullptr;            // Float/Int display format, e.g. "%.2f"
    const wchar_t* defText = nullptr;        // default for Key/Choice
    std::vector<const wchar_t*> choices = {};  // Choice values (ini text)
    bool restart = false;   // takes effect after restarting the game
    void (*apply)() = nullptr;  // called after the value is written (live settings)
    // Optional: while this returns false the row is shown disabled (greyed out, not editable) and `disabledHint` is
    // shown once above a run of such rows. The value itself is kept.
    bool (*enabled)() = nullptr;
    const char* disabledHint = nullptr;
    // Optional: while this returns false the row is not shown at all (the value is kept): the HUD layout X / Y / size
    // rows of each part, shown only while the HUD layout preset is Custom.
    bool (*visible)() = nullptr;
    // Optional: a short state of the setting (empty = none); cheat buttons, the armor appearance slots, the problem
    // report. No menu shows it any more (the F2 menu had it); kept with the setting it describes.
    const char* (*status)() = nullptr;
    // Shorter label for the native Mod Settings page, whose rows have a fixed width (set from a table in settings.cpp
    // where `label` is too long; PageLabel falls back to `label`).
    const char* shortLabel = nullptr;
    // Optional, Choice only: whether a choice is offered right now (the menus skip the others; the current value is
    // always shown). nullptr = every choice.
    bool (*choiceAvailable)(const Setting& s, const wchar_t* choice) = nullptr;
    // Optional, Action only: after the action ran, the native Mod Settings page shows this text in the row (at most
    // kPageCheckChars; empty = the label stays), e.g. "Report saved".
    const char* (*pageStatus)() = nullptr;
    // false: not on the native Mod Settings page, only in DS2Fix.ini (the F2 menu shows no settings): the F2 menu key,
    // the per-slot appearance lists (looks are picked in the inventory's catalog).
    bool page = true;
    // Optional, Choice only: the colour (0xRRGGBB) a choice stands for; the Mod Settings page shows it as a swatch in
    // the row (the waypoint colour).
    unsigned (*swatch)(const std::wstring& choice) = nullptr;
    // Mod Settings tooltip text when the help's first sentence is too long (settings::Tip; set from a table).
    const char* tip = nullptr;
    // Controller tab: the controller button (accessinputlogic.h padremap::Button) the row is for. The Mod Settings page
    // shows the game's icon of it at the left of the row (its text starts with kPadIndent to leave room) and, for a
    // Choice of buttons, the icon of the chosen button at the right (padremap::ShownButton).
    int padButton = -1;
    // Controller tab: the game action (padbindslogic.h padbinds::Action) whose controller button this row sets. The Mod
    // Settings page shows it as a checkbox-style row (the label, the button's icon at the right); choosing it waits
    // for a controller button (fixes::padbinds::Assign; a taken one asks first, then swaps). Its value is the button's
    // ini name (a Choice).
    int padAction = -1;
    bool padGear = false;  // DS2Fix's gear buttons: the page shows the chosen buttons as icons
    // Optional, Choice only: the text the menus show for a choice (Format), instead of its ini text.
    const char* (*choiceText)(const wchar_t* choice) = nullptr;
    // Optional, Choice only: a choice over other ini keys (the Controller tab's gear buttons: [Gear] ControllerNext /
    // ControllerPrev / ControllerHold). Read asks `get` (the choice's index), Write calls `put`; the setting has no ini key
    // of its own (`key` only identifies it).
    int (*get)() = nullptr;
    void (*put)(int choice) = nullptr;
    // Optional: a tooltip built at run time (the Game version notice), shown whole instead of `tip` / the help's first
    // sentence when it returns text.
    std::string (*tipText)() = nullptr;
};
// Whether choice `k` of a Choice setting is offered (Setting::choiceAvailable; the current value always is).
bool ChoiceOffered(const Setting& s, size_t k, const std::wstring& current);

const std::vector<Setting>& All();
// [Cheats] ShowTab (DS2Fix.ini only, read once at start). False: All() has no Cheats settings, so Mod Settings has no
// such tab, and cheats.cpp keeps the master switch off whatever [Cheats] Enabled says.
bool CheatsShown();
// Tabs in display order (the part of Setting::group before the '/').
std::vector<const char*> Groups();
// Setting::group is "Tab/Section": the tab, and the heading inside the tab (empty without a '/').
std::string_view TabOf(const char* group);
std::string_view SectionOf(const char* group);

// A setting's current value: f for Bool (0/1), Float and Int; text for Key (the key name) and Choice (the ini text).
struct Value {
    float f = 0;
    std::wstring text;
};
// Reads the value from DS2Fix.ini (the default if missing or invalid; a Choice not in the list reads as its default).
Value Read(const Setting& s);
// Writes the value to DS2Fix.ini and calls the setting's apply (both menus, F2 and the native Mod Settings page).
// Action settings have no value: Write calls apply. Returns true if the setting needs a restart.
bool Write(const Setting& s, const Value& v);
Value Default(const Setting& s);
// The setting with this ini section and key (case-insensitive), nullptr if none.
const Setting* Find(const wchar_t* section, const wchar_t* key);
// A value typed as ini text (the dev toolkit's set=): Bool 1/0, on/off, true/false, yes/no; Float / Int a number,
// clamped to min..max (`clamped` says so); Choice one of the choices (case-insensitive; stored in the list's spelling);
// Key a key name or 0x code ("none" = no key). False with `err` set when the text doesn't fit, and for Action.
bool Parse(const Setting& s, const std::wstring& text, Value& out, std::string& err, bool* clamped = nullptr);
// Write in memory only (config::MemoryWrites): the setting and everything its apply writes (preset members) change for
// this session through the same apply path, DS2Fix.ini stays as it is. Returns true if the setting needs a restart.
bool WriteMemory(const Setting& s, const Value& v);
// Counts up whenever a Write changed other settings too ([Graphics] Preset writes its members, a member write turns the
// preset into another one or Custom): menus that keep copies of the values re-read them all when it moves.
// [Graphics] Preset itself always reads as the preset the current values match (Custom if none).
unsigned Generation();
// [HUDLayout] Preset: sets every HUD part's X / Y / Scale for the preset the ini line names, from where fixes::hud
// measured the parts on the current screen (nothing for Custom, or before the parts were first drawn). fixes::hud
// calls it when the screen size changes; the Preset row's apply. Reads as Custom once a part was moved by hand.
void ApplyHudLayoutPreset();
// Whether a setting's row is shown right now (Setting::visible).
inline bool Visible(const Setting& s) { return !s.visible || s.visible(); }
// The value as the menus show it: "On"/"Off", the number with `format`, the choice, the key name.
std::string Format(const Setting& s, const Value& v);
// Float / Int as a slider of whole steps (the native page's sliders), index 0..Steps: min, the values default + j * Step
// in between, max. The step follows the display format (0.01 for "%.2f", 1 for "%.0f") and grows (x2, x5, x10, ...)
// until the range has at most 100 steps.
float Step(const Setting& s);
int Steps(const Setting& s);
int StepIndex(const Setting& s, float value);  // nearest step, clamped
float StepValue(const Setting& s, int index);  // clamped to min..max
// Index of `text` in a Choice's list (case-insensitive), -1 if it isn't one.
int ChoiceIndex(const Setting& s, const std::wstring& text);
// The native Mod Settings page's row text (the game's Options rows: one font size, a fixed width). PageLabel: the short
// label (HUD layout: the part, plus " size" for the size), with " *" for settings that need a restart. PageText: what the row
// shows: the label, for sliders and keys followed by ": <value>" (keys: ": press a key" while capturing).
std::string PageLabel(const Setting& s);
std::string PageText(const Setting& s, const Value& v, bool capturing = false);
// Longest text the row can show (every choice / slider step, the default, a long key name).
size_t PageTextMax(const Setting& s);
// The Mod Settings page's tooltip for a setting (shown while the mouse rests on its row): `tip`, else the help's first
// sentence, at most kTipChars; settings that apply after a restart add a line saying so.
constexpr size_t kTipChars = 100;
std::string Tip(const Setting& s);
// Characters that fit a row at the game's font: checkbox / button rows (248 px label field) and slider rows (275 px).
constexpr size_t kPageCheckChars = 23, kPageSliderChars = 25;  // "Unlimited horse stamina" fit (session 4)
// The start of a controller button row's text (Setting::padButton): room for the button's icon, and the characters left
// after it (the chosen button's icon takes the right end of the row).
constexpr const char* kPadIndent = "   ";
constexpr size_t kPagePadChars = 21;  // "D-pad right: Auto-run"
// A controller action row (Setting::padAction) waiting for a button: its text (the row's own name goes, it is the
// row the player chose).
std::string PadActionWaitText(const Setting& s);

// Narrow (ASCII, '?' for anything else) copy for display.
std::string Narrow(const std::wstring& w);
}  // namespace settings
