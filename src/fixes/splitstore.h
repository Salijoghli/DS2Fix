#pragma once

namespace fixes::splitstore {
// Soul Splitter split: Death's data copied into the game's player record after the split (or once per split), not
// once per soul inside it.
void Install();
// F2 Dev > Testing switch (on by default; goes once confirmed).
bool Enabled();
void SetEnabled(bool on);
// F2 Dev > Testing switch "stored after the split" (on by default; goes once confirmed).
bool DeferEnabled();
void SetDeferEnabled(bool on);
// Probe: Soul Splitter splits seen so far (splitApart calls; game thread).
int Splits();
}  // namespace fixes::splitstore
