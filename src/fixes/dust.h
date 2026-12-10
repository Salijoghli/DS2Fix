#pragma once
// Dust frozen in the air: after he takes off from Death where no waypoint of his wander filter is near Death, he holds
// his take-off pose in mid-air until Death rides into range of one (seconds, or for as long as Death stands there).
// DS2Fix sends him back to Death (his own forceIdleOnPlayer) after 1 s of that. See dust.cpp; decision in
// src/dustlogic.h.
namespace fixes::dust {
void Install();
// F2 Testing switch until the user has confirmed it (on by default; not saved).
bool Enabled();
void SetEnabled(bool on);
// Times Dust was sent back to Death this session (checks).
unsigned Sends();
}  // namespace fixes::dust
