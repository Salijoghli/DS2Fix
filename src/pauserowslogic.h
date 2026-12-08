#pragma once
// Pause menu rows (menu/native.cpp): which opening of the pause menu a drawn genericselection movie belongs to.
// DS2Fix remembers the movie it gave its rows to (g_pauseRoot) by address, but the game makes a new movie for every
// opening and the UI arena often hands it the address of the last one (2026-12-08, regression suite: PauseTest opening
// 7). When the game's calls into the movie reach DS2Fix, its SetButtonCount forgets the old opening; when they don't
// (the 2026-12-02 "calls hidden" case) nothing did, so the rows-at-draw fallback took the new movie for the opening
// that already had DS2Fix's rows and never added them. So the opening is told by a marker DS2Fix sets inside the movie
// itself with its rows (_root.ds2fixPauseRows): a new movie never has it, whatever its address.
// Pure; unit-tested in tests/test_pauserows.cpp.

namespace pauserows {

// A drawn movie at the remembered pause movie's address: the same opening only when it carries the marker; otherwise
// it is a new movie at a reused address and the remembered opening (its rows) is forgotten.
inline bool SameOpening(bool atPauseRoot, bool marked) { return atPauseRoot && marked; }

// The rows-at-draw fallback adds DS2Fix's rows once per movie: when this movie has no marker, its list has rows and
// one of them is the game's Quit row (the pause menu, not another list dialog).
inline bool AddLate(bool marked, int count, bool hasQuit) { return !marked && count > 0 && count < 64 && hasQuit; }

}  // namespace pauserows
