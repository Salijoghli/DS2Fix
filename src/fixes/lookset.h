#pragma once
#include <string>

// Look sets: up to five saved looks for Death's armor and weapons (fixes/appearance.h). They are tiles in the inventory's looks (All looks,
// appearancemenu.cpp), and a key or the Wrath button + D-pad goes from one to the next while playing. See lookset.cpp.
namespace fixes::lookset {
void Install();  // after appearance
void Reload();   // re-reads [LookSets]

// The tiles of the looks page of `slot`, game thread: every item's own look, the saved sets, the unsaved look, "Save look".
constexpr int kSaveTile = -1, kMaxTiles = 8;
struct Tile {
    int choice = 0;  // looksetlogic.h, or kSaveTile
    int look = -1;   // what the slot shows with it (-1: the item's own)
    bool current = false;
    char name[32] = {}, mark[4] = {}, desc[420] = {};
};
int Tiles(int slot, Tile* out);
bool Pick(int choice);            // Accept on one; false: all five sets are used
bool CanDelete(int choice);       // a set or the unsaved look
std::string NameOf(int choice);   // "Set 2"
std::string DeleteQuestion(int choice);
void Delete(int choice);

const char* PadText(const wchar_t* choice);  // the controller row: "LB+D-pad up", with the button Wrath is on
}  // namespace fixes::lookset
