#pragma once
// Hold to drop for every pickup gun (gun.cpp): a keyboard / mouse interact press made with a pickup gun in hand is
// hidden from the game from its first frame. The player's context manager is run once for it (as the game's interact
// handler would: open a chest, pick up an item, pull a lever, talk); a press it used is hidden whole and never drops
// the gun. Otherwise the press reaches the game only once it has been held for the hold time, and the game's own
// transition drops the gun. A tap with nothing to use does nothing (the gun stays). This doesn't depend on the gun's
// move state routing the press through the interact handler (the Earth DLC gun, demon_gun/demon_gun_dlc, drops on
// the raw press, so the handler hooks never saw it). Pure logic, unit tested (tests/test_gunpress.cpp).

#include <string_view>

namespace gunpress {
// A pickup gun's class (item class name "package/name"): the DLC demon guns (demon_gun/...) drop on the raw interact
// press, so their press is held back from its start; the other guns (angel_gun/... and any other "gun" class) drop
// through the move state's interact handler, where the drop is held back. Anything else (no class, or an object that
// isn't a gun) is Unknown.
enum class Kind { Unknown, RawDrop, Handler };
inline Kind Classify(std::string_view cls) {
    if (cls.empty()) return Kind::Unknown;
    if (cls.substr(0, 10) == "demon_gun/") return Kind::RawDrop;
    // A player gear gun (gear_gun/..., Redemption) is never the gun in hand (input context 6).
    if (cls.substr(0, 9) == "gear_gun/") return Kind::Unknown;
    return cls.find("gun") != std::string_view::npos ? Kind::Handler : Kind::Unknown;
}

// What the game sees of the interact key for such a press right now.
enum class Show { Up, Down };

inline Show Answer(double heldMs, int holdMs, bool used) {
    if (used) return Show::Up;                  // the context manager used it: never a drop
    if (holdMs <= 0) return Show::Down;         // no hold time: the game's own behaviour
    return heldMs >= holdMs ? Show::Down : Show::Up;
}

// A release before the hold time that nothing used: a tap, the gun stays.
inline bool KeptOnRelease(double heldMs, int holdMs, bool used) { return !used && holdMs > 0 && heldMs < holdMs; }
}  // namespace gunpress
