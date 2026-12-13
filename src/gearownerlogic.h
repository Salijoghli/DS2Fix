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

#include <cstddef>
#include <cstdint>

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

// Recent memory look-ups of the owner checks. VirtualQuery sizes the region it answers for by walking its pages, and
// the player sits in a heap region of 30-100+ MB that grows during a session: one look-up took 0.1-0.5 ms, and the
// owner checks ran many times a frame (the gun's input context hook, the gear ticks), so the game thread spent most
// of each frame in VirtualQuery (2026-12-13: 75-85% of its samples, 46-50 fps instead of ~70 at the cave spot, on
// DirectX 9 and Vulkan alike). A range found readable is taken as still readable for kReuseSec; the reads after the
// check stay under SEH, so a page freed in that time is a caught fault, not a crash.
struct LookupCache {
    static constexpr double kReuseSec = 0.5;
    static constexpr int kSlots = 4;  // the owner, its component fields, the component list (+1 spare)
    struct Slot {
        uintptr_t lo = 0, hi = 0;  // [lo, hi) found readable
        double at = -1;            // when
    };
    Slot slots[kSlots];
    int next = 0;

    // [p, p + n) was found readable less than kReuseSec ago.
    bool Hit(uintptr_t p, size_t n, double now) const {
        for (const Slot& s : slots)
            if (s.at >= 0 && now >= s.at && now - s.at < kReuseSec && p >= s.lo && p + n <= s.hi) return true;
        return false;
    }
    // [p, p + n) was just found readable (only readable answers are kept).
    void Store(uintptr_t p, size_t n, double now) {
        for (Slot& s : slots)
            if (s.lo == p && s.hi == p + n) {
                s.at = now;
                return;
            }
        slots[next] = Slot{p, p + n, now};
        next = (next + 1) % kSlots;
    }
};
}  // namespace gearowner
