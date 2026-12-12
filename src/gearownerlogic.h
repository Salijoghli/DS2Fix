#pragma once
// How long the gear owner gearscroll.cpp captured from the game's getActiveGear calls (the player) may be used. It is
// a raw pointer into the world: when the world goes (the end credits back to the title, a save loaded at the title, a
// load), the object is freed and a later read faulted (first-chance exceptions after the end credits; a
// crash dump when the gun fix called into the freed player while the intro scene loaded). Checked at the start of
// every frame, before anything uses it:
//  - while a load runs, the owner is put aside (not used, the game isn't asked anything);
//  - after the load it is taken back only if it is the game's player now (getPlayer): the same object survived the
//    load; anything else is dropped and the game hands the new one with its next getActiveGear call;
//  - outside loads, no player at all (the world is gone or not there yet) drops it.
// Soul Splitter's souls are other gear owners than getPlayer only for a moment (the player is the soul in control), so
// outside loads a different player doesn't drop the owner. Pure logic, unit tested (tests/test_gearowner.cpp).

namespace gearowner {
struct Watch {
    const void* parked = nullptr;  // the owner put aside while a load runs

    // The game's getPlayer is needed for this frame (not called while a load runs, nor without an owner).
    bool NeedsPlayer(const void* owner, bool loading) const { return !loading && (owner || parked); }

    // owner: the captured owner (updated in place). player: getPlayer() (only read when NeedsPlayer). True if an
    // owner was dropped.
    bool Frame(const void*& owner, bool loading, const void* player) {
        if (loading) {
            if (owner) parked = owner;  // a getActiveGear call during the load: the newer one
            owner = nullptr;
            return false;
        }
        if (parked) {
            const void* candidate = owner ? owner : parked;  // the game may have handed one already
            parked = nullptr;
            owner = candidate == player ? candidate : nullptr;
            if (!owner) return true;
        }
        if (owner && !player) {
            owner = nullptr;
            return true;
        }
        return false;
    }
};
// The owner's component list (+0x40 list, +0x48 count) is intact: no components, or a readable list. An entity being
// taken apart keeps its count with the list gone; the game's getComponent would read address 0. Its memory may also be
// overwritten already: list and count read 0x3f800000 floats (count 1065353216, 2026-12-12); a live body has about a
// dozen components, so a count past kMaxComponents is never a live list (and isn't looked up).
inline constexpr int kMaxComponents = 1024;
inline bool CountPlausible(int count) { return count <= kMaxComponents; }
inline bool ComponentsIntact(int count, bool listReadable) {
    return count <= 0 || (CountPlausible(count) && listReadable);
}
}  // namespace gearowner
