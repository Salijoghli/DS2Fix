#pragma once
#include <cstdint>

namespace fixes::appearance {
// Armor and weapon appearance override ("transmog"): per slot (shoulders, chest, gloves, boots, primary and secondary
// weapon), Death shows the look of another armor family / weapon of the same class ([Appearance] in DS2Fix.ini, the
// Interface tab's Appearance section) while the equipped piece and its stats stay as they are. See appearance.cpp.
void Install();
void Reload();  // re-read [Appearance] (menu); the game thread re-applies the looks at its next frame

// Menu helpers. A choice is offered when it is "Default" or, unless [Appearance] AnyLook is on, a look of an item the
// player has in the inventory now (equipped or in the bag); weapon looks only of the equipped weapon's class. The
// menus always show the current value too. Any thread.
bool ChoiceAvailable(const wchar_t* key, const wchar_t* choice);
// Short text for the menu row: what is equipped in the slot (empty before a save is loaded). Any thread.
const char* StatusShoulders();
const char* StatusChest();
const char* StatusGloves();
const char* StatusBoots();
const char* StatusPrimary();
const char* StatusSecondary();

// For the in-game check (appearancetest.cpp). Game thread only.
struct SlotState {
    void* item = nullptr;      // the equipped piece (nullptr: nothing equipped in the slot / no player)
    void* desc = nullptr;      // its description
    void* visual = nullptr;    // its visual object ([item+0xE8])
    void* modifiers = nullptr; // its modifier array and count (its stats)
    int modifierCount = 0;
    int loadState = -1;        // [item+0x370]: 0 not loaded, 1 streaming, 2 loaded, 3 waiting
    int mergeState = -1;       // [item+0x3C8]: 0 not merged into Death, else merged / attached
    uint64_t ownVisual = 0;    // Name hash of the description's Visual
    uint64_t shownVisual = 0;  // Name hash the current visual was created from (ownVisual unless overridden)
    int ownLook = -1, shownLook = -1;  // appearancelist::kLooks index of those (-1 unknown)
    bool pending = false;      // a re-load DS2Fix started is still running
    int showState = -1;        // [item+0x36C]: 0 hidden, 1 in hand, 2 stowed
    int stowNodes = 0;         // weapons: StowInfo root nodes of the description
    int stowNodesPlaced = 0;   //   of those, found in Death's node tree under the parent the show state wants
    char name[96] = {};        // the piece's display name
};
bool Inspect(int slot, SlotState& out);
// Slot and own look (appearancelist::kLooks index, -1 unknown) of an item in the player's inventory; -1 if it isn't an
// armor piece / weapon there. Game thread.
int ItemSlot(void* item, int& ownLook);
// Own look of the item equipped in a slot (-1: nothing / unknown), as of the last inventory scan. Any thread.
int EquippedLook(int slot);
// The look wanted for a slot (appearancelist::kLooks index, -1 = the piece's own look).
int Wanted(int slot);
// Whether the player holds an item (equipped or in the bag) with look `look` for `slot`, as of the last inventory scan.
// Any thread.
bool Owned(int slot, int look);
// Whether [Appearance] AnyLook is on (the menus and the catalog offer looks of items the player doesn't hold). Any thread.
bool AnyLook();
// The loaded visual asset for a Visual name hash in the piece's zone (nullptr: not loaded / unknown). Game thread.
void* AssetFor(void* item, uint64_t visualHash);
// The inventory's 3D Death (the menu's PaperDoll showing the player's visual): how many mesh parts (static / skin /
// cloth sub-visuals) Death's visual has and how many of them are in the preview's scene, i.e. drawn there. false: no
// preview of Death is open (or the preview hooks aren't installed). Game thread.
bool PreviewParts(int& parts, int& inPreview);
}  // namespace fixes::appearance
