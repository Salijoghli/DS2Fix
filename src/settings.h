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
    // Optional, Action only: a short state shown next to the button (empty = nothing shown).
    const char* (*status)() = nullptr;
};

const std::vector<Setting>& All();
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
// Narrow (ASCII, '?' for anything else) copy for display.
std::string Narrow(const std::wstring& w);
}  // namespace settings
