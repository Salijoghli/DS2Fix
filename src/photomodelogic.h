#pragma once
// Photo mode's states (src/menu/photomode.cpp), pure so they are unit tested (tests/test_photomode.cpp).
namespace photomodelogic {
// Idle; Entering: the row was chosen, waiting for gameplay; Active: up; Releasing: left, waiting for Esc / Enter / pad
// A / B to be up; Reopen: pressing Esc until the pause menu is open again.
enum class St { Idle, Entering, Active, Releasing, Reopen };

// The pause menu's Photo mode row is offered (and a request from it taken) while idle and while reopening: the pause
// menu photo mode opens again on leaving is built (ShowDialog) a few ms before the reopen wait sees the game paused and
// goes back to idle, and the row was left out of exactly that menu (live_1205b: 14:17:09.693 built, 14:17:09.701 idle).
constexpr bool RowOffered(St s) { return s == St::Idle || s == St::Reopen; }

// Reopen with the row chosen meanwhile: the reopen wait ends (the menu was open) and the request is taken as idle.
constexpr bool EndReopen(bool paused, bool tapped, bool requested) { return requested || (paused && tapped); }
}  // namespace photomodelogic
