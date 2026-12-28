#pragma once
// War hunts Death (src/fixes/warhunt.cpp): when he comes, from where, and when it is over. Pure, unit tested in tests/test_warhunt.cpp.
#include <array>
#include <cmath>
#include <string_view>

namespace warhuntlogic {
struct Point {
    float x = 0, y = 0, z = 0;
};
inline double Dist(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// The way Death came. War comes along it: there is a floor there and a way to him.
inline constexpr double kStep = 150, kNear = 900, kFar = 3500, kHeight = 350;
class Trail {
public:
    void Clear() { n_ = 0; }
    void Add(const Point& p) {
        if (n_ && Dist(At(0), p) < kStep) return;
        if (n_ && Dist(At(0), p) > 1500) Clear();  // moved by a door, a fall, a fast travel: the way is cut
        at_ = (at_ + 1) % kKeep;
        p_[at_] = p;
        if (n_ < kKeep) ++n_;
    }
    // The newest place on it that is far enough from him, not too far, and about as high as he is.
    bool Pick(const Point& death, Point* out, double nearest = kNear) const {
        for (size_t i = 0; i < n_; ++i) {
            const Point& p = At(i);
            const double d = Dist(p, death);
            if (d < nearest || std::fabs(p.z - death.z) > kHeight) continue;
            if (d > kFar) return false;
            *out = p;
            return true;
        }
        return false;
    }

private:
    static constexpr size_t kKeep = 48;
    const Point& At(size_t back) const { return p_[(at_ + kKeep - back) % kKeep]; }
    std::array<Point, kKeep> p_{};
    size_t at_ = 0, n_ = 0;
};

// Only ground Death walked or rode on is on the trail: put into the air or on a wall he climbed, War would fall.
inline bool OnGround(std::string_view moveState) { return moveState == "Idle - Move" || moveState.starts_with("Mounted"); }

// He is caught on the way down when he falls off an edge: this far below where he was within the
// last second. Walking he can't get that low.
inline constexpr double kFell = 250;
class Drop {
public:
    bool Add(double z, double dt) {
        if (!any_ || z >= top_) top_ = z, since_ = 0, any_ = true;
        else if ((since_ += dt) > 1) top_ = z, since_ = 0;
        deep_ = top_ - z;
        return deep_ > kFell;
    }
    bool Falling() const { return any_ && deep_ > 100; }
    void Clear() { any_ = false, deep_ = 0; }

private:
    double top_ = 0, since_ = 0, deep_ = 0;
    bool any_ = false;
};

// His end is the one from the scene at the Crowfather's, without its camera: he falls, burns in the dark, and while that hides him he is taken out.
inline constexpr double kBurns = 0.7, kGone = 3.8;  // seconds after the last blow

// What lies below the edges takes 100000 health at once, also after a short drop. No blow of Death's is that exact.
inline bool Pit(double before, double now) { return std::fabs(before - now - 100000) < 1; }

// Seconds of roaming outdoors before he comes (again): 10 to 20 minutes. random: 0 to 1.
inline double Wait(double random) { return (10 + 10 * random) * 60; }

// Outdoors (the game's map area: Z1_OS, Z2_OS, ...) and not at a Tree of Life or in Tri-Stone (the level region).
inline bool Hunted(std::string_view area, std::string_view region) {
    return area.ends_with("_OS") && region.find("Tree") == std::string_view::npos && region.find("Twn") == std::string_view::npos;
}

// He only walks, 48 units a second (it is in his animation), and Death runs ten times as fast. So when he is left behind he turns up on the trail
// again, where the camera doesn't see him leave or come.
inline constexpr double kBehind = 1700, kBehindFor = 5;
inline bool InView(const Point& camera, const Point& forward, const Point& p) {  // in front of the camera, however far to the side
    return (p.x - camera.x) * forward.x + (p.y - camera.y) * forward.y > 0;
}

// He walks straight at Death, so a tree or a rock on the way can hold him up: standing still away from Death, he turns up on the trail too, closer.
inline constexpr double kStuckAt = 550, kStuckFor = 5, kStuckNear = 450;
class Still {  // seconds on the same spot
public:
    double Add(const Point& p, double dt) {
        if (Dist(p, at_) > 40) at_ = p, seconds_ = 0;
        else seconds_ += dt;
        return seconds_;
    }
    void Clear() { seconds_ = 0; }

private:
    Point at_;
    double seconds_ = 0;
};

// He loses the trail when Death is far away, or in a place he doesn't follow him to, for a while.
inline constexpr double kLostAt = 6000, kLostAfter = 8;
enum class End { None, Beaten, Lost };
struct Seen {
    bool there = false;    // still in the world
    double health = 0, dist = 0;
    double away = 0;       // seconds beyond kLostAt or where he doesn't follow
    bool beaten = false;   // in his last scripted state without health left
};
// His script never lets his health reach 0: at a blow that would, his last state begins. The health he has left then can still be a big blow's worth.
inline constexpr double kLast = 0.35;
inline End Over(const Seen& s) {
    if (s.health <= 0 || s.beaten) return End::Beaten;
    return !s.there || s.away > kLostAfter ? End::Lost : End::None;  // not there: gone with his area
}

// The bosses share one table of health and damage by level and differ by their class's multipliers. War's are those of a fight at the start of the
// game: health 0.8 and damage 0.3 (Argul 2 and 1.5, the Tormentor's damage 0.875). As a hunter he has 2 and 0.9, at any level.
inline constexpr float kHealth = 2.5f, kDamage = 3;

inline int Gilt(int level) { return 500 + 150 * level; }
inline int Xp(int level) { return 300 + 80 * level; }
}  // namespace warhuntlogic
