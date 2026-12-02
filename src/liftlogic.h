#pragma once
// Moving platform ride (src/fixes/camera.cpp "Moving platforms"): when the on-foot camera rides along with the object
// Death stands on, and when a jump on a moving lift is left to the game's camera. Pure, unit tested
// (tests/test_lift.cpp) without a game.
//
// Heights are world units (z up). One Step per platform camera frame, before the game's follow step.

#include <cmath>
#include <cstdint>

namespace liftlogic {

class Ride {
public:
    static constexpr int kConfirmFrames = 2;       // moving this many frames in a row before the camera rides along
    static constexpr double kStopAfter = 0.5;      // ride over after the platform stood still this long (s)
    static constexpr float kMinStep = 0.005f;      // per-frame height change below this is noise
    static constexpr float kMaxStep = 100.0f;      // ... above this a teleport / respawn, not a ride

    enum class Event { None, Started, Ended };
    struct Result {
        float carry = 0.0f;   // height to add to the camera this frame (0 unless riding and moving)
        float dz = 0.0f;      // the object's height change this frame (after the bounds)
        Event event = Event::None;
        const char* why = "";  // why a ride ended (Event::Ended)
        bool restarted = false;  // a ride ended and a new one started in the same frame
    };

    // have: Death has a ground object this frame (recorded within the last frames) and its height z could be read;
    // obj: that object (any id, 0 when !have).
    Result Step(bool have, uintptr_t obj, float z, double now) {
        Result r;
        float dz = 0.0f;
        if (have && obj == obj_ && !std::isnan(objZ_)) dz = z - objZ_;
        if (std::fabs(dz) > kMaxStep) dz = 0.0f;
        const bool changed = have && obj_ && obj != obj_;
        obj_ = have ? obj : 0;
        objZ_ = have ? z : NAN;
        const bool moving = std::fabs(dz) > kMinStep;
        moveFrames_ = moving ? moveFrames_ + 1 : 0;
        if (moving) lastMoveAt_ = now;
        r.dz = dz;
        if (riding_ && (!have || changed)) {
            riding_ = false;
            r.event = Event::Ended;
            r.why = !have ? "stepped off or jumped" : "other ground object";
        }
        if (riding_ && now - lastMoveAt_ > kStopAfter) {
            riding_ = false;
            r.event = Event::Ended;
            r.why = "platform stopped";
        }
        if (!riding_ && moveFrames_ >= kConfirmFrames) {
            riding_ = true;
            r.restarted = r.event == Event::Ended;
            r.event = Event::Started;
        }
        if (riding_) lastRideAt_ = now;
        if (riding_ && moving) r.carry = dz;
        return r;
    }

    // Ends a ride from outside (the switch went off); the next movement starts a new one.
    void Stop() {
        riding_ = false;
        moveFrames_ = 0;
    }

    bool Riding() const { return riding_; }
    // When a ride was last active (s, timing clock); negative = never.
    double LastRideAt() const { return lastRideAt_; }

private:
    uintptr_t obj_ = 0;
    float objZ_ = NAN;
    int moveFrames_ = 0;
    double lastMoveAt_ = 0;
    double lastRideAt_ = -1e9;
    bool riding_ = false;
};

// A jump that starts while (or right after) the camera rode a moving lift is left to the game's camera: the jump hold
// keeps the camera at its take-off height in the world, but the lift keeps carrying Death up or down under it, so a
// held camera would drift away from him by the lift's travel (seen as the camera going up on a lift going down).
inline constexpr double kLiftJumpWindow = 0.5;  // s after the last ride frame

// The ride may still read as active for a few frames after the take-off (the ground object is kept 3 frames).
inline bool LiftJump(double takeOffAt, double lastRideAt) { return takeOffAt - lastRideAt <= kLiftJumpWindow; }

}  // namespace liftlogic
