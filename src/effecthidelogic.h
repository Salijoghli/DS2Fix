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
