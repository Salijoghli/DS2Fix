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
    // A ride needs real, sustained motion: the object moves the same way (up or down) every frame for kConfirmTime,
    // at least kMinTravel in all and kMinSpeed on average. Physics props jiggling under Death (a breakable bench, a
    // barrel, an office chair: 0.0 .. 0.7 units a frame, turning up / down every few frames; 2026-12-03 / -04 logs)
    // never count; their rides also made every jump right after them "a jump on a moving lift". The travel while the
    // ride was being confirmed is carried in over kCatchUp once it starts, so the camera ends up where it would have.
    static constexpr double kConfirmTime = 0.25;   // s of one-way motion before the camera rides along
    static constexpr float kMinTravel = 10.0f;     // units moved one way in that time (at least)
    static constexpr float kMinSpeed = 30.0f;      // units / s on average over that time (at least)
    static constexpr double kCatchUp = 0.2;        // s to carry in the travel of the confirmation
    static constexpr double kStopAfter = 0.5;      // ride over after the platform stood still this long (s)
    static constexpr float kMinStep = 0.005f;      // per-frame height change below this is noise
    static constexpr float kMaxStep = 100.0f;      // ... above this a teleport / respawn, not a ride

    enum class Event { None, Started, Ended };
    struct Result {
        float carry = 0.0f;   // height to add to the camera this frame (0 unless riding)
        float dz = 0.0f;      // the object's height change this frame (after the bounds)
        Event event = Event::None;
        const char* why = "";  // why a ride ended (Event::Ended)
        bool restarted = false;  // a ride ended and a new one started in the same frame
        float travel = 0.0f;  // Event::Started: the one-way travel that confirmed the ride (units, + = up)
        float speed = 0.0f;   // ... and its average speed (units / s)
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
        const double dt = lastNow_ >= 0 && now > lastNow_ ? now - lastNow_ : 0.0;
        // The one-way motion so far (from the frame before its first moving frame).
        const int dir = !moving ? 0 : dz > 0 ? 1 : -1;
        if (dir == 0 || dir != dir_) {
            dir_ = dir;
            runStart_ = lastNow_ >= 0 ? lastNow_ : now;
            runTravel_ = 0.0f;
        }
        runTravel_ += dz * (dir != 0);
        lastNow_ = now;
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
        if (!riding_) pending_ = 0.0f;
        const double run = dir_ != 0 ? now - runStart_ : 0.0;
        if (!riding_ && dir_ != 0 && run >= kConfirmTime && std::fabs(runTravel_) >= kMinTravel &&
            std::fabs(runTravel_) >= kMinSpeed * run) {
            riding_ = true;
            r.restarted = r.event == Event::Ended;
            r.event = Event::Started;
            r.travel = runTravel_;
            r.speed = static_cast<float>(std::fabs(runTravel_) / run);
            pending_ = runTravel_ - dz;  // this frame's step is carried below; the earlier ones over kCatchUp
            pendingRate_ = static_cast<float>(std::fabs(pending_) / kCatchUp);
            r.carry = dz;
            lastRideAt_ = now;
            return r;
        }
        if (riding_) lastRideAt_ = now;
        if (riding_) {
            if (moving) r.carry = dz;
            if (pending_ != 0.0f) {
                float step = std::fmin(std::fabs(pending_), pendingRate_ * static_cast<float>(dt));
                step = pending_ > 0 ? step : -step;
                pending_ -= step;
                r.carry += step;
            }
        }
        return r;
    }

    // Ends a ride from outside (the switch went off); the next sustained movement starts a new one.
    void Stop() {
        riding_ = false;
        pending_ = 0.0f;
        dir_ = 0;
        runTravel_ = 0.0f;
    }

    bool Riding() const { return riding_; }
    // When a ride was last active (s, timing clock); negative = never.
    double LastRideAt() const { return lastRideAt_; }

private:
    uintptr_t obj_ = 0;
    float objZ_ = NAN;
    int dir_ = 0;              // direction of the current one-way motion (0 = none)
    double runStart_ = 0;      // ... since (the frame before its first moving frame)
    float runTravel_ = 0.0f;   // ... and how far
    double lastNow_ = -1;
    double lastMoveAt_ = 0;
    double lastRideAt_ = -1e9;
    float pending_ = 0.0f;     // confirmation travel still to carry in
    float pendingRate_ = 0.0f; // units / s
    bool riding_ = false;
};

// What the camera keeps during a ride: its height and its look-at height relative to Death, as they were before the
// lift started moving. Adding the platform's step to the camera (the first version) overshot by 230..310 units
// (2026-12-12): the game's own follow and distance clamp move the camera too. Instead, before the game's step each
// frame the camera and look-at are put back to Death's height plus the pre-ride offsets (rate limited, so a drift
// that built up before the ride was confirmed is taken in smoothly); the game then only adds its sideways follow.
class Hold {
public:
    static constexpr int kSize = 256;            // frames of history (about 4 s at 60 fps)
    static constexpr float kCatchRate = 400.0f;  // units / s on top of the lift's own step

    // Every frame while no ride is active: the camera's and the look-at's height above Death's feet.
    void Record(double now, float camRel, float lookRel) {
        hist_[head_] = {now, camRel, lookRel};
        head_ = (head_ + 1) % kSize;
        if (count_ < kSize) ++count_;
    }
    // A ride starts; the lift started moving at `since`: the offsets recorded last at or before it (the oldest if
    // none is that old). False with no history.
    bool Start(double since) {
        if (!count_) return false;
        int best = -1;
        for (int i = 0; i < count_; ++i) {
            int k = (head_ - 1 - i + kSize) % kSize;
            best = k;
            if (hist_[k].t <= since) break;
        }
        camRel_ = hist_[best].cam;
        lookRel_ = hist_[best].look;
        return true;
    }
    void Clear() { count_ = 0; head_ = 0; }
    float CamRel() const { return camRel_; }
    float LookRel() const { return lookRel_; }

    // Moves `current` toward `target` by at most |liftStep| + kCatchRate * dt.
    static float Step(float current, float target, float liftStep, double dt) {
        float maxStep = std::fabs(liftStep) + kCatchRate * static_cast<float>(dt);
        float d = target - current;
        if (d > maxStep) d = maxStep;
        if (d < -maxStep) d = -maxStep;
        return current + d;
    }

private:
    struct Entry {
        double t;
        float cam, look;
    };
    Entry hist_[kSize] = {};
    int head_ = 0, count_ = 0;
    float camRel_ = 0.0f, lookRel_ = 0.0f;
};

// Which of the objects under Death's feet counts as his ground object in a frame. The character physics hands over
// every contact each step; more than one can be under the feet (the lift platform and a switch or prop riding on
// it). The first one in a frame is taken, but the object picked in the previous frame wins whenever it is offered
// again, so a ride never flips between two objects under the feet (which would end and restart it).
class GroundPick {
public:
    void Offer(uintptr_t obj, uint64_t frame) {
        if (!obj) return;
        if (frame != frame_) {
            if (pick_) last_ = pick_;
            pick_ = obj;
            frame_ = frame;
            return;
        }
        if (pick_ != last_ && obj == last_) pick_ = obj;
    }
    uintptr_t Pick() const { return pick_; }
    uint64_t Frame() const { return frame_; }

private:
    uintptr_t pick_ = 0;
    uintptr_t last_ = 0;
    uint64_t frame_ = ~0ull;
};

// A contact is ground when its normal is (nearly) vertical. The contact loop's callers pass different direction
// vectors (the game's own "under the feet" test compares the normal with the cast direction, which is zero for some
// casts), so the camera tests the normal against world up. The normal's sign convention is not pinned down yet
// (2026-12-12), so both signs count: a ride still needs sustained one-way motion of the same object (Ride).
inline bool GroundNormal(const float normal[3]) { return std::fabs(normal[2]) >= 0.75f; }

// A jump that starts while (or right after) the camera rode a moving lift is left to the game's camera: the jump hold
// keeps the camera at its take-off height in the world, but the lift keeps carrying Death up or down under it, so a
// held camera would drift away from him by the lift's travel (seen as the camera going up on a lift going down).
inline constexpr double kLiftJumpWindow = 0.5;  // s after the last ride frame

// The ride may still read as active for a few frames after the take-off (the ground object is kept 3 frames).
inline bool LiftJump(double takeOffAt, double lastRideAt) { return takeOffAt - lastRideAt <= kLiftJumpWindow; }

// The ground object pointer is live only while contacts keep naming it: kept up to kFreshFrames frames after the last
// contact. An older one may be freed (a player report, 2026-12-13: ground objects gone after a fall; calling their
// vtable faulted), so nothing of it is read then, not even its class name.
inline constexpr uint64_t kFreshFrames = 3;
inline bool GroundFresh(bool haveObj, uint64_t frame, uint64_t objFrame) { return haveObj && frame - objFrame <= kFreshFrames; }

}  // namespace liftlogic
