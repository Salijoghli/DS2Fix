#pragma once
// Move windows at low frame rates: a move's transition that must happen within a few frames of its animation (e.g.
// the Deathgrip ceiling hook's release into the swing jump) is still taken when one long frame steps over that time. See animwindow.cpp; decision in src/animwindowlogic.h.
namespace fixes::animwindow {
void Install();
// F2 Testing switch until the user has confirmed it (on by default; not saved).
bool Enabled();
void SetEnabled(bool on);
// Transitions this session stepped over inside one frame (counted with the switch off too) / taken by the fix.
unsigned Crossed();
unsigned Applied();
// Test only (dev toolkit winhitch=<ms>): one long frame (a Sleep of ms) in the frame whose animation time is just
// before the hook release window [13, 15] of a window 0..15 transition (time in (0.400, 0.433)), so the next frame
// (dt clamped to 0.1 s) steps over it: the case the fix is for, made on purpose. 0 = off.
void SetTestHitch(int ms);
unsigned TestHitches();
}  // namespace fixes::animwindow
