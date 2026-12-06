#pragma once
// Photo mode's "hide Death", effects part (fixes/appearance.cpp): the decisions per effect of Death's, pure so they are
// unit tested (tests/test_appearance.cpp).
//
// An effect the game plays on a visual (a particle system: Voidwalker's and Deathgrip's hand effects, weapon trails and
// glows, item ambient effects) is listed in the visual's effect set as a weak handle; the effect's render proxy has a
// "not drawn" byte, the one the game's own fade sets for all effects of a visual. DS2Fix sets that byte while Death is
// hidden and remembers which ones it set, so only those are cleared again.
#include <cstdint>
#include <cstring>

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

// Where the mesh parts are under a visual (a body's visual, an item's visual). Depth 0 is that visual, 1 its own
// sub-visuals (what the hide always looked at), deeper ones the sub-visuals of sub-visuals that are no mesh themselves
// (a visual holding two pistol meshes). A mesh visual is taken as a whole and never looked into: its +0x28 is no
// sub-visual list (read as one, it gave 0xFFFFFFFFFFFFFFFF pointers and a fault that stopped the whole walk after the
// first part, 2026-12-05 test: 1 part hidden instead of 19). Below depth 1 a pointer must look like an object, and a
// list read below the top visual may have at most kMaxDeepList entries.
namespace meshwalk {
constexpr int kMaxDepth = 4;
constexpr int kMaxTopList = 256, kMaxDeepList = 64;
enum class Step { Take, Descend, Skip };
// looksLikeObject is only asked for below depth 1 (pass true otherwise).
constexpr Step Decide(bool isMesh, bool looksLikeObject, int depth) {
    if (depth >= 2 && !looksLikeObject) return Step::Skip;
    if (isMesh) return Step::Take;
    return depth < kMaxDepth ? Step::Descend : Step::Skip;
}
// How many entries of a visual's sub-visual list at `depth` (its count n) are looked at; 0 = not a list.
constexpr int ListCount(int n, int depth) {
    if (n <= 0) return 0;
    if (depth == 0) return n < kMaxTopList ? n : kMaxTopList;
    return n <= kMaxDeepList ? n : 0;
}
}  // namespace meshwalk

// Objects attached to Death (the world's attachment manager: a map child -> parent, filled by WorldObject
// attachToObject 0x14095F07C): what hangs on his bodies is hidden with them, and what hangs on that in turn. While
// split, also what the bodies hang on (only then: on the horse Death hangs on Despair, who stays). Soul Splitter's
// reaper figure between the souls stayed drawn while only the bodies' own visuals and items were hidden.
namespace attachwalk {
constexpr int kMaxOut = 32;
constexpr int kRounds = 4;  // levels of objects hanging on objects

template <class P>
constexpr bool In(const P* list, int n, P p) {
    for (int i = 0; i < n; ++i)
        if (list[i] == p) return true;
    return false;
}

// pairs: n entries of {child, parent}, flat (pairs[2 * i] the child, pairs[2 * i + 1] the object it hangs on). bodies:
// nb. Fills out (at most kMaxOut, no bodies, each once); returns the count.
template <class P>
constexpr int Collect(const P* pairs, int n, const P* bodies, int nb, bool split, P (&out)[kMaxOut]) {
    int m = 0;
    for (int round = 0; round < kRounds; ++round) {
        int before = m;
        for (int i = 0; i < n && m < kMaxOut; ++i) {
            P child = pairs[2 * i], parent = pairs[2 * i + 1];
            if (!child || !parent || In(bodies, nb, child) || In(out, m, child)) continue;
            if (In(bodies, nb, parent) || In(out, before, parent)) out[m++] = child;
        }
        if (m == before) break;
    }
    if (split)
        for (int i = 0; i < n && m < kMaxOut; ++i) {
            P child = pairs[2 * i], parent = pairs[2 * i + 1];
            if (parent && In(bodies, nb, child) && !In(bodies, nb, parent) && !In(out, m, parent)) out[m++] = parent;
        }
    return m;
}
}  // namespace attachwalk

// Reading an MSVC std::map in game memory (the world's component map, the attachment manager's map). The map object
// holds its head node pointer at +0 (+8: the size); the head's +8 is the root. Nodes: left +0, parent +8, right +0x10,
// isnil byte +0x19 (the head and the leaves' children are nil), key +0x20, value from +0x28. 090fedf read the map
// object's +8 (the size, 0x25) as the root: a fault every frame. Plain reads: the caller guards them (SEH).
namespace stdmap {
constexpr int kLeft = 0, kRoot = 8, kRight = 0x10, kIsNil = 0x19, kKey = 0x20, kValue = 0x28;

template <class T>
T Read(const void* p, int off) {
    T v;
    std::memcpy(&v, static_cast<const char*>(p) + off, sizeof v);
    return v;
}
// A node pointer that can be one (heap address, 8-aligned); anything else ends a walk as if it were nil.
inline bool Plausible(const void* p) {
    auto v = reinterpret_cast<uintptr_t>(p);
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !(v & 7);
}
inline bool IsNil(const void* node) { return !Plausible(node) || Read<uint8_t>(node, kIsNil) != 0; }
inline const void* Head(const void* map) {
    auto h = Read<const void*>(map, 0);
    return Plausible(h) ? h : nullptr;
}

// The node with `key` (keys compared unsigned, as the game's lookups do), nullptr if none.
inline const void* Find(const void* map, uint64_t key) {
    const void* head = Head(map);
    if (!head) return nullptr;
    const void* best = nullptr;
    const void* node = Read<const void*>(head, kRoot);
    for (int g = 0; g < 64 && !IsNil(node); ++g) {
        if (Read<uint64_t>(node, kKey) < key) {
            node = Read<const void*>(node, kRight);
        } else {
            best = node;
            node = Read<const void*>(node, kLeft);
        }
    }
    return best && Read<uint64_t>(best, kKey) == key ? best : nullptr;
}

// Calls fn(node) for every node in key order, at most `cap`; returns how many.
template <class Fn>
int ForEach(const void* map, int cap, Fn&& fn) {
    const void* head = Head(map);
    if (!head) return 0;
    const void* stack[64];
    int sp = 0, n = 0, guard = 0;
    const void* node = Read<const void*>(head, kRoot);
    while ((!IsNil(node) || sp) && n < cap && ++guard < 4 * cap + 64) {
        if (!IsNil(node)) {
            if (sp >= 64) break;
            stack[sp++] = node;
            node = Read<const void*>(node, kLeft);
        } else {
            node = stack[--sp];
            fn(node);
            ++n;
            node = Read<const void*>(node, kRight);
        }
    }
    return n;
}
}  // namespace stdmap
