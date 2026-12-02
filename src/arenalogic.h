#pragma once
// Stuck enemies in arena fights (src/fixes/arena.cpp): when an enemy a fight is waiting for counts as stuck, and where
// to bring it back to. Pure, unit tested (tests/test_arena.cpp) without a game.
//
// Units are the game's world units (about a centimetre: spawn point leash radii are 1000-2000, a spawn module's
// default MaxRange is 1000). z is up.

#include <algorithm>
#include <cmath>
#include <limits>

namespace arenalogic {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline float DistXY(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
inline float Dist(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// The fight's area, from the spawn points of the encounter (SpawnMonsterEventModule): designers put those on walkable
// ground inside the arena (or on its edge, for enemies that jump in). Circle around their mean (x, y) that holds all
// of them plus a margin; the floor is the lowest spawn point.
struct Arena {
    static constexpr float kMargin = 1000.f;  // around the outermost spawn point
    static constexpr float kBelow = 600.f;    // this far under the lowest spawn point counts as fallen out

    bool valid = false;
    Vec3 center;  // mean x, y of the spawn points; z = the lowest one
    float radius = 0;

    bool Inside(const Vec3& p) const { return valid && DistXY(p, center) <= radius; }
    bool Below(const Vec3& p) const { return valid && p.z < center.z - kBelow; }
    // Where the player has to be for the fix to act: in the circle and not far under it.
    bool HasPlayer(const Vec3& p) const { return Inside(p) && !Below(p); }
};

inline Arena MakeArena(const Vec3* pts, int n) {
    Arena a;
    if (!pts || n <= 0) return a;
    double sx = 0, sy = 0;
    float minZ = std::numeric_limits<float>::max();
    for (int i = 0; i < n; ++i) {
        sx += pts[i].x;
        sy += pts[i].y;
        minZ = std::min(minZ, pts[i].z);
    }
    a.center = {static_cast<float>(sx / n), static_cast<float>(sy / n), minZ};
    float r = 0;
    for (int i = 0; i < n; ++i) r = std::max(r, DistXY(pts[i], a.center));
    a.radius = r + Arena::kMargin;
    a.valid = true;
    return a;
}

// The fight's spawn points as seen so far. The game empties a SpawnMonsterEventModule's spawn point list once it has
// spawned its last enemy ("Done Spawning"), which is exactly when one stuck enemy keeps the gates shut; the area and
// the bring-back places are therefore worked out from every spawn point seen while the fight ran. Points closer than
// kSame to one already kept count as the same; at most kCap are kept.
struct PointSet {
    static constexpr int kCap = 64;
    static constexpr float kSame = 50.f;

    Vec3 p[kCap];
    int n = 0;

    // Returns true when the point was new.
    bool Add(const Vec3& v) {
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return false;
        for (int i = 0; i < n; ++i)
            if (Dist(p[i], v) < kSame) return false;
        if (n >= kCap) return false;
        p[n++] = v;
        return true;
    }
    int AddAll(const Vec3* pts, int count) {
        int added = 0;
        for (int i = 0; i < count; ++i) added += Add(pts[i]) ? 1 : 0;
        return added;
    }
};

// GaveUp: stuck again after kMaxRescues bring-backs; reported once, then the enemy is left alone.
enum class Reason { None, Outside, Below, NoProgress, GaveUp };

inline const char* ReasonText(Reason r) {
    switch (r) {
        case Reason::Outside: return "outside the fight's area";
        case Reason::Below: return "below the fight's floor";
        case Reason::NoProgress: return "not getting any closer to the player";
        case Reason::GaveUp: return "stuck again after the last bring-back";
        default: return "-";
    }
}

// What the fix reads about one enemy once a second, while the player is inside the fight's area in gameplay.
struct Sample {
    Vec3 pos;            // the enemy
    Vec3 player;
    bool reachable = true;  // the game's own path check for the enemy (its nav agent's "target reachable")
};

// Per enemy. Two ways to count as stuck:
//   - outside the area (or below its floor) for kOutsideSeconds without a break;
//   - far from the player (> kFar) for kStuckSeconds, without getting kApproach closer than its best distance so far,
//     and either standing still (within kStill of where it stood) or with the game saying it can't reach the player.
//     A ranged enemy that keeps its distance but walks around, or a melee one that runs at the player, never counts.
// At most kMaxRescues bring-backs per enemy; after one, everything starts over (the waits and the best distance).
class Watch {
public:
    static constexpr double kOutsideSeconds = 20.0;
    static constexpr double kStuckSeconds = 30.0;
    static constexpr double kMaxStep = 2.0;  // a long gap between polls (hitch, alt-tab) counts as at most this
    static constexpr float kFar = 1500.f;
    static constexpr float kApproach = 200.f;
    static constexpr float kStill = 300.f;
    static constexpr int kMaxRescues = 2;

    double outsideSeconds = kOutsideSeconds;  // the waits (shorter only in the test probe)
    double stuckSeconds = kStuckSeconds;

    // One poll. dt = time since the previous poll. Returns the reason when it's time to bring the enemy back.
    Reason Step(const Sample& s, const Arena& a, double dt) {
        double step = std::clamp(dt, 0.0, kMaxStep);
        if (!started_) {
            started_ = true;
            anchor_ = s.pos;
            best_ = Dist(s.pos, s.player);
        }

        Reason out = a.Below(s.pos) ? Reason::Below : (!a.Inside(s.pos) ? Reason::Outside : Reason::None);
        if (out != Reason::None) outsideFor_ += step;
        else outsideFor_ = 0;

        float d = Dist(s.pos, s.player);
        bool moved = Dist(s.pos, anchor_) > kStill;
        if (moved) anchor_ = s.pos;
        bool closer = d < best_ - kApproach;
        if (closer || d <= kFar) best_ = d;
        if (d <= kFar || closer) stuckFor_ = 0;
        else if (!moved || !s.reachable) stuckFor_ += step;
        else stuckFor_ = 0;

        if (out != Reason::None && outsideFor_ >= outsideSeconds) return Fire(out);
        if (stuckFor_ >= stuckSeconds) return Fire(Reason::NoProgress);
        return Reason::None;
    }

    // The player left the area (or the enemy can't be read): the waits start over.
    void Reset() {
        outsideFor_ = stuckFor_ = 0;
        started_ = false;
    }

    int Rescues() const { return rescues_; }
    bool GaveUp() const { return rescues_ >= kMaxRescues; }
    double OutsideFor() const { return outsideFor_; }
    double StuckFor() const { return stuckFor_; }

private:
    Reason Fire(Reason r) {
        Reset();
        if (rescues_ >= kMaxRescues) {
            if (gaveUpReported_) return Reason::None;
            gaveUpReported_ = true;
            return Reason::GaveUp;
        }
        ++rescues_;
        return r;
    }

    bool started_ = false;
    Vec3 anchor_;
    float best_ = 0;
    double outsideFor_ = 0, stuckFor_ = 0;
    int rescues_ = 0;
    bool gaveUpReported_ = false;
};

// Where to put a stuck enemy: one of the fight's spawn points (walkable ground the game itself spawns enemies on),
// inside the area, not on top of the player (at least kMinFromPlayer away), preferring one about kIdealFromPlayer
// away and at the player's height. Returns the index, -1 if there is none.
inline constexpr float kMinFromPlayer = 400.f;
inline constexpr float kIdealFromPlayer = 800.f;

inline int PickDestination(const Vec3* pts, int n, const Vec3& player, const Arena& a) {
    int best = -1, farthest = -1;
    float bestScore = std::numeric_limits<float>::max(), farDist = -1;
    for (int i = 0; i < n; ++i) {
        if (!a.Inside(pts[i]) || a.Below(pts[i])) continue;
        float d = DistXY(pts[i], player);
        if (d > farDist) farDist = d, farthest = i;
        if (d < kMinFromPlayer) continue;
        float score = std::fabs(d - kIdealFromPlayer) + 2.f * std::fabs(pts[i].z - player.z);
        if (score < bestScore) bestScore = score, best = i;
    }
    return best >= 0 ? best : farthest;  // all of them close to the player: the one farthest away
}

}  // namespace arenalogic
