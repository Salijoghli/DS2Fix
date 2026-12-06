#pragma once
// The Foundry heartstone fix (src/fixes/foundry.cpp): when to ask Karn again (second and third heartstone), and when
// Karn looks stuck far from Death (logged only). Pure, unit tested (tests/test_foundry.cpp) without a game.

#include <algorithm>
#include <cmath>
#include <string_view>

namespace foundrylogic {

// What the fix reads once a second in gameplay, per stone. The flags are the level's own save flags (level Z1_LD).
//                second stone (Rm11)                       third stone (Rm12)
//   onGround     Z1_LD_Rm11_HeartstoneOnGround             Z1_LD_Rm12_HeartstoneOnGround
//   obtained     Z1_LD_Rm11_Second_Heartstone_Obtained     Z1_LD_Rm12_ENC_Complete (the corrupted construct's fight)
//   hasStone     HasHeartStoneRm11                         HasHeartStoneRm12
//   placed       Z1_LD_Rm06_Heartstone_02_Placed           Z1_LD_BossConstructed (Rm06 resets HasHeartStoneRm12)
//   stoneAtSpot  (not checked)                             the stone lies on the floor of Rm12 (StoneDown)
struct State {
    bool inFoundry = false;   // the heartstone and Karn exist in the loaded world
    bool onGround = false;    // the stone was pulled down
    bool obtained = false;    // what has to be over before Karn walks to it (knockdown scene / fight)
    bool hasStone = false;    // Karn's walk to the stone finished (set right before the pickup)
    bool placed = false;      // Karn put it into the guardian
    bool karnBusy = false;    // Karn is picking up / carrying a stone (KarnBusy below)
    bool stoneAtSpot = true;  // the stone object itself is still where it fell
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// The third stone fell: it lies within kSpotRadius (horizontally) of where it hangs and at least kDrop lower. Karn
// carrying it or the guardian holding it puts it elsewhere (Rm06 is ~6700 away), hanging it is at its placed height.
inline bool StoneDown(const Vec3& stone, const Vec3& hang) {
    constexpr float kSpotRadius = 1200.f, kDrop = 200.f;
    return std::hypot(stone.x - hang.x, stone.y - hang.y) <= kSpotRadius && stone.z <= hang.z - kDrop;
}

// Karn's move states while he picks up or carries a heartstone: HS_Pickup, HS_Idle, HS_MoveTo, HS_Release...
// (maker_youngin's setAmbientAnimsHeartStone / pickup states).
inline bool KarnBusy(std::string_view moveState) { return moveState.substr(0, 3) == "HS_"; }

// The known bug: the stone lies on the ground and its cutscene has played, but Karn never got to it, so the room's
// script never set HasHeartStoneRm11 and nothing makes him try again.
inline bool Stuck(const State& s) {
    return s.inFoundry && s.onGround && s.obtained && s.stoneAtSpot && !s.hasStone && !s.placed && !s.karnBusy;
}

// After the pickup: the Rm06 socket also wants Z1_LD_DEMO_PlayerLetKarnOutCorrectly, which Youngin_Rm10_VS sets when
// Karn walks back through Rm10 while Z1_LD_Rm06_WaterReturned is True. Set it the same way, only when it's missing.
inline bool NeedDemoFlag(bool carrying, bool waterReturned, bool demoSet) {
    return carrying && waterReturned && !demoSet;
}

// Fires once per level load, after the stuck state has lasted kGraceSeconds of gameplay. In the game the whole
// sequence (Karn aligned, 2 s wait, a short walk, the pickup) takes about 3-6 s after the stone is hooked, and the
// stuck state can only start once the knockdown cutscene is over, so 30 s is a wide margin. Time outside gameplay
// (cutscene, menu, pause) doesn't count but doesn't restart the wait either; any change out of the stuck state does.
class Rescue {
public:
    static constexpr double kGraceSeconds = 30.0;
    static constexpr double kMaxStep = 2.0;  // a long gap between polls (hitch, alt-tab) counts as at most this
    double grace = kGraceSeconds;            // the probe shortens it

    void NewLevel() {
        fired_ = false;
        stuckFor_ = 0;
    }

    // Returns true exactly once per level load: the moment to fire.
    bool Step(const State& s, bool gameplay, double dt) {
        if (fired_) return false;
        if (!Stuck(s)) {
            stuckFor_ = 0;
            return false;
        }
        if (!gameplay) return false;
        stuckFor_ += std::clamp(dt, 0.0, kMaxStep);
        if (stuckFor_ < grace) return false;
        fired_ = true;
        return true;
    }

    bool Fired() const { return fired_; }
    double StuckFor() const { return stuckFor_; }

private:
    bool fired_ = false;
    double stuckFor_ = 0;
};

// Karn far from Death and not moving (#37: caught in the chains of Rm02, frozen under the stairs). Logged only: Karn
// also waits on purpose (guard / wait regions, holding doors) while Death solves a room, so this alone is no reason
// to move him. Reports once per level load after kStillSeconds of gameplay with Karn within kStillRadius of where he
// came to rest and Death farther than kFarDistance.
class KarnWatch {
public:
    static constexpr double kStillSeconds = 120.0;
    static constexpr float kStillRadius = 100.f;
    static constexpr float kFarDistance = 2500.f;
    static constexpr double kMaxStep = 2.0;

    void NewLevel() {
        reported_ = false;
        have_ = false;
        still_ = 0;
    }

    // True once per level load: the moment to log.
    bool Step(const Vec3& karn, const Vec3& death, bool gameplay, double dt) {
        if (reported_) return false;
        float dx = karn.x - anchor_.x, dy = karn.y - anchor_.y, dz = karn.z - anchor_.z;
        if (!have_ || std::sqrt(dx * dx + dy * dy + dz * dz) > kStillRadius) {
            anchor_ = karn;
            have_ = true;
            still_ = 0;
            return false;
        }
        if (!gameplay) return false;
        float fx = karn.x - death.x, fy = karn.y - death.y, fz = karn.z - death.z;
        if (std::sqrt(fx * fx + fy * fy + fz * fz) <= kFarDistance) {
            still_ = 0;  // Death came back to him: whatever he waited for may go on now
            return false;
        }
        still_ += std::clamp(dt, 0.0, kMaxStep);
        if (still_ < kStillSeconds) return false;
        reported_ = true;
        return true;
    }

    double StillFor() const { return still_; }

private:
    bool reported_ = false, have_ = false;
    Vec3 anchor_;
    double still_ = 0;
};

}  // namespace foundrylogic
