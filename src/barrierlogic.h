#pragma once
// Earth angel barrier rescue (src/fixes/barrier.cpp): which barriers, and when to take one down. Pure, unit tested
// (tests/test_barrier.cpp) without a game.

#include <algorithm>
#include <string_view>

namespace barrierlogic {

// Uriel's barriers on Earth (z3_world) whose removal hangs off her walk (worlds.bin): the scene's start sends her to
// the barrier (aifollowpath *_OpenBarrier), her arrival plays 'Cine - RemoveBarrier' and 1.5 s later
// InvokeMethodModule <barrier>.deactivate; the scene's finish sets the save flag (Rm03 at once, Rm05 0.25 s later).
// The level scripts read the flag on load (Rm03: not set -> activate; Rm05: set -> deactivate, not set -> activate).
// Checked in worlds.bin: the other zone03_angel_barrier objects (Z3_Earth_03_Barrier1: deactivated before its flag is
// set, by the quest objective; DLC90_Rm01_AngelBarrier_01: deactivated after a fade, no walk) don't depend on a walk.
struct Barrier {
    std::string_view name;       // the barrier object (zone03_angel_barrier)
    std::string_view scene;      // the cinematic whose finish means "barrier down"
    std::string_view flagWorld;  // SaveDataModule FlagWorld, "" = the module's own world
    std::string_view flagLevel;
    std::string_view flag;  // set to True by the scene's finish
};
inline constexpr Barrier kBarriers[] = {
    {"Z3_Earth_03_Barrier2", "z3_Earth_Rm03_AngelBarrier_Cine", "", "Z3_Earth", "Z3_Earth_Barrier2_Down"},
    {"Z3_Earth_05_Barrier1", "z3_Earth_Rm05_AngelBarrier_Cine", "Z3_World", "Z3_Earth", "Barrier03_Down"},
};

// Death counts as in the barrier's room within this distance of it (Uriel's marker, where Death talks to her, is
// ~500-600 units from each barrier; the two barriers are ~4,500 apart).
inline constexpr float kRoomRadius = 3000.f;

// What the barrier's script was last told since the level loaded (seen at the call InvokeMethodModule makes).
enum class Last { None, Activate, Deactivate };

// Up = its script activated it and nothing deactivated it since. Without a call seen it is down: its onInit leaves it
// down (Rm03's load script only activates it when the flag isn't set).
inline bool Up(Last last) { return last == Last::Activate; }

// Once per barrier and level load: after the barrier has stayed up for kGraceSeconds of gameplay while it should be
// down (its flag set or its scene finished), and Death is in its room. In the game the barrier goes down 1.5 s after
// Uriel's arrival, which is before or at most ~1.5 s after the scene's finish (DS2Fix completes a late walk at the
// finish), so 10 s is a wide margin. Time outside gameplay doesn't count but doesn't restart the wait; the barrier
// going down (or the reason going away) does.
class Rescue {
public:
    static constexpr double kGraceSeconds = 10.0;
    static constexpr double kMaxStep = 2.0;  // a long gap between polls (hitch, alt-tab) counts as at most this

    void NewLevel() {
        fired_ = false;
        overdue_ = 0;
    }

    // shouldBeDown: its flag is True or its scene finished this load. Returns true exactly once: the moment to act.
    bool Step(bool shouldBeDown, bool up, bool deathNear, bool gameplay, double dt, double grace = kGraceSeconds) {
        if (fired_) return false;
        if (!shouldBeDown || !up) {
            overdue_ = 0;
            return false;
        }
        if (!gameplay) return false;
        overdue_ += std::clamp(dt, 0.0, kMaxStep);
        if (overdue_ < grace || !deathNear) return false;
        fired_ = true;
        return true;
    }

    bool Fired() const { return fired_; }
    double Overdue() const { return overdue_; }

private:
    bool fired_ = false;
    double overdue_ = 0;
};

}  // namespace barrierlogic
