#pragma once

namespace fixes::splitstore {
// Soul Splitter split: Death's data copied into the game's player record after the split, not once per
// soul inside it. Always on.
void Install();
// Probe: Soul Splitter splits seen so far (splitApart calls; game thread).
int Splits();
}  // namespace fixes::splitstore
