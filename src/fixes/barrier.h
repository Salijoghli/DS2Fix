#pragma once
#include <string>

// Earth (z3_world): Uriel's angel barriers Z3_Earth_03_Barrier2 / Z3_Earth_05_Barrier1 can stay up after her barrier
// scene (also in the game alone): takes one down the way the level script does when it is still up well after it
// should be gone. Always on. With the flag file DS2Fix_barriertest in the game folder at launch it acts without the
// flag after 3 s near a barrier that is up (in-game check of the call). See barrier.cpp.
namespace fixes::barrier {
void Install(const std::wstring& gameDir);

// Every script-function call by name (obj.executeEvent, raised script events: 0x140105480, object, const Name*
// function), seen from the hook this fix keeps on it (game thread, before the call). One listener (sacrificefire:
// what a carried-over ability's script does while its handler runs). False when the hook isn't in.
using ScriptCallListener = void (*)(void* object, const void* function);
bool SetScriptCallListener(ScriptCallListener fn);
}
