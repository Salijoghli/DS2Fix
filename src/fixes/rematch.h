#pragma once
// Boss rematch: a boss from the list (menu/bosslist.cpp) again, with a clock; the story save stays untouched. See
// rematch.cpp and rematchlogic.h.
#include <string>
#include <vector>

namespace fixes::rematch {
void Install(const std::wstring& gameDir);  // after devtools, randomizer, savebackup; DS2Fix_rematch.txt holds the best times

struct Row {
    std::string key, name;
    double best = -1;  // seconds, -1 = not beaten yet
};
std::vector<Row> Rows();
bool Active();                       // from the choice until the save is loaded again
void Start(const std::string& key);  // taken at the next gameplay frame; ignored while one runs
void GiveUp();                       // back to the save now
}  // namespace fixes::rematch
