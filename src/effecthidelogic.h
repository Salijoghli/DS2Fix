#pragma once
// Photo mode's "hide Death", effects part (fixes/appearance.cpp): the decisions per effect of Death's, pure so they are
// unit tested (tests/test_appearance.cpp).
//
// An effect the game plays on a visual (a particle system: Voidwalker's and Deathgrip's hand effects, weapon trails and
// glows, item ambient effects) is listed in the visual's effect set as a weak handle; the effect's render proxy has a
// "not drawn" byte, the one the game's own fade sets for all effects of a visual. DS2Fix sets that byte while Death is
// hidden and remembers which ones it set, so only those are cleared again.
#include <cstdint>

namespace effecthide {
// The effect set's weak handle {block, serial}: alive while the block's word at +8 holds serial << 2 (the game's check).
constexpr bool HandleLive(uint32_t blockWord, uint32_t serial) { return (blockWord >> 2) == serial; }

enum class OnHide {
    Take,    // not hidden, not DS2Fix's yet: set the byte and remember the effect
    Retake,  // DS2Fix's, but the game cleared the byte meanwhile: set it again
    Keep,    // DS2Fix's and still hidden: nothing
    Leave,   // the game hid it itself (not DS2Fix's): leave it, never cleared by DS2Fix
};
// recorded: DS2Fix set this effect's byte before; hidden: the byte now.
constexpr OnHide Decide(bool recorded, bool hidden) {
    if (recorded) return hidden ? OnHide::Keep : OnHide::Retake;
    return hidden ? OnHide::Leave : OnHide::Take;
}

// Putting back: only effects DS2Fix hid whose byte is still set are cleared (a cleared byte is already shown; an effect
// DS2Fix never hid keeps whatever the game set).
constexpr bool Restore(bool recorded, bool hidden) { return recorded && hidden; }
}  // namespace effecthide

// Photo mode's "hide Death", bodies part: which bodies are Death's. Normally one, the player character. Soul Splitter
// (reverse engineered, Darksiders2.exe Steam v1.0): every player body's +0xE18 points to the player data the split
// bodies share with Death (copied onto each clone when it is spawned, 0x1406DA3C8); that data's +0x18 is the
// DeathSplitter (the game's own getter 0x1406DA3AC) and its +0x11 is set while split (splitApart 0x1404EFA08, cleared at
// the rejoin 0x1406DD0AE). The DeathSplitter holds Death himself at +0x78 (script getDeath), his stone body at +0x18
// (getStoneForm: Death himself, turned to stone while split) and the two souls at +0x20 / +0x28 (getOtherForm returns
// one for the other); the body in control is one of the souls.
namespace deathbodies {
constexpr int kMax = 5;
// The DeathSplitter's body slots, in this order.
constexpr int kSlotOffsets[4] = {0x78, 0x18, 0x20, 0x28};
enum Role { kInControl = 0, kDeath = 1, kOtherSoul = 2 };

// The bodies to hide: the body in control first, then (only while split) the splitter's, each once, nulls skipped.
// slots: the four values at kSlotOffsets. Returns the count; role[i] says what out[i] is.
template <class P>
constexpr int Collect(P player, bool split, const P* slots, P (&out)[kMax], int (&role)[kMax]) {
    int n = 0;
    auto add = [&](P p, int r) {
        if (!p || n >= kMax) return;
        for (int i = 0; i < n; ++i)
            if (out[i] == p) return;
        out[n] = p;
        role[n] = r;
        ++n;
    };
    add(player, kInControl);
    if (split) {
        add(slots[0], kDeath);  // Death himself (the stone body while split)
        add(slots[1], kDeath);
        add(slots[2], kOtherSoul);
        add(slots[3], kOtherSoul);
    }
    return n;
}

constexpr const char* RoleName(int role) {
    return role == kInControl ? "the body in control" : role == kDeath ? "Death's stone body" : "the other soul";
}
}  // namespace deathbodies
