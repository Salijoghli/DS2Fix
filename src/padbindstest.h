#pragma once
// Probe for the controller items of the regression suite (docs/regression.md): the lock-on toggle ([Controls]
// LockOnToggle, fixes/accessinput.cpp), DS2Fix's gear stepping buttons ([Gear] ControllerNext / ControllerPrev,
// fixes/gearscroll.cpp) moved through the Controller tab's path (padbinds::Assign) and controller remapping ([Controller],
// fixes/padbinds.cpp: an action put on another button in the game's own pad map). Driven by the virtual pad
// (input::SetFakePad): needs DS2Fix_padtest at launch (the game looks for pads only at startup).
// Inactive unless the flag file DS2Fix_padbindstest is in the game folder at launch: then it deletes the flag file and,
// "delay=<s>" (wall time from the first gameplay frame, default 3; then in gameplay), runs:
//   wake     a right stick nudge: the game must take the pad (input::PadUsedLast), else SKIP (no virtual pad)
//   lockon   baseline (toggle off): LT held 1.2 s puts the gameplay camera in its focus (lock-on) state, letting go ends
//            it within 1 s (if LT gives no focus here at all: lockon SKIP). Toggle on (in-memory override): a tap of LT
//            must keep the focus camera 1 s after the release; a second tap must end it within 1 s
//   gear     gear buttons off (padbinds::SetGear, the Controller tab's switch): D-pad right must reach the game as its
//            potion button (the controller state's GEAR_RIGHT byte; takes a wrath potion if there is one and wrath is
//            missing) and step no gear; on: gear stepping on D-pad right / left, hidden from the game; D-pad right steps the gear (active radial slot / Soul Splitter selection changes; if not: gear
//            SKIP, fewer than two gear). The "DS2Fix: next gear" row put on D-pad down with padbinds::Assign (what the
//            Controller tab does): gearscroll's next button must be D-pad down, and D-pad down must step the gear;
//            off again: every action back on the game's button
//   hold     gear with LB held (padbinds::SetGear Hold, the tab's "LB + D-pad"), both potion buttons: LB held + D-pad
//            right / left step the gear and the game never sees a potion button; alone they reach the game and step
//            nothing; LB let go first, LB and D-pad pressed together: a step, no potion; D-pad down before LB: the game's
//            press, no step; LB alone reaches the game; the first gear again at the end
//   remap    baseline: A makes Death jump (his height rises 40+ units within 0.8 s; if not: remap SKIP). Remapping on
//            (in-memory override) and Jump put on Y with padbinds::Assign: the game's pad map must hold Y in the jump
//            slot (padbinds::SlotNow) and Power attack on A (the swap); Y must make Death jump
//   Afterwards [Controller] and [Gear] get their values from before back (DS2Fix.ini as it was), the overrides are
//   dropped and the game's pad map must hold the jump slot's button from before again.
// Each check logs "PadBindsTest: <part>: ... ok|FAILED"; "PadBindsTest: RESULT PASS|FAIL|SKIP ..." (SKIP only when no
// part could run). Options (flag file, any order): "delay=<0-3600>", "timeout=<30-3600>" (default 900, from the launch).
// Keyboard checks don't belong in the same stretch (the pad is the game's active device afterwards).
#include <string>

namespace padbindstest {
// After padbinds, gearscroll and accessinput. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace padbindstest
