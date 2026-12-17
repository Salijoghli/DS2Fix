#pragma once
// Probe for "key bindings saved after each change" (#23, fixes/keybinds.cpp: the game writes controls.dcon only when
// it is left through its menu; DS2Fix saves on the game tick after each remap or reset). Inactive unless the flag file
// DS2Fix_bindsavetest is in the game folder at launch: then it deletes the flag file and, "delay=<s>" after the
// first gameplay frame (wall time, default 3; then in gameplay):
//   1. reads %LOCALAPPDATA%\Darksiders2\controls.dcon (missing: SKIP);
//   2. picks a gameplay command with exactly one keyboard key in the gameplay context (Dust first) and a free key
//      (F9, F8, F7, F6, F11: no command on it in that context), and binds the command to it with the game's own
//      SetBinding (as the Key Bindings screen does; keybinds::TestSetBinding), then asks for the save the screen's
//      answer asks for (keybinds::TestRequestSave): the binding must read back, DS2Fix must save within 3 s
//      (keybinds::Saves) and controls.dcon must change;
//   3. binds the old key again and saves: controls.dcon must be byte for byte as before.
// "BindSaveTest: RESULT PASS|FAIL|SKIP ...". The Key Bindings screen's own answer (CallbackKeyRemapResponse) setting
// the save is not driven here (it needs the screen open and a key prompt). Options: "delay=<0-3600>".
#include <string>

namespace bindsavetest {
// After keybinds. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace bindsavetest
