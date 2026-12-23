#pragma once
// Killed skeletons' bones no longer block Death: his character physics ignores contacts with them (see remains.cpp;
// which bodies in src/remainslogic.h). The bones keep their look and their own physics.
namespace fixes::remains {
void Install();
// F2 Testing switch until confirmed (on by default; not saved).
bool Enabled();
void SetEnabled(bool on);
// Contacts dropped this session (checks).
unsigned Passes();
}  // namespace fixes::remains
