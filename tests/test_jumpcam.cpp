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
// Runs a release at `fps` from a held camera (heldDz / heldDp off the game's at landing) while the game's camera moves
// as `game(t, z, p)` says; returns the largest one-frame step of the rendered pitch / height, when the rendered camera
// came within 1 deg / 2 units of the game's for good, whether the correction ever changed sign, and when it ended.
struct ReleaseRun {
    float maxStepP = 0, maxStepZ = 0;
    double caught = 0, length = -1;
    bool crossed = false;
};
template <class Game>
ReleaseRun RunRelease(float heldDz, float heldDp, Game game, double fps = 60.0) {
    float gz = 100.0f, gp = -15.0f;
    game(0.0, gz, gp);
    Release r;
    r.Begin(0.0, gz + heldDz, gp + heldDp, gz, gp);
    ReleaseRun out;
    float lastZ = gz + heldDz, lastP = gp + heldDp;
    for (int i = 1; i < static_cast<int>(fps * 5); ++i) {
        double t = i / fps;
        game(t, gz, gp);
        bool on = r.Step(t, gz, gp);
        float z = gz + r.dz, p = gp + r.dp;
        out.maxStepP = std::max(out.maxStepP, std::fabs(p - lastP));
        out.maxStepZ = std::max(out.maxStepZ, std::fabs(z - lastZ));
        if (r.dp * heldDp < 0.0f || r.dz * heldDz < 0.0f) out.crossed = true;
        if (std::fabs(r.dp) > 1.0f || std::fabs(r.dz) > 2.0f) out.caught = t;
        lastZ = z;
        lastP = p;
        if (!on) {
            out.length = t;
            break;
        }
    }
    return out;
}
auto Still = [](double, float&, float&) {};
}  // namespace

TEST_CASE("jump camera: the release catches up within a second, without a step") {
    // Landing offsets measured 2026-12-12 with the old release: air combo 21 deg, slam 15, running jump 10 units + 10 deg.
    for (float dp : {-21.0f, -15.0f, 10.0f, 5.0f, 1.0f})
        for (float dz : {0.0f, -10.0f, 12.0f, 45.0f}) {
            for (double fps : {60.0, 30.0}) {
                ReleaseRun r = RunRelease(dz, dp, Still, fps);
                CAPTURE(dp);
                CAPTURE(dz);
                CAPTURE(fps);
                CHECK(r.caught <= 1.0);
                CHECK(r.length > 0.0);   // it ends
                CHECK(r.length < 2.0);  // over once under 0.02 deg / 0.05 units
                CHECK_FALSE(r.crossed);  // no overshoot
                CHECK(r.maxStepP <= Release::kMaxRate / fps + 1e-3f);
                CHECK(r.maxStepZ < 100.0f / fps);  // 45 units: under 1.7 units a frame at 60 fps
            }
        }
    ReleaseRun r = RunRelease(0.0f, -21.0f, Still);
    CHECK(r.maxStepP < 0.8f);  // well under the game's own snaps (3.5-8.6 deg per frame)
}

TEST_CASE("jump camera: the game's settle toward the held view is taken out, not shown") {
    // Air combo (2026-12-12): the game's camera 21 deg above the held one at landing, then a 7 deg one-frame snap and a
    // 6 deg settle toward it over 0.3 s. The rendered view only moves toward the game's, never back.
    auto settle = [](double t, float&, float& p) { p = -15.0f + (t >= 1.0 / 60 ? -7.0f : 0.0f) - 6.0f * static_cast<float>(std::min(t, 0.3) / 0.3); };
    ReleaseRun r = RunRelease(0.0f, -21.0f, settle);
    CHECK(r.maxStepP < 0.8f);
    CHECK(r.caught < 0.9);  // the settle did part of the way
    CHECK_FALSE(r.crossed);
    // Rendered pitch: from -36 up to -28, monotonic.
    Release m;
    m.Begin(0.0, 100.0f, -36.0f, 100.0f, -15.0f);
    float last = -36.0f, gp = -15.0f;
    for (int i = 1; i < 120; ++i) {
        double t = i / 60.0;
        float unusedZ = 100.0f;
        settle(t, unusedZ, gp);
        if (!m.Step(t, 100.0f, gp)) break;
        float p = gp + m.dp;
        CHECK(p >= last - 1e-4f);
        last = p;
    }
}

TEST_CASE("jump camera: a game snap away from the view is spread over frames") {
    auto snap = [](double t, float&, float& p) { p = t >= 0.2 ? -5.0f : -15.0f; };  // 10 deg up in one frame
    ReleaseRun r = RunRelease(0.0f, -3.0f, snap);
    CHECK(r.maxStepP <= Release::kMaxRate / 60.0f + 1e-3f);
    CHECK(r.length > 0.0);
    CHECK(r.length < 2.0);
}

TEST_CASE("jump camera: the player's own view turns pass during the release") {
    // The player turns the view up at 20 deg/s and Death walks down a slope (the game's camera drops 60 units/s): the
    // rendered camera follows those moves at once (away from the held view) and the release still ends in time.
    auto turn = [](double t, float& z, float& p) {
        p = -15.0f + 20.0f * static_cast<float>(std::min(t, 1.0));
        z = 100.0f - 60.0f * static_cast<float>(std::min(t, 1.0));
    };
    Release r;
    r.Begin(0.0, 110.0f, -25.0f, 100.0f, -15.0f);  // held 10 above, 10 deg down
    float gz = 100.0f, gp = -15.0f, lastP = -25.0f, lastZ = 110.0f;
    double end = -1;
    for (int i = 1; i < 180; ++i) {
        double t = i / 60.0;
        turn(t, gz, gp);
        bool on = r.Step(t, gz, gp);
        float p = gp + r.dp, z = gz + r.dz;
        if (t > 0.1 && t < 0.9) {
            CHECK(p > lastP);  // turns up with the player's turn
            CHECK(z < lastZ);  // goes down with Death
        }
        lastP = p;
        lastZ = z;
        if (!on) {
            end = t;
            break;
        }
    }
    CHECK(end > 0.0);
    CHECK(end < 2.0);
}

TEST_CASE("jump camera: the release starts at rest and ends on the game's camera") {
    Release r;
    r.Begin(0.0, 90.0f, -30.0f, 100.0f, -15.0f);
    r.Step(1.0 / 60, 100.0f, -15.0f);
    CHECK(std::fabs(r.dp + 15.0f) < 0.1f);  // the first frame barely moves
    CHECK(std::fabs(r.dz + 10.0f) < 0.1f);
    double t = 1.0 / 60;
    while (r.Step(t += 1.0 / 60, 100.0f, -15.0f)) {}
    CHECK(r.dz == 0.0f);
    CHECK(r.dp == 0.0f);
    CHECK_FALSE(r.Step(t + 0.1, 100.0f, -15.0f));
    // A long frame (hitch) doesn't blow up the ease.
    Release h;
    h.Begin(0.0, 100.0f, -35.0f, 100.0f, -15.0f);
    h.Step(1.3, 100.0f, -15.0f);
    CHECK(std::fabs(h.dp) <= 20.0f);
    CHECK(h.dp <= 0.0f);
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

TEST_CASE("jump camera: Teleport Slash's dash is no take-off") {
    // Seen in game: "Wrath - Teleport Slash - Dash Strike2", flags InAir off / AirAttack on, grounded, Death +69 in
    // one update; the hold kept the old height (view from 53 below) and then stepped up 55 in one frame.
    CHECK(IsTeleportName("+0x18 Wrath - Teleport Slash - Dash Strike3"));
    CHECK_FALSE(IsTeleportName("+0x18 Evade - Dash"));
    CHECK_FALSE(IsTeleportName(nullptr));
    Tracker k;
    k.Step(Ground(100, 0.0));
    Frame dash = Ground(169, 0.02, 30);
    dash.airAttack = true;
    dash.teleport = true;
    k.Step(dash);
    CHECK(k.phase == Phase::Ground);
    CHECK_FALSE(k.Holding());
    dash.now = 0.5;
    k.Step(dash);
    CHECK_FALSE(k.Holding());
    k.Step(Ground(160, 1.6, kIdleMove));
    CHECK(k.holds == 0u);
    // A jump afterwards takes off from the new height.
    k.Step(Air(162, 2.0, kJump));
    CHECK(k.Holding());
    CHECK(k.focus0 == 160.0f);
}
