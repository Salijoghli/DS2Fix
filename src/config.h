#pragma once
#include <string>

namespace config {
void Init(const std::wstring& iniPath);

bool GetBool(const wchar_t* section, const wchar_t* key, bool def);
float GetFloat(const wchar_t* section, const wchar_t* key, float def);
int GetKey(const wchar_t* section, const wchar_t* key, int def);  // virtual-key code, accepts hex like 0x21
void SetFloat(const wchar_t* section, const wchar_t* key, float value);
}  // namespace config
