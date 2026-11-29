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
}  // namespace settings
