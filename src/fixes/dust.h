#pragma once
// Dust frozen in the air: after he takes off from Death where no waypoint of his wander filter is near Death, he holds
// his take-off pose in mid-air until Death rides into range of one (seconds, or for as long as Death stands there).
// DS2Fix holds him on Death there (his DefaultBehavior points at the idle behavior he is in until a waypoint is in
// range) and sends him back to Death after 1 s if he is in the air without a target anyway. See dust.cpp; decision in src/dustlogic.h.
namespace fixes::dust {
void Install();
// Always on; off only for comparisons in test sessions (dev sw=dust=0; not saved).
bool Enabled();
void SetEnabled(bool on);
// Times Dust was sent back to Death this session (checks).
unsigned Sends();
// Take-offs undone (put back on Death, the fallback) this session (checks).
unsigned Keeps();
// Times he was held on Death this session (checks).
unsigned Holds();
}  // namespace fixes::dust
