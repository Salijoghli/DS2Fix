#pragma once
// "Hide head piece" ([Appearance] HideHeadPiece, fixes/appearance.cpp): which of Death's mesh parts are the head piece
// some shoulder armours put on his head (the Abyssal shoulders' horns). Pure logic, unit tested in
// tests/test_appearance.cpp.
//
// An armor piece is merged into Death's visual (SkinMeshVisual::merge 0x1408DBEDC): each mesh sub-visual of the piece's
// visual is cloned into Death's, the clone gets the piece's merge slot Name at +0x10 ("Shoulder" for every shoulder
// piece) and keeps the node it is attached to at +0x148 (static / skin / cloth mesh alike; set from the merge's attach
// name when it has one). abyssala01_shoulder is two such parts: the pauldron on Bone_Shoulder_L and the horns on
// Bone_Head. A head piece = a part of the shoulder slot attached to Death's head bone; the rest of the piece stays.

#include <cstdint>
#include <string_view>

#include "gearlist.h"

namespace headpiece {
inline constexpr std::string_view kSlot = "Shoulder";                 // the shoulder pieces' merge slot
inline constexpr std::string_view kHeadBones[] = {"Bone_Head"};       // Death's head bone(s)

constexpr char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
constexpr bool SameText(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (Lower(a[i]) != Lower(b[i])) return false;
    return true;
}

// A merge slot / node Name: its text when the game's name table has it (compared without case), else its hash
// against the exact spelling.
constexpr bool NameIs(uint64_t hash, const char* text, std::string_view want) {
    if (text) return SameText(text, want);
    return hash != 0 && hash == gearlist::NameHash(want);
}

constexpr bool IsShoulderSlot(uint64_t slotHash, const char* slotText) { return NameIs(slotHash, slotText, kSlot); }

constexpr bool IsHeadBone(uint64_t boneHash, const char* boneText) {
    for (auto b : kHeadBones)
        if (NameIs(boneHash, boneText, b)) return true;
    return false;
}

// A mesh part of Death's visual is a head piece: merged from a shoulder piece and attached to his head.
constexpr bool IsHeadPiece(bool isMesh, uint64_t slotHash, const char* slotText, uint64_t boneHash,
                           const char* boneText) {
    return isMesh && IsShoulderSlot(slotHash, slotText) && IsHeadBone(boneHash, boneText);
}

// What the per-frame pass does with one head piece.
enum class Act { None, TakeOut, PutBack };
// hide: the setting is on. inScene: the part is drawn now. ours: DS2Fix took it out (and hasn't put it back).
// siblingScene: another part of the same visual is drawn, so there is a scene to put it back into (none while photo
// mode hides Death, or while the game has him out of every scene). photoHide: photo mode's hide is on.
constexpr Act Decide(bool hide, bool inScene, bool ours, bool siblingScene, bool photoHide) {
    if (hide) return inScene ? Act::TakeOut : Act::None;
    if (ours && !inScene && siblingScene && !photoHide) return Act::PutBack;
    return Act::None;
}
}  // namespace headpiece
