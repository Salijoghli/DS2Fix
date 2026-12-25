#pragma once
#include <cstdint>
#include <string>

namespace fixes::appearance {
// Armor and weapon appearance override ("transmog"): per slot (shoulders, chest, gloves, boots, primary and secondary
// weapon), Death shows the look of another armor family / weapon of the same class ([Appearance] in DS2Fix.ini, the
// General tab's Appearance section) while the equipped piece and its stats stay as they are. See appearance.cpp.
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

// For the in-game check. Game thread only.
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
// The world attachment map of obj's world: up to `cap` {child, parent} pairs into out; -1 if it can't be read. Test
// probes (dusttest: Dust perched on Death). Game thread.
int AttachmentPairs(void* obj, void* (*out)[2], int cap);

// Photo mode (menu/photomode.cpp): hide Death. Every body of his: the player character and, while Soul Splitter has
// him split, the other soul and his stone body too (the split's DeathSplitter, effecthidelogic.h deathbodies). Of each,
// the mesh parts of his visual (its static / skin / cloth sub-visuals, which is how the inventory preview takes him,
// and those further down under sub-visuals that are no mesh themselves), those of every item of his inventory with a
// visual (equipped weapons, gear such as Redemption's pistols in their holsters), those of the objects hanging on his
// bodies (the world's attachment manager; split, also what they hang on: Soul Splitter's reaper figure) and those of
// `heldGun` (the pickup gun in his hands, fixes::gun::HeldGun; nullptr = none) are taken out of the scene they are
// drawn in (Scene::remove; a reference is held on each) and later put back into that same scene (Scene::add). With `effects`, the effects played
// on those visuals (Deathgrip's and Voidwalker's hand effects, weapon trails and glows, item ambient effects: the
// visuals' effect sets) are kept from being drawn too (their render proxy's not-drawn byte, the game's own; only the
// ones DS2Fix set are cleared again). His horse, Dust (unless perched on him) and world effects stay. SetDeathHidden(true) is called every
// frame while hidden: a part the game put back, or a new one, is taken out again (an effect started or shown again
// likewise); false when Death's visual or the scene calls are not there. SetDeathHidden(false) (or true without
// `effects`, for the effects) puts everything back; pass the same heldGun. Game thread.
bool SetDeathHidden(bool hidden, void* heldGun = nullptr, bool effects = true);
struct HideState {
    bool available = false;  // the scene calls were found
    int bodyParts = 0, weaponParts = 0, gunParts = 0;  // out of their scene now
    int itemParts = 0;       // of his other items (gear: Redemption's pistols, ...)
    int items = 0;           // inventory items whose visual had parts taken out (weapons and the rest)
    int attachedParts = 0;   // of objects hanging on his bodies (Soul Splitter's reaper figure, a carried object)
    int attached = 0;        // objects hanging on his bodies (and, split, what they hang on)
    unsigned walkFaults = 0; // guarded faults while looking through his visuals since the hide started (0 = none)
    bool split = false;      // Soul Splitter had him split at the last hide
    int bodies = 0;          // his bodies at the last hide (1; 3 while split: the souls and his stone body)
    int bodyRole[5] = {};    // deathbodies::Role of each (0 = the body in control)
    int partsOf[5] = {};     // mesh parts out per body (all kinds; the held gun's count with the body in control)
    int drawn = 0;           // of those, in a scene again right now (read back; 0 = none drawn)
    unsigned retaken = 0;    // parts the game had put back and were taken out again (counts up)
    int restoredParts = 0;   // parts the last SetDeathHidden(false) handled
    int restored = 0, gone = 0;  // put back / dropped by the game meanwhile
    int backInOwnScene = 0;  // of the restored ones, in the scene they were taken from right now
    // Effects: hidden now (of those, on Death's own visual; the rest on his weapons / held gun), of those drawn right now
    // (read back; 0 = none), shown again by the game and hidden again (counts up), and at the last put-back: cleared /
    // not found any more (dropped by the game, or already shown).
    bool effectsAvailable = false;
    int effects = 0, effectsBody = 0, effectsDrawn = 0;
    unsigned effectsRetaken = 0;
    int effectsRestored = 0, effectsGone = 0;
};
HideState GetHideState();  // game thread
// Hide head piece ([Appearance] HideHeadPiece, headpiecelogic.h): the part a shoulder piece puts on Death's head (the
// Abyssal horns) is kept out of the scene on every body of his, the rest of the piece stays. For the in-game check
//: a fresh read of his bodies now. Game thread.
struct HeadPieceState {
    bool available = false;  // the scene calls were found
    bool on = false;         // the setting
    int bodies = 0;          // Death's bodies with a visual (3 while split)
    int parts = 0, drawn = 0;            // head pieces on them, of those in a scene (drawn)
    int shoulder = 0, shoulderDrawn = 0; // the other parts of the shoulder pieces (the pauldron), of those drawn
    int ours = 0;            // head pieces DS2Fix took out
    unsigned taken = 0, retaken = 0, putBack = 0, faults = 0;  // counts since startup
};
HeadPieceState GetHeadPieceState();
// The mesh parts of the visual of the body in control: "<slot>/<node>/<mesh> drawn|out" per part, "; "-separated
// (shoulderOnly: merge slot Shoulder only). Game thread.
std::string DescribeParts(bool shoulderOnly);

// The effects played on Death now (his visual, equipped weapons; -1: not available / no player) and how many of them
// are kept from being drawn (by DS2Fix or the game). Game thread.
int DeathEffects(int& hidden);
// The piece Death wears in a slot (appearancelist::kSlots order: shoulders, chest, gloves, boots, primary, secondary), as of the
// last scan. Game thread, dev commands only.
void* WornItem(int slot);
// The slot an equippable item goes in (same order; -1 = another one, or no such item).
int SlotOf(void* item);
}  // namespace fixes::appearance
