#pragma once
// When an equipped piece that shows the wrong look is loaded again (fixes/appearance.cpp). A look that took is put back
// whenever the game made the piece's own visual again (a trip to another area does); one that doesn't take is tried a
// few times, further and further apart, then left until the setting changes: every try takes the piece off for a moment.
namespace lookretry {
inline constexpr int kMaxFails = 3;
inline constexpr double kQuick = 3.0;  // gone again this soon after it took: counts as a fail (no endless reloading)

struct Tries {
    int fails = 0;
    double next = 0;      // not before
    double tookAt = -1e9;
};

inline bool May(const Tries& t, double now) { return t.fails < kMaxFails && now >= t.next; }

inline void Start(Tries& t, double now) {
    if (now - t.tookAt < kQuick) ++t.fails;
}

inline void Done(Tries& t, bool took, double now) {
    if (took) {
        if (now - t.tookAt >= 2 * kQuick) t.fails = 0;
        t.tookAt = now;
        t.next = now;
        return;
    }
    ++t.fails;
    t.next = now + (2 << t.fails);
}
}  // namespace lookretry
