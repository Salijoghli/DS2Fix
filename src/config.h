#pragma once
#include <optional>
#include <string>

namespace config {
void Init(const std::wstring& iniPath);

// Raw value, trimmed, inline ; comment removed. Empty if missing.
std::wstring GetString(const wchar_t* section, const wchar_t* key);

// Readers return `def` when the key is missing, and log a warning and return `def` when the value is invalid.
bool GetBool(const wchar_t* section, const wchar_t* key, bool def);  // 1/0, true/false, on/off, yes/no
float GetFloat(const wchar_t* section, const wchar_t* key, float def);
int GetInt(const wchar_t* section, const wchar_t* key, int def);
// Key name (PageDown, F5, A, Numpad3) or 0x22; a key that isn't KeyBindable reads as `def`.
int GetKey(const wchar_t* section, const wchar_t* key, int def);
// The setters keep the file's formatting ("Key = value ; comment" keeps its spaces and comment; see config.cpp).
void SetFloat(const wchar_t* section, const wchar_t* key, float value);
void SetBool(const wchar_t* section, const wchar_t* key, bool value);
void SetInt(const wchar_t* section, const wchar_t* key, int value);
void SetKey(const wchar_t* section, const wchar_t* key, int vk);  // writes the key name, e.g. PageDown
void SetString(const wchar_t* section, const wchar_t* key, const std::wstring& value);
void RemoveKey(const wchar_t* section, const wchar_t* key);  // deletes the line (no-op if missing)

// In-memory values that take precedence over the ini, for the graphics self-test (gfxtest.cpp): it switches settings
// through the modules' normal Reload path without ever writing DS2Fix.ini. Nothing sets them in normal play.
void SetOverride(const wchar_t* section, const wchar_t* key, const std::wstring& value);
void ClearOverrides();
void ClearOverride(const wchar_t* section, const wchar_t* key);  // drops one (the ini value counts again)

// While a MemoryWrites object lives on this thread, every setter (and RemoveKey) of this thread sets an override
// instead of writing DS2Fix.ini: the dev toolkit's set= changes a setting through settings::Write (its apply, the
// preset members) without touching the player's file. A later real write of that key (the player in F2 / Mod Settings)
// drops that override again, so the player's change wins. Overrides from SetOverride itself (the probes) stay.
class MemoryWrites {
public:
    MemoryWrites();
    ~MemoryWrites();
    MemoryWrites(const MemoryWrites&) = delete;
    MemoryWrites& operator=(const MemoryWrites&) = delete;
};

// Key name or "0x.." hex virtual-key code -> virtual-key code.
std::optional<int> ParseKey(const std::wstring& s);
// Virtual-key code -> the name ParseKey accepts (PageDown, F5, A, 0x2C for unnamed keys). Empty for 0.
std::wstring KeyName(int vk);
// How the menus show a key: "Page Down", "F2", "Left Windows", "None" for 0.
std::wstring KeyLabel(int vk);
// Whether a key may be a DS2Fix key binding: not the Windows keys, the menu (Apps) key, Alt, Shift, Ctrl or the left /
// right mouse buttons. GetKey reads a stored key that isn't as the key's default (logged once).
bool KeyBindable(int vk);
}  // namespace config
