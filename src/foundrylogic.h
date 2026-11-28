#pragma once
// The Foundry second heartstone fix (src/fixes/foundry.cpp): when to ask Karn again. Pure, unit tested
// (tests/test_foundry.cpp) without a game.

#include <algorithm>
#include <string_view>

namespace foundrylogic {

// What the fix reads once a second in gameplay. The flags are the level's own save flags (level Z1_LD).
struct State {
    bool inFoundry = false;  // the second heartstone and Karn exist in the loaded world
    bool onGround = false;   // Z1_LD_Rm11_HeartstoneOnGround: the stone was pulled down
    bool obtained = false;   // Z1_LD_Rm11_Second_Heartstone_Obtained: the knockdown and its cutscene are done
    bool hasStone = false;   // HasHeartStoneRm11: Karn's walk to the stone finished (set right before the pickup)
    bool placed = false;     // Z1_LD_Rm06_Heartstone_02_Placed: Karn put it into the guardian
    bool karnBusy = false;   // Karn is picking up / carrying a stone (KarnBusy below)
};

// Karn's move states while he picks up or carries a heartstone: HS_Pickup, HS_Idle, HS_MoveTo, HS_Release...
// (maker_youngin's setAmbientAnimsHeartStone / pickup states).
inline bool KarnBusy(std::string_view moveState) { return moveState.substr(0, 3) == "HS_"; }

// The known bug: the stone lies on the ground and its cutscene has played, but Karn never got to it, so the room's
// script never set HasHeartStoneRm11 and nothing makes him try again.
inline bool Stuck(const State& s) {
    return s.inFoundry && s.onGround && s.obtained && !s.hasStone && !s.placed && !s.karnBusy;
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
        if (stuckFor_ < kGraceSeconds) return false;
        fired_ = true;
        return true;
    }

    bool Fired() const { return fired_; }
    double StuckFor() const { return stuckFor_; }

private:
    bool fired_ = false;
    double stuckFor_ = 0;
};

}  // namespace foundrylogic
