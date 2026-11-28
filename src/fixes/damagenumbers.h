#pragma once
#include <string>

namespace fixes::damagenumbers {
void Install(const std::wstring& gameDir);  // for the developer test flag file
unsigned Skipped();  // numbers skipped by the spawn budget so far (HUD thread)
bool TestNoFix();    // developer test with "nofix": crash fixes that depend on it stay off
}
