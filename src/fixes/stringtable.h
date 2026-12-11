#pragma once

namespace fixes::stringtable {
// The game's interned-string table rebuilt with more buckets (stringtablelogic.h): fewer nodes visited per lookup,
// everywhere the game copies or releases a name (the Soul Splitter split copies Death's whole inventory).
void Install();
}  // namespace fixes::stringtable
