#pragma once
// Probe for "Hide head piece" ([Appearance] HideHeadPiece, fixes/appearance.cpp, headpiecelogic.h). Inactive unless
// the flag file DS2Fix_headpiecetest is in the game folder at launch: then it deletes the flag file and, once Death has
// been in gameplay for 2 s (plus "delay=<s>"), logs "HeadPieceTest:" lines. Settings go through in-memory overrides
// only (DS2Fix.ini is never written); the save is never written.
//   parts    the mesh parts of Death's visual: merge slot / attached node / mesh, drawn or not
//   sweep    (sweep=1) AnyLook on, every shoulder look in turn (appearancelist.h), with the setting off: how many head
//            pieces each look puts on Death and where they hang ("look <label>: N head part(s)"; summary "looks with a
//            head piece: ...")
//   Abyssal  Shoulders = Abyssal, setting off: the head piece is there and drawn ("SHOT abyssal_off"); on: it is out
//            of the scene and the rest of the shoulder piece is drawn ("SHOT abyssal_on")
//   look     on: Shoulders = Crow (no head piece; "SHOT crow_on"), back to Abyssal: the new head piece goes out too
//            ("SHOT abyssal_back_on")
//   photo    photo mode's hide and put-back of Death (appearance::SetDeathHidden) leave the head piece out
//   live     off: the head piece is drawn again ("SHOT abyssal_off_live"); on again: out
//   catalog  (catalog=1) Appearance... opens the inventory's catalog: on, the 3D Death has no head piece in his scene
//            ("SHOT catalog_on"); off: it is there ("SHOT catalog_off"); on again ("SHOT catalog_on2"). The inventory
//            is left open (the session closes it).
// Then "HeadPieceTest: RESULT PASS|FAIL|SKIP ...". quick=1 (regression suite): parts, Abyssal and live only, the
// overrides dropped at the end. watch=1: afterwards Shoulders = Abyssal and the setting on stay (memory), and every
// 0.5 s the state of Death's bodies is read: "HeadPieceTest: watch: <bodies> bod(ies), head parts <n> (<drawn> drawn),
// other shoulder parts ..." on every change, "watch: head piece drawn for 1 s (FAILED)" when one stays drawn with the
// setting on (a split, a map load, the inventory, a new look: the session drives them). Flag file content (optional,
// one per line or ';'-separated): "delay=<0-3600>", "sweep=1", "catalog=1", "quick=1", "watch=1".
#include <string>

namespace headpiecetest {
// After fixes::appearance. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace headpiecetest
