#pragma once

namespace fixes::stringtable {
// The game's interned-string table rebuilt with more buckets (stringtablelogic.h): fewer nodes visited per lookup,
// everywhere the game copies or releases a name (the Soul Splitter split copies Death's whole inventory).
void Install();
// F2 Dev > Testing switch (on by default; goes once confirmed). Off: the table goes back to the game's 3,001 buckets.
bool Enabled();
void SetEnabled(bool on);
}  // namespace fixes::stringtable
