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
}  // namespace fixes::animwindow
