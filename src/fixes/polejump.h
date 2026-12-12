#pragma once
// Pole jump help: on a pole, Jump with the stick at rest jumps off backwards (away from the pole), and stick away from
// the pole + Jump jumps off anywhere on the pole instead of climbing. See polejump.cpp; decision in
// src/polejumplogic.h.
namespace fixes::polejump {
void Install();
// F2 Testing switches until the user has confirmed them (on by default; not saved). A = stick away + Jump is not
// taken as a climb, B = Jump alone feeds a stick pointing away from the pole.
bool BlockEnabled();
void SetBlockEnabled(bool on);
bool FeedEnabled();
void SetFeedEnabled(bool on);
// Counts this session (checks): Jump presses on a pole, presses that fed the away stick, frames the climb was blocked.
int LeadMs();       // dev: how long before the Jump press the stick may leave rest (stick away + Jump)
void SetLeadMs(int ms);
unsigned Presses();
unsigned Feeds();
unsigned Blocks();
}  // namespace fixes::polejump
