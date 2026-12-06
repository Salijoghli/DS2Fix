#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

#include "jumpcamlogic.h"

using namespace jumpcam;

namespace {
constexpr uintptr_t kRun = 1, kJump = 2, kAirCombo = 3, kFall = 4, kLauncher = 5, kHang = 6, kDouble = 7,
                    kSlamStart = 8, kSlamFall = 9, kSlamStrike = 10, kFlipStart = 11, kFlipLaunch = 12, kFlipEnd = 13,
                    kRoll = 14, kCombo1 = 15, kCombo2 = 16, kLand = 17, kIdleMove = 18;

bool IsLaunch(uintptr_t move) { return move == kLauncher || move == kFlipStart || move == kFlipLaunch || move == kFlipEnd; }

Frame Ground(float focus, double t, uintptr_t move = kRun) {
    Frame f;
    f.launch = IsLaunch(move);
    f.evade = move == kRoll;
    f.grounded = true;
    f.move = move;
    f.focus = focus;
    f.now = t;
    return f;
}
Frame Air(float focus, double t, uintptr_t move, bool inAir = true, bool attack = false, bool jumpName = false) {
    Frame f;
    f.slam = move == kSlamStart || move == kSlamFall || move == kSlamStrike;
    f.launch = IsLaunch(move);
    f.evade = move == kRoll;
    f.traversal = move == kHang;
    f.groundName = move == kLand || move == kIdleMove || move == kRun;
    f.grounded = false;
    f.inAir = inAir;
    f.airAttack = attack;
    f.jumpName = jumpName;
    f.move = move;
    f.focus = focus;
    f.now = t;
    return f;
}
}  // namespace

TEST_CASE("jump camera: a plain jump is held from take-off to landing") {
    Tracker k;
    k.Step(Ground(100, 0.0));
    k.Step(Air(102, 0.03, kJump));
    CHECK(k.phase == Phase::Tentative);
    CHECK(k.focus0 == 100.0f);  // the last grounded height, not the first airborne one
    CHECK(k.Holding());
    k.Step(Air(110, 0.06, kJump));
    CHECK(k.phase == Phase::Hold);
    k.Step(Air(180, 0.3, kJump));
    CHECK(k.Drop(180) == 0.0f);
    k.Step(Air(95, 0.7, kJump));  // a little below take-off: still within the slack
    CHECK(k.Drop(95) == 0.0f);
    k.Step(Ground(100, 0.8));
    CHECK(k.phase == Phase::Ground);
    CHECK_FALSE(k.Holding());
    CHECK(k.holds == 1u);
}

TEST_CASE("jump camera: jump attack and air combo stay held through attack states without InAir") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Air(5, 0.03, kJump));
    k.Step(Air(20, 0.1, kJump));
    k.Step(Air(60, 0.3, kAirCombo, false, true));  // AirAttack state, no InAir flag
    CHECK(k.phase == Phase::Hold);
    k.Step(Air(80, 0.5, 99, false, false));  // a short in-between state without air flags
    k.Step(Air(80, 0.6, 99, false, false));
    CHECK(k.phase == Phase::Hold);           // shorter than kOffAir
    k.Step(Air(90, 0.7, kAirCombo, false, true));
    CHECK(k.phase == Phase::Hold);
    Frame slamLand = Ground(0, 1.5, kAirCombo);
    slamLand.airAttack = true;
    k.Step(slamLand);
    CHECK(k.phase == Phase::Hold);  // grounded but still in the attack
    k.Step(Ground(0, 1.7));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: a launcher (ground attack named a launch, no air flags) is held") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Ground(0, 0.02, kLauncher));  // a launch is a take-off while the grounded flag is still set
    CHECK(k.phase == Phase::Hold);
    CHECK(k.focus0 == 0.0f);
    k.Step(Air(3, 0.03, kLauncher, false, false));
    k.Step(Air(40, 0.5, kLauncher, false, false));
    CHECK(k.phase == Phase::Hold);
    CHECK(k.Drop(40) == 0.0f);
    k.Step(Air(60, 0.9, kLauncher, false, false));
    CHECK(k.phase == Phase::Hold);
}

TEST_CASE("jump camera: walking off a ledge is not held") {
    Tracker k;
    k.Step(Ground(500, 0.0));
    k.Step(Air(499, 0.03, kFall));
    CHECK(k.Holding());  // tentative
    k.Step(Air(490, 0.1, kFall));
    CHECK(k.phase == Phase::Free);
    CHECK_FALSE(k.Holding());
    CHECK(k.Drop(300) == 0.0f);
    k.Step(Air(300, 0.6, kFall));
    CHECK(k.phase == Phase::Free);
    k.Step(Ground(200, 1.0));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: an air attack or a jump in a fall starts a hold there") {
    Tracker k;
    k.Step(Ground(500, 0.0));
    k.Step(Air(499, 0.03, kFall));
    k.Step(Air(480, 0.1, kFall));
    REQUIRE(k.phase == Phase::Free);
    k.Step(Air(470, 0.2, kFall, true, false, false));
    CHECK(k.phase == Phase::Free);
    k.Step(Air(460, 0.3, kDouble, true, false, true));
    CHECK(k.phase == Phase::Hold);
    CHECK(k.focus0 == 460.0f);
    CHECK(k.holds == 2u);
}

TEST_CASE("jump camera: the held camera follows only a drop past the slack") {
    Tracker k;
    k.Step(Ground(100, 0.0));
    k.Step(Air(102, 0.03, kJump));
    k.Step(Air(110, 0.1, kJump));
    REQUIRE(k.phase == Phase::Hold);
    CHECK(k.Drop(91) == 0.0f);
    CHECK(k.Drop(80) == doctest::Approx(-10.0f));
}

TEST_CASE("jump camera: grabbing a ledge or a wall ends the hold") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Air(2, 0.03, kJump));
    k.Step(Air(10, 0.05, kJump));
    REQUIRE(k.phase == Phase::Hold);
    k.Step(Air(120, 0.5, kHang, false, false));
    CHECK(k.phase == Phase::Hold);
    k.Step(Air(120, 0.8, kHang, false, false));
    CHECK(k.phase == Phase::Free);
    k.Step(Ground(150, 1.5));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: a hold never lasts forever") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Air(10, 0.05, kJump));
    k.Step(Air(10, kMaxHold + 1.0, kJump));
    CHECK(k.phase == Phase::Free);
}

TEST_CASE("jump camera: move state names") {
    CHECK(IsSlamName("+0x18 Heavy - Air Slam - Fall"));
    CHECK(IsSlamName("+0x18 Melee - Air Combo 4 - Fall"));
    CHECK_FALSE(IsSlamName("+0x18 Melee - Air Combo 1"));
    CHECK_FALSE(IsSlamName("+0x18 Jump - Fall"));
    CHECK_FALSE(IsSlamName(nullptr));
    CHECK(IsJumpName("+0x18 Jump"));
    CHECK(IsJumpName("+0x18 Jump - Double"));
    CHECK_FALSE(IsJumpName("+0x18 Jump - Fall"));
    CHECK_FALSE(IsJumpName("+0x18 Dark - Fall"));
    CHECK_FALSE(IsJumpName("+0x18 Scythe - Air Combo 1"));
    CHECK_FALSE(IsJumpName(""));
    CHECK_FALSE(IsJumpName(nullptr));
    CHECK(IsLaunchName("+0x18 Jump - FlipKick - Start"));
    CHECK(IsLaunchName("+0x18 Jump - FlipKick - Launch"));
    CHECK(IsLaunchName("+0x18 Jump - Flip Kick End"));
    CHECK(IsLaunchName("+0x18 Jump - Launcher Attack"));
    CHECK(IsLaunchName("+0x18 Heavy - SP - Axe - Strike JF - Launch"));
    CHECK(IsLaunchName("+0x18 Heavy - SP Air - Hammer - Intro Base"));
    CHECK(IsLaunchName("+0x18 Melee - Godfist - Upper A"));
    CHECK(IsLaunchName("+0x18 Scythe - Double Uppercut"));
    CHECK_FALSE(IsLaunchName("+0x18 GhostHook - Zip Air Launch"));
    CHECK_FALSE(IsLaunchName("+0x18 Traversal WallRun Vertical Jump - Attack"));
    CHECK_FALSE(IsLaunchName("+0x18 Scythe - Combo 1"));
    CHECK_FALSE(IsLaunchName("+0x18 Jump"));
    CHECK_FALSE(IsLaunchName(nullptr));
    CHECK(IsEvadeName("+0x18 Evade - Dash"));
    CHECK(IsEvadeName("+0x18 Dark - Dash Forward"));
    CHECK_FALSE(IsEvadeName("+0x18 Evade - Switch - Air"));
    CHECK_FALSE(IsEvadeName("+0x18 Jump"));
    CHECK(IsTraversalName("+0x18 Traversal LedgeGrab"));
    CHECK(IsGroundName("+0x18 Land"));
    CHECK(IsGroundName("+0x18 Gun1H - Land"));
    CHECK(IsGroundName("+0x18 Idle - Move"));
    CHECK_FALSE(IsGroundName("+0x18 Jump"));
    CHECK_FALSE(IsGroundName("+0x18 Scythe - Air Combo 1"));
    CHECK_FALSE(IsTraversalName("+0x18 Melee - Air Combo 1"));
}

namespace {
// Runs a release at 60 FPS with the game's camera settling from (z0, p0) by (dZ, dP) over `settle` s after landing;
// returns the largest move of the rendered camera (game + correction) against landing in the first 0.5 s, and how
// long the release lasted.
struct ReleaseRun {
    float maxDz = 0, maxDp = 0;
    double length = 0;
};
ReleaseRun RunRelease(float dZ, float dP, double settle, float heldDz = 0.0f, float heldDp = 0.0f) {
    const float z0 = 100.0f, p0 = -15.0f;
    Release r;
    r.Begin(0.0, z0 + heldDz, p0 + heldDp, z0, p0);
    ReleaseRun out;
    for (int i = 1; i < 600; ++i) {
        double t = i / 60.0;
        float k = settle > 0 ? static_cast<float>(std::min(1.0, t / settle)) : 1.0f;
        float gz = z0 + dZ * k, gp = p0 + dP * k;
        if (!r.Step(t, gz, gp)) {
            out.length = t;
            break;
        }
        if (t <= 0.5) {
            out.maxDz = std::max(out.maxDz, std::fabs(gz + r.dz - (z0 + heldDz)));
            out.maxDp = std::max(out.maxDp, std::fabs(gp + r.dp - (p0 + heldDp)));
        }
    }
    return out;
}
}  // namespace

TEST_CASE("jump camera: the release keeps the view still while the game's camera settles after landing") {
    for (double settle : {0.1, 0.2, 0.3, 0.45}) {  // the game's camera turns 7 degrees and drops 4 after landing
        ReleaseRun r = RunRelease(-4.0f, 7.0f, settle);
        CHECK(r.maxDz < 1.0f);
        CHECK(r.maxDp < 0.5f);
        CHECK(r.length > 0.0);  // it ends (blended out)
        CHECK(r.length < Release::kStillMax + Release::kResidualBlend + Release::kRampIn + 0.1);
    }
    // A correction still held at landing (held 6 above, 3 degrees down) is released the same way.
    ReleaseRun r = RunRelease(2.0f, -5.0f, 0.3, 6.0f, -3.0f);
    CHECK(r.maxDz < 1.0f);
    CHECK(r.maxDp < 0.5f);
}

TEST_CASE("jump camera: the release starts blending at once when the game's camera goes far (view turned)") {
    Release r;
    r.Begin(0.0, 100.0f, -15.0f, 100.0f, -15.0f);
    float gp = -15.0f;
    double t = 0;
    for (int i = 1; i < 30 && !r.blending; ++i) {  // the player turns the view up fast (90 degrees / s)
        t = i / 60.0;
        gp += 1.5f;
        r.Step(t, 100.0f, gp);
    }
    CHECK(r.blending);
    CHECK(std::fabs(r.dp) == doctest::Approx(Release::kMaxP).epsilon(0.2));  // handed over where it then was
    float before = gp + r.dp;
    r.Step(t + 1.0 / 60.0, 100.0f, gp);
    CHECK(std::fabs(gp + r.dp - before) < 0.1f);  // no step when blending starts
}

TEST_CASE("jump camera: landing out of an air attack (game camera far from the held one) stays still") {
    // run35 round 2: the game's camera 45 units above and 23 degrees off the held view at landing, then settling
    // 7.6 degrees; round 4 (slam): 12 degrees, settling; round 3: 14 degrees turned toward Death, game still.
    struct Case {
        float heldDz, heldDp, settleDz, settleDp;
        double settle;
    };
    for (Case c : {Case{-45.0f, -23.0f, -0.2f, 7.6f, 0.3}, Case{-4.0f, -12.0f, 3.0f, 10.0f, 0.4},
                   Case{0.0f, 14.0f, 0.0f, 0.0f, 0.0}, Case{-20.0f, 15.0f, 2.0f, -6.0f, 0.15}}) {
        ReleaseRun r = RunRelease(c.settleDz, c.settleDp, c.settle, c.heldDz, c.heldDp);
        CHECK(r.maxDz < 1.0f);
        CHECK(r.maxDp < 0.5f);
        CHECK(r.length > 0.0);
    }
}

TEST_CASE("jump camera: the release's rest goes along with the view's own turning and travel") {
    Release r;
    r.Begin(0.0, 80.0f, -5.0f, 100.0f, -15.0f);  // held 20 below, 10 up
    double t = 0;
    for (int i = 1; i <= 40; ++i) {  // settles (game still)
        t = i / 60.0;
        r.Step(t, 100.0f, -15.0f);
    }
    REQUIRE(r.blending);
    float yaw = 0;
    for (int i = 0; i < 30 && r.active; ++i) {  // the player turns the view 2 degrees per frame
        t += 1.0 / 60.0;
        yaw += 2.0f;
        r.Step(t, 100.0f, -15.0f, yaw);
    }
    CHECK_FALSE(r.active);  // absorbed within the turn (40 degrees), long before the slow blend would end
    CHECK(t < 1.4);
    Release m;
    m.Begin(0.0, 80.0f, -5.0f, 100.0f, -15.0f);
    for (int i = 1; i <= 40; ++i) m.Step(i / 60.0, 100.0f, -15.0f);
    float x = 0;
    t = 40 / 60.0;
    for (int i = 0; i < 60 && m.active; ++i) {  // Death runs: the camera travels 6 units per frame
        t += 1.0 / 60.0;
        x += 6.0f;
        m.Step(t, 100.0f, -15.0f, 0.0f, x, 0.0f);
    }
    CHECK_FALSE(m.active);
}

TEST_CASE("jump camera: a launch's first frames on the take-off ground don't lift the camera") {
    Tracker k;
    k.Step(Ground(0, 0.0, kCombo1));
    k.Step(Ground(2, 0.03, kFlipStart));  // grounded flag still set while the animation lifts him a little
    k.Step(Ground(4, 0.06, kFlipStart));
    REQUIRE(k.phase == Phase::Hold);
    CHECK(k.lift == 0.0f);
    CHECK(k.Drop(4) == 0.0f);
    k.Step(Air(40, 0.3, kFlipLaunch, true, false));
    Frame hit = Ground(30, 0.5, kFlipLaunch);  // lands on a step 30 above, still in the launch state
    hit.inAir = true;
    k.Step(hit);
    CHECK(k.lift == doctest::Approx(30.0f));
}

TEST_CASE("jump camera: release ease") {
    CHECK(EaseOutWeight(0.0f) == 1.0f);
    CHECK(EaseOutWeight(0.5f) == doctest::Approx(0.5f));
    CHECK(EaseOutWeight(1.0f) == 0.0f);
    CHECK(EaseOutWeight(2.0f) == 0.0f);
}

TEST_CASE("jump camera: the grounded flag alone (stairs, slopes) never holds") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    double t = 0.03;
    for (float h = 0; h <= 200; h += 10, t += 0.03) {  // walking up stairs: the flag reads clear between the steps
        k.Step(Air(h, t, kRun, false, false));
        CHECK_FALSE(k.Holding());
        k.Step(Ground(h + 5, t + 0.015));
        CHECK_FALSE(k.Holding());
    }
    CHECK(k.holds == 0u);
}

TEST_CASE("jump camera: rolls up and down stairs never hold") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    double t = 0.03;
    for (int roll = 0; roll < 3; ++roll) {  // a roll up the stairs, grounded flag clear (even with InAir)
        for (int i = 0; i < 20; ++i, t += 0.03) {
            k.Step(Air(roll * 60.0f + i * 3.0f, t, kRoll, i % 2 == 0, false));
            CHECK_FALSE(k.Holding());
        }
        k.Step(Ground(roll * 60.0f + 60.0f, t));
        t += 0.03;
    }
    for (int i = 0; i < 20; ++i, t += 0.03) {  // a roll down
        k.Step(Air(180.0f - i * 3.0f, t, kRoll, false, false));
        CHECK_FALSE(k.Holding());
    }
    CHECK(k.holds == 0u);
}

TEST_CASE("jump camera: walking down stairs (short fall states) is let go at once") {
    Tracker k;
    k.Step(Ground(200, 0.0));
    k.Step(Air(198, 0.03, kFall));  // stepped off a stair: fall state
    k.Step(Air(190, 0.06, kFall));
    CHECK_FALSE(k.Holding());
    k.Step(Ground(185, 0.09));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: a jump up the stairs is held, then the hold ends on the higher step") {
    Tracker k;
    k.Step(Ground(100, 0.0));
    k.Step(Air(103, 0.03, kJump));
    k.Step(Air(150, 0.2, kJump));
    REQUIRE(k.phase == Phase::Hold);
    k.Step(Air(170, 0.4, kJump));
    k.Step(Ground(160, 0.6, kLand));  // landed 60 above the take-off
    CHECK(k.phase == Phase::Ground);
    CHECK(k.groundFocus == 160.0f);
    k.Step(Air(163, 1.0, kJump));  // the next jump takes off from there
    CHECK(k.focus0 == 160.0f);
}

TEST_CASE("jump camera: a jump down the stairs follows Death down past the slack") {
    Tracker k;
    k.Step(Ground(200, 0.0));
    k.Step(Air(203, 0.03, kJump));
    k.Step(Air(230, 0.2, kJump));
    REQUIRE(k.phase == Phase::Hold);
    k.Step(Air(150, 0.6, kJump));
    CHECK(k.Drop(150) == doctest::Approx(-40.0f));
    k.Step(Ground(140, 0.7, kLand));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: an attack landing on a higher step lifts the held camera to that ground") {
    Tracker k;
    k.Step(Ground(100, 0.0));
    k.Step(Air(103, 0.03, kJump));
    k.Step(Air(160, 0.3, kAirCombo, true, true));
    REQUIRE(k.phase == Phase::Hold);
    CHECK(k.Drop(160) == 0.0f);
    Frame hit = Ground(140, 0.5, kAirCombo);  // touches the ground 40 above take-off, still in the attack
    hit.airAttack = true;
    k.Step(hit);
    CHECK(k.phase == Phase::Hold);
    CHECK(k.Drop(140) == doctest::Approx(40.0f));
    k.Step(Ground(140, 0.7, kLand));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: combo jump finisher (attack, attack, jump: flip kick) is held still to the landing") {
    Tracker k;
    k.Step(Ground(0, 0.0, kCombo1));
    k.Step(Ground(0, 0.3, kCombo2));
    CHECK_FALSE(k.Holding());
    k.Step(Ground(0, 0.6, kFlipStart));  // grounded flag still set, no air flags
    CHECK(k.phase == Phase::Hold);
    double t = 0.63;
    float h = 0;
    for (int i = 0; i < 15; ++i, t += 0.03) {  // up ...
        h += 6;
        k.Step(Air(h, t, kFlipLaunch, false, false));
        CHECK(k.phase == Phase::Hold);
        CHECK(k.Drop(h) == 0.0f);
    }
    for (int i = 0; i < 12; ++i, t += 0.03) {  // ... an end state without flags, and down below the take-off
        h -= 9;
        k.Step(Air(h, t, i < 6 ? kFlipEnd : 99, false, false));
        CHECK(k.phase == Phase::Hold);
        CHECK(k.Drop(h) == 0.0f);  // no following down, like a slam
    }
    CHECK(k.holds == 1u);
    k.Step(Ground(h, t, kLand));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: an attack state without air flags on the way down stays held") {
    Tracker k;
    k.Step(Ground(100, 0.0, kCombo1));
    k.Step(Air(102, 0.03, kJump));
    k.Step(Air(150, 0.3, kJump));
    REQUIRE(k.phase == Phase::Hold);
    double t = 0.33;
    float h = 150;
    for (int i = 0; i < 15; ++i, t += 0.03) {  // falling fast in a state without flags
        h -= 5.0f;
        k.Step(Air(h, t, kCombo2, false, false));
        CHECK(k.Holding());
    }
    k.Step(Ground(100, t, kLand));
    CHECK(k.phase == Phase::Ground);
}

TEST_CASE("jump camera: a jump up the stairs ends on the step though the grounded flag stays clear") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Air(2, 0.03, kJump));
    k.Step(Air(40, 0.2, kJump));
    REQUIRE(k.phase == Phase::Hold);
    k.Step(Air(60, 0.4, kJump));
    k.Step(Air(70, 0.5, kLand, false, false));  // landed on a higher step, flag clear
    CHECK(k.phase == Phase::Ground);
    double t = 0.53;
    for (float h = 70; h < 230; h += 4, t += 0.03) {  // runs on up the stairs (flag clear between steps)
        k.Step(Air(h, t, kIdleMove, false, false));
        CHECK_FALSE(k.Holding());
    }
    CHECK(k.holds == 1u);
}

TEST_CASE("jump camera: a state without air flags that carries Death up (not named) ends the hold") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Air(2, 0.03, kJump));
    k.Step(Air(40, 0.2, kJump));
    REQUIRE(k.phase == Phase::Hold);
    double t = 0.23;
    float h = 40;
    for (int i = 0; i < 12 && k.Holding(); ++i, t += 0.03) {
        h += 4.0f;
        k.Step(Air(h, t, 99, false, false));
    }
    CHECK(k.phase == Phase::Free);
    CHECK(t < 0.23 + kOffAir + 0.1);
}

TEST_CASE("jump camera: the height correction is limited") {
    CHECK(ClampHold(-400.0f) == -kMaxHoldDz);
    CHECK(ClampHold(400.0f) == kMaxHoldDz);
    CHECK(ClampHold(30.0f) == 30.0f);
}

TEST_CASE("jump camera: Death never leaves the held view") {
    const float fov = 45.0f, limit = kFrameShare * 0.5f * fov;  // 13.5 degrees
    // The game looks up 20 degrees at Death (he sits 2 below its center); the held view keeps the take-off pitch,
    // 20 lower: he would sit 18 above center. Turned up by 18 - (-2) - limit.
    float dp = -20.0f;
    float turn = KeepInFrame(10.0f, 8.0f, 8.0f, fov, dp);
    CHECK(turn == doctest::Approx(20.0f - limit));
    CHECK((8.0f - (10.0f + dp)) - (8.0f - 10.0f) == doctest::Approx(limit));
    // Small differences are left alone (the hold keeps its pitch).
    dp = -5.0f;
    CHECK(KeepInFrame(10.0f, 8.0f, 8.0f, fov, dp) == 0.0f);
    CHECK(dp == -5.0f);
    // A held camera far above a falling Death: turned down.
    dp = 0.0f;
    turn = KeepInFrame(-10.0f, -12.0f, -40.0f, fov, dp);
    CHECK(turn == doctest::Approx(-(28.0f - limit)));
    // A launch far above the held camera (launch from a low camera, game pitched up 30): turned up to keep him in.
    dp = -30.0f;
    turn = KeepInFrame(30.0f, 28.0f, 45.0f, fov, dp);
    CHECK(turn > 0.0f);
    CHECK((45.0f - (30.0f + dp)) - (28.0f - 30.0f) == doctest::Approx(limit));
}

TEST_CASE("jump camera: a slam keeps the camera still all the way down, then lands") {
    Tracker k;
    k.Step(Ground(100, 0.0));
    k.Step(Air(103, 0.03, kJump));
    k.Step(Air(140, 0.25, kJump));
    REQUIRE(k.phase == Phase::Hold);
    k.Step(Air(150, 0.35, kSlamStart, true, true));
    CHECK(k.Drop(150) == 0.0f);
    // The slam's fall state without air flags, dropping fast and far below take-off (slam off a ledge).
    double t = 0.4;
    for (float h = 140; h > 20; h -= 15, t += 0.03) {
        k.Step(Air(h, t, kSlamFall, false, false));
        CHECK(k.phase == Phase::Hold);
        CHECK(k.Drop(h) == 0.0f);  // no following down during the slam
    }
    CHECK(k.holds == 1u);
    Frame strike = Ground(20, t + 0.05, kSlamStrike);
    strike.slam = true;
    k.Step(strike);
    CHECK(k.phase == Phase::Ground);  // landed: the release ease takes over
    CHECK(k.Drop(20) == 0.0f);
}

TEST_CASE("jump camera: a slam's fall state on the ground (grounded flag clear) still ends the hold") {
    Tracker k;
    k.Step(Ground(0, 0.0));
    k.Step(Air(5, 0.03, kJump));
    k.Step(Air(40, 0.3, kSlamStart, true, true));
    k.Step(Air(20, 0.4, kSlamFall, false, false));
    k.Step(Air(0, 0.45, kSlamFall, false, false));
    CHECK(k.phase == Phase::Hold);
    k.Step(Air(0, 0.5, kSlamFall, false, false));  // stopped going down
    k.Step(Air(0, 0.5 + kOffAir + 0.01, kSlamFall, false, false));
    CHECK(k.phase == Phase::Free);
}

TEST_CASE("jump camera: a slam keeps the drop it had when it started") {
    Tracker k;
    k.Step(Ground(100, 0.0));
    k.Step(Air(103, 0.03, kJump));
    k.Step(Air(110, 0.1, kJump));
    k.Step(Air(80, 0.5, kJump));  // jumped off a ledge: followed down past the slack
    CHECK(k.Drop(80) == doctest::Approx(-10.0f));
    k.Step(Air(80, 0.55, kSlamStart, true, true));
    k.Step(Air(0, 0.7, kSlamFall, false, false));
    CHECK(k.Drop(0) == doctest::Approx(-10.0f));
}

TEST_CASE("jump camera: a slam from a fall starts a hold and holds it") {
    Tracker k;
    k.Step(Ground(500, 0.0));
    k.Step(Air(499, 0.03, kFall));
    k.Step(Air(480, 0.1, kFall));
    REQUIRE(k.phase == Phase::Free);
    k.Step(Air(470, 0.2, kSlamFall, false, false));  // slam state without AirAttack
    CHECK(k.phase == Phase::Hold);
    k.Step(Air(300, 0.4, kSlamFall, false, false));
    CHECK(k.Drop(300) == 0.0f);
}
