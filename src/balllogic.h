#pragma once
// Push balls (rolleyballs) that can't be used any more (src/fixes/rolleyball.cpp): when a ball counts as out of place
// and goes back to where the level places it. Pure, unit tested (tests/test_balls.cpp) without a game.
//
// Units are the game's world units; z is up. Two rules, each per ball (table in rolleyball.cpp, positions from
// media/worlds.bin):
//   - Out of its area: below the room (minZ) or far from its spot (maxFromHome, horizontal) for kOutSeconds of play.
//     Fallen through the floor, into a pit or out of the world (the Drenchfort entrance ball).
//   - Stuck where it can't be moved (Abyssal Forge): the ball hasn't moved (kStillRadius) for a long time while it
//     is neither on its spot nor on one of its puzzle's pressure plates (a solved or half-solved puzzle is never
//     touched), and the player is clearly at it:
//       Zone:      inside a known trap (the Shadow Helm's rotating bridge) with Death in that room, kZoneSeconds;
//       NearDeath: Death within kTryRadius of it (trying to move it) for kTrySeconds in total.
// Neither rule counts while the ball is carried / dragged, or outside gameplay (cutscenes, menus): the wait is held,
// not restarted. A carried ball restarts it. Nothing happens while Death stands right on the ball's spot (kHomeRadius
// of it: it would land on him).

#include <algorithm>
#include <cmath>

namespace balllogic {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline float DistXY(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
inline float Dist(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// A vertical cylinder.
struct Zone {
    Vec3 center;  // x, y of the axis
    float radius = 0;
    float minZ = 0, maxZ = 0;
    bool Contains(const Vec3& p) const { return radius > 0 && DistXY(p, center) <= radius && p.z >= minZ && p.z <= maxZ; }
};

enum class Stuck { None, Zone, NearDeath };

constexpr int kMaxGoals = 4;

struct Ball {
    const char* name = nullptr;
    Vec3 home;                   // where the level places it (worlds.bin)
    float minZ = 0;              // below this: out of its room
    float maxFromHome = 0;       // horizontally farther than this: out of its area (0 = no such check)
    Stuck stuck = Stuck::None;   // the stuck rule it gets
    Zone zone;                   // Stuck::Zone: the trap
    Zone except;                 // Stuck::Zone: part of the trap that is the way out (a ball resting there is left)
    float roomRadius = 3000.f;   // Stuck::Zone: Death within this of the trap's axis counts as in the room
    Vec3 goals[kMaxGoals];       // its puzzle's pressure plates (the ball resting there is a solved state)
    int numGoals = 0;
};

// What the fix reads at each of the ball's updates.
struct Sample {
    Vec3 ball;
    Vec3 death;
    bool haveDeath = false;
    bool carried = false;   // dragged / held (PhysicsDraggableActor +0x330)
    bool gameplay = true;   // the player has control (no cutscene, dialogue, menu, loading)
};

enum class Action { None, OutOfArea, Stuck };

inline const char* ActionText(Action a) {
    switch (a) {
        case Action::OutOfArea: return "out of its area";
        case Action::Stuck: return "stuck where it can't be moved";
        default: return "-";
    }
}

class Watch {
public:
    static constexpr double kOutSeconds = 3.0;
    static constexpr double kZoneSeconds = 60.0;
    static constexpr double kTrySeconds = 90.0;
    static constexpr float kStillRadius = 40.f;   // moved less than this since it came to rest: still
    static constexpr float kHomeRadius = 250.f;   // on its spot (nothing to do) / Death standing there (wait)
    static constexpr float kGoalRadius = 250.f;   // on a pressure plate of its puzzle: solved, never moved
    static constexpr float kTryRadius = 400.f;    // NearDeath: Death this close counts as trying
    static constexpr double kMaxStep = 0.5;       // a long gap between updates counts as at most this

    double outFor = 0, stillFor = 0, tryFor = 0;  // seconds of gameplay
    bool haveAnchor = false;
    Vec3 anchor;  // where the ball came to rest

    // Testing only: shorter waits.
    double outSeconds = kOutSeconds, zoneSeconds = kZoneSeconds, trySeconds = kTrySeconds;

    void Reset() {
        outFor = stillFor = tryFor = 0;
        haveAnchor = false;
    }

    // Tells whether the ball goes back now; after a non-None result the waits start over.
    Action Step(const Ball& b, const Sample& s, double dt) {
        dt = std::clamp(dt, 0.0, kMaxStep);
        if (s.carried) {  // in the player's hands: never, and its rest starts over when let go
            Reset();
            return Action::None;
        }
        if (!s.gameplay) return Action::None;  // held, not restarted
        bool deathOnSpot = s.haveDeath && Dist(s.death, b.home) < kHomeRadius;

        bool below = s.ball.z < b.minZ;
        bool away = b.maxFromHome > 0 && DistXY(s.ball, b.home) > b.maxFromHome;
        if (below || away) {
            stillFor = tryFor = 0;
            haveAnchor = false;
            outFor += dt;
            if (outFor >= outSeconds && !deathOnSpot) {
                Reset();
                return Action::OutOfArea;
            }
            return Action::None;
        }
        outFor = 0;
        if (b.stuck == Stuck::None) return Action::None;

        // Still?
        if (!haveAnchor || Dist(s.ball, anchor) > kStillRadius) {
            anchor = s.ball;
            haveAnchor = true;
            stillFor = tryFor = 0;
            return Action::None;
        }
        // On its spot or on a plate: nothing to fix.
        if (Dist(s.ball, b.home) < kHomeRadius || OnGoal(b, s.ball)) {
            stillFor = tryFor = 0;
            return Action::None;
        }
        stillFor += dt;
        if (b.stuck == Stuck::Zone) {
            bool inRoom = s.haveDeath && DistXY(s.death, b.zone.center) <= b.roomRadius;
            if (!b.zone.Contains(s.ball) || b.except.Contains(s.ball) || !inRoom) {
                stillFor = 0;  // only a rest inside the trap with the player there counts
                return Action::None;
            }
            if (stillFor >= zoneSeconds && !deathOnSpot) {
                Reset();
                return Action::Stuck;
            }
            return Action::None;
        }
        // NearDeath
        if (s.haveDeath && Dist(s.death, s.ball) <= kTryRadius) tryFor += dt;
        if (tryFor >= trySeconds && !deathOnSpot) {
            Reset();
            return Action::Stuck;
        }
        return Action::None;
    }

    static bool OnGoal(const Ball& b, const Vec3& p) {
        for (int i = 0; i < b.numGoals && i < kMaxGoals; ++i)
            if (Dist(p, b.goals[i]) < kGoalRadius) return true;
        return false;
    }
};

}  // namespace balllogic
