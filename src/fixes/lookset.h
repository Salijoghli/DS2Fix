#pragma once
// Look sets: up to five saved looks for Death's armor and weapons (fixes/appearance.h). They are saved, put on and deleted in the bar at the
// bottom of the inventory's looks page (All looks, appearancemenu.cpp), and a key or the Wrath button + D-pad goes from one to the next while
// playing. See lookset.cpp.
namespace fixes::lookset {
void Install();  // after appearance
void Reload();   // re-reads [LookSets]
const char* PadText(const wchar_t* choice);  // the controller row: "LB+D-pad up", with the button Wrath is on
}  // namespace fixes::lookset
