#pragma once
// Probe for the level-up hold (src/fixes/leveldefer.cpp). Inactive unless the flag file DS2Fix_leveltest is in the
// game folder at launch: then it deletes the flag file and logs "LevelTest:" lines:
//   1. waits for `delay` seconds of gameplay (default 5; up to `wait`, default 600, for a player);
//   2. holds level-ups as a scene would (test hold), gives Death exactly the XP his level needs through the game's
//      addExperience and checks that the level stayed and a level-up is pending;
//   3. ends the hold and checks that within 5 s of gameplay the held level-up was made (level + 1).
// "LevelTest: RESULT PASS|FAIL|SKIP ..." at the end (SKIP: at the level cap, or no player in time).
// With "scene=1" in the flag file, step 2 waits instead for a real cutscene or NPC dialogue camera (talk to any NPC)
// and gives the XP there; step 3 then also checks that the level-up came only after the scene had ended.
// The save gains one level (use a backup save). Flag file content (optional): "delay=<s> wait=<s> scene=1".
#include <string>

namespace leveldefertest {
void Install(const std::wstring& gameDir);
}  // namespace leveldefertest
