#pragma once

namespace fixes::splitstore {
// Soul Splitter split: Death's data copied into the game's player record once per split, not once per soul.
void Install();
// F2 Dev > Testing switch (on by default; goes once confirmed).
bool Enabled();
void SetEnabled(bool on);
}  // namespace fixes::splitstore
