// Accessibility input options (accessinputlogic.h): toggle latch, hold-to-mash repeat, controller remapping, auto-run,
// aim assist and camera keys.
#include <doctest/doctest.h>

#include <string>

#include <cmath>
#include <cstring>

#include "accessinputlogic.h"

using namespace accessinput;

TEST_CASE("latch: each press flips, releases do nothing, not allowed passes the button and clears") {
    latch::State s;
    CHECK_FALSE(latch::Step(s, false, true));
    CHECK(latch::Step(s, true, true));   // press: on
    CHECK(latch::Step(s, true, true));   // still held: on
    CHECK(latch::Step(s, false, true));  // released: stays on
    CHECK_FALSE(latch::Step(s, true, true));   // next press: off
    CHECK_FALSE(latch::Step(s, false, true));
    CHECK(latch::Step(s, true, true));  // on again
    // Leaving gameplay: the button as it is, the toggle dropped.
    CHECK_FALSE(latch::Step(s, false, false));
    CHECK_FALSE(s.on);
    CHECK(latch::Step(s, true, false));  // held there: passes as held
    // Allowed again while still held: no new press, stays off until the next press.
    CHECK_FALSE(latch::Step(s, true, true));
    CHECK_FALSE(latch::Step(s, false, true));
    CHECK(latch::Step(s, true, true));
}

TEST_CASE("mash: a held button counts every period, real presses restart the wait") {
    mash::State s;
    const double p = mash::kPeriod;
    CHECK_FALSE(mash::Step(s, true, true, 0.0));       // the real press: the game counts it
    CHECK_FALSE(mash::Step(s, true, false, p * 0.5));  // too soon
    CHECK(mash::Step(s, true, false, p));              // one period later: counted
    CHECK_FALSE(mash::Step(s, true, false, p * 1.5));
    CHECK(mash::Step(s, true, false, p * 2.0 + 0.001));
    // About 10 per second over a second of frames at 60 FPS.
    int n = 0;
    for (int f = 1; f <= 60; ++f) n += mash::Step(s, true, false, 1.0 + f / 60.0) ? 1 : 0;
    CHECK(n >= 9);
    CHECK(n <= 10);
    CHECK_FALSE(mash::Step(s, false, false, 3.0));  // released
    CHECK_FALSE(s.held);
    // Held from before the prompt (no press seen): counts after one period.
    CHECK_FALSE(mash::Step(s, true, false, 4.0));
    CHECK(mash::Step(s, true, false, 4.0 + p));
    // A real press in between restarts the wait (no double count).
    CHECK_FALSE(mash::Step(s, true, true, 4.0 + p * 1.5));
    CHECK_FALSE(mash::Step(s, true, false, 4.0 + p * 2.0));
    CHECK(mash::Step(s, true, false, 4.0 + p * 2.5));
}

TEST_CASE("mash: the game's button values pick the player's pressed bytes") {
    CHECK(mash::Candidates(0) == 1u);  // interact: +0xA83
    CHECK(mash::kPressOffsets[0] == 0xA83);
    CHECK(mash::Candidates(1) == 2u);  // jump: +0xA81
    CHECK(mash::kPressOffsets[1] == 0xA81);
    CHECK(mash::Candidates(2) == 4u);  // primary attack: +0xA88
    CHECK(mash::Candidates(3) == 8u);  // gear: +0xA8C
    CHECK(mash::Candidates(5) == 0xFu);
    CHECK(mash::Candidates(4) == 0u);
    CHECK(mash::Candidates(-1) == 0u);
}

namespace {
padremap::Pad PadWith(uint16_t buttons, uint8_t lt = 0, uint8_t rt = 0) {
    padremap::Pad p;
    p.buttons = buttons;
    p.lt = lt;
    p.rt = rt;
    return p;
}
constexpr uint16_t kA = 0x1000, kB = 0x2000, kX = 0x4000, kLB = 0x0100, kStart = 0x0010, kUp = 0x0001;
}  // namespace

TEST_CASE("padremap: names parse, unknown is Same") {
    using namespace padremap;
    CHECK(Parse(L"Same") == kSame);
    CHECK(Parse(L"") == kSame);
    CHECK(Parse(L"none") == kNone);
    CHECK(Parse(L"AutoRun") == kAutoRun);
    CHECK(Parse(L"b") == B);
    CHECK(Parse(L"DPadRight") == DRight);
    CHECK(Parse(L"RightStick") == RS);
    CHECK(Parse(L"Banana") == kSame);
    for (int i = 0; i < kCount; ++i) CHECK(Parse(kNames[i]) == i);
    Map m;
    CHECK(m.Identity());
    m.target[A] = A;
    CHECK(m.Identity());
    m.target[A] = B;
    CHECK_FALSE(m.Identity());
}

TEST_CASE("padremap: menu names and the game's glyph per button") {
    using namespace padremap;
    CHECK(std::string(ValueText(L"Same")) == "Same");
    CHECK(std::string(ValueText(L"None")) == "Nothing");
    CHECK(std::string(ValueText(L"AutoRun")) == "Auto-run");
    CHECK(std::string(ValueText(L"DPadUp")) == "D-up");
    CHECK(std::string(ValueText(L"LeftStick")) == "LS click");
    CHECK(ShownButton(A, L"Same") == A);
    CHECK(ShownButton(A, L"RB") == RB);
    CHECK(ShownButton(A, L"None") == -1);
    CHECK(ShownButton(A, L"AutoRun") == -1);
    // Face buttons and D-pad clockwise from the left in the game's textures: X 0, Y 1, B 2, A 3.
    CHECK(std::string(kIcons[X]) == "ui_Button_Face_0");
    CHECK(std::string(kIcons[Y]) == "ui_Button_Face_1");
    CHECK(std::string(kIcons[B]) == "ui_Button_Face_2");
    CHECK(std::string(kIcons[A]) == "ui_Button_Face_3");
    CHECK(std::string(kIcons[DLeft]) == "ui_Button_DPAD_0");
    CHECK(std::string(kIcons[DUp]) == "ui_Button_DPAD_1");
    CHECK(std::string(kIcons[DRight]) == "ui_Button_DPAD_2");
    CHECK(std::string(kIcons[DDown]) == "ui_Button_DPAD_3");
    for (int i = 0; i < kCount; ++i) {
        CHECK(kIcons[i] != nullptr);
        CHECK(kLabels[i] != nullptr);
    }
}

TEST_CASE("padremap: swap A and B, other buttons pass, triggers keep their analog value") {
    using namespace padremap;
    Map m;
    m.target[A] = B;
    m.target[B] = A;
    State s;
    bool ar = false;
    Pad out = Apply(s, m, PadWith(kA | kX, 100, 20), true, ar);
    CHECK(out.buttons == (kB | kX));
    CHECK(out.lt == 100);
    CHECK(out.rt == 20);  // under the press threshold, still passed as it is
    CHECK_FALSE(ar);
    out = Apply(s, m, PadWith(kB), true, ar);
    CHECK(out.buttons == kA);
    // Not active (menus): the pad as it is.
    State s2;
    out = Apply(s2, m, PadWith(kB), false, ar);
    CHECK(out.buttons == kB);
}

TEST_CASE("padremap: buttons onto triggers and back, None, AutoRun press edge") {
    using namespace padremap;
    Map m;
    m.target[LB] = LT;  // LB acts as LT
    m.target[LT] = Y;   // LT acts as Y
    m.target[DUp] = kNone;
    m.target[X] = kAutoRun;
    State s;
    bool ar = false;
    Pad out = Apply(s, m, PadWith(kLB | kUp, 200, 0), true, ar);
    CHECK(out.lt == 255);
    CHECK(out.buttons == 0x8000);  // Y from LT; LB and D-pad up gone
    CHECK_FALSE(ar);
    out = Apply(s, m, PadWith(0, 10, 0), true, ar);  // LT barely touched: not a press, no analog leak either
    CHECK(out.lt == 0);
    CHECK(out.buttons == 0);
    out = Apply(s, m, PadWith(kX), true, ar);
    CHECK(ar);  // the press
    CHECK(out.buttons == 0);
    out = Apply(s, m, PadWith(kX), true, ar);
    CHECK_FALSE(ar);  // held: no new press
    out = Apply(s, m, PadWith(0), true, ar);
    out = Apply(s, m, PadWith(kX), true, ar);
    CHECK(ar);
}

TEST_CASE("padremap: a button held while the map switches is ignored until released") {
    using namespace padremap;
    Map m;
    m.target[A] = B;
    State s;
    bool ar = false;
    // Gameplay: A held -> B.
    Pad out = Apply(s, m, PadWith(kA), true, ar);
    CHECK(out.buttons == kB);
    // A menu opens while A is still held: A must not reach the menu as a fresh press.
    out = Apply(s, m, PadWith(kA), false, ar);
    CHECK(out.buttons == 0);
    out = Apply(s, m, PadWith(kA | kStart), false, ar);
    CHECK(out.buttons == kStart);  // other buttons work
    out = Apply(s, m, PadWith(0), false, ar);  // released
    out = Apply(s, m, PadWith(kA), false, ar);
    CHECK(out.buttons == kA);  // a new press in the menu is A
    // Back to gameplay with A held: ignored until released, then remapped again.
    out = Apply(s, m, PadWith(kA), true, ar);
    CHECK(out.buttons == 0);
    out = Apply(s, m, PadWith(0), true, ar);
    out = Apply(s, m, PadWith(kA), true, ar);
    CHECK(out.buttons == kB);
}

TEST_CASE("padremap: sticks swap in gameplay only") {
    using namespace padremap;
    Map m;
    m.swapSticks = true;
    CHECK_FALSE(m.Identity());
    State s;
    bool ar = false;
    Pad in;
    in.lx = 100;
    in.ly = 200;
    in.rx = -300;
    in.ry = -400;
    Pad out = Apply(s, m, in, true, ar);
    CHECK(out.lx == -300);
    CHECK(out.ly == -400);
    CHECK(out.rx == 100);
    CHECK(out.ry == 200);
    out = Apply(s, m, in, false, ar);
    CHECK(out.lx == 100);
}

TEST_CASE("autorun: forward until Back") {
    float x = 1, y = 0;
    CHECK(autorun::KeyStick(x, y));
    CHECK(y == -1.0f);
    CHECK(x == 1.0f);  // steering kept
    y = -1;
    CHECK(autorun::KeyStick(x, y));
    y = 1;  // Back
    CHECK_FALSE(autorun::KeyStick(x, y));
    int16_t lx = 5000, ly = 0;
    CHECK(autorun::PadStick(lx, ly));
    CHECK(ly == 32767);
    CHECK(lx == 5000);
    ly = -5000;  // a little back: still running
    CHECK(autorun::PadStick(lx, ly));
    ly = -20000;
    CHECK_FALSE(autorun::PadStick(lx, ly));
}

namespace {
// The aim camera's back row for yaw / pitch (degrees, game units), as the game builds it.
void Back(float yaw, float pitch, float* b) {
    const float y = yaw * aimassist::kRad, p = pitch * aimassist::kRad;
    b[0] = std::sin(p) * std::sin(y);
    b[1] = -std::sin(p) * std::cos(y);
    b[2] = std::cos(p);
}
// The view direction (forward = -back).
void Forward(float yaw, float pitch, float* f) {
    Back(yaw, pitch, f);
    for (int i = 0; i < 3; ++i) f[i] = -f[i];
}
}  // namespace

TEST_CASE("aimassist: the yaw read back from the back row") {
    for (float yaw : {0.0f, 30.0f, 90.0f, 170.0f, -45.0f, -120.0f}) {
        float b[3];
        Back(yaw, 100.0f, b);
        CHECK(aimassist::YawOfBack(b) == doctest::Approx(yaw).epsilon(1e-4));
    }
    // Level view at yaw 0 looks along +Y.
    float f[3];
    Forward(0, 90, f);
    CHECK(f[0] == doctest::Approx(0).epsilon(1e-5));
    CHECK(f[1] == doctest::Approx(1));
    CHECK(f[2] == doctest::Approx(0).epsilon(1e-5));
}

TEST_CASE("aimassist: pulls a target inside the cone toward the view, leaves others alone") {
    const float cam[3] = {0, 0, 100};
    // Target 1000 ahead (+Y), a little to the right (+X); feet at z 0, so the level view at z 100 is on its body.
    const float feet[3] = {80, 1000, 0};
    float yaw = 0, pitch = 90;
    float want = std::atan2(-80.0f, 1000.0f) / aimassist::kRad;  // about -4.6 degrees
    auto r = aimassist::Step(cam, yaw, pitch, feet, 0.5f, 1.0f / 60);
    CHECK(r.pull);
    CHECK(r.dYaw == doctest::Approx(want).epsilon(1e-3));
    CHECK(r.dPitch == doctest::Approx(0).epsilon(1e-3));  // on its body: pitch untouched
    CHECK(yaw < 0);
    CHECK(yaw > want);  // part of the way
    CHECK(pitch == doctest::Approx(90));
    // Many frames: it gets there.
    for (int i = 0; i < 300; ++i) aimassist::Step(cam, yaw, pitch, feet, 0.5f, 1.0f / 60);
    CHECK(yaw == doctest::Approx(want).epsilon(0.05));
    // The view pointing at the target from there: the ray ends on the target's line.
    float f[3];
    Forward(yaw, pitch, f);
    CHECK(f[0] / f[1] == doctest::Approx(80.0f / 1000.0f).epsilon(0.05));

    // Outside the cone (30 degrees off): nothing.
    float y2 = 30, p2 = 90;
    r = aimassist::Step(cam, y2, p2, feet, 1.0f, 1.0f / 60);
    CHECK_FALSE(r.pull);
    CHECK(y2 == 30);
    // Strength 0: nothing.
    float y3 = 0, p3 = 90;
    CHECK_FALSE(aimassist::Step(cam, y3, p3, feet, 0.0f, 1.0f / 60).pull);
    // Too close or too far.
    const float near[3] = {0, 30, 0}, far[3] = {0, 5000, 0};
    CHECK_FALSE(aimassist::Step(cam, y3, p3, near, 1.0f, 1.0f / 60).pull);
    CHECK_FALSE(aimassist::Step(cam, y3, p3, far, 1.0f, 1.0f / 60).pull);
}

TEST_CASE("aimassist: pitch moves only when the view passes above or below the target's body") {
    const float cam[3] = {0, 0, 100};
    const float feet[3] = {0, 1000, 0};
    // Looking 5 degrees up: the ray passes 1000 * tan 5 = 87 above the camera at the target: z 187 > 160 (body top).
    float yaw = 0, pitch = 95;
    auto r = aimassist::Step(cam, yaw, pitch, feet, 1.0f, 1.0f / 60);
    CHECK(r.pull);
    CHECK(r.dPitch < 0);  // down toward the body
    float wantP = 90 + std::atan2(160.0f - 100.0f, 1000.0f) / aimassist::kRad;
    CHECK(r.dPitch == doctest::Approx(wantP - 95).epsilon(1e-3));
    CHECK(pitch < 95);
    CHECK(pitch > wantP);
    // Looking 3 degrees down: z = 100 - 52 = 48, on the body (20..160): no pitch change.
    float y2 = 0, p2 = 87;
    r = aimassist::Step(cam, y2, p2, feet, 1.0f, 1.0f / 60);
    CHECK(r.dPitch == doctest::Approx(0).epsilon(1e-4));
    CHECK_FALSE(r.pull);  // and the yaw is on it already: under the dead zone
    CHECK(p2 == 87);
}

TEST_CASE("aimassist: stronger = wider cone, faster pull") {
    CHECK(aimassist::Cone(0) < aimassist::Cone(1));
    CHECK(aimassist::Rate(0.25f) < aimassist::Rate(1));
    const float cam[3] = {0, 0, 100};
    // 9 degrees off: outside the weak cone (6 + 1.5), inside the strong one (12).
    float a = 9 * aimassist::kRad;
    const float feet[3] = {-std::sin(a) * 1000, std::cos(a) * 1000, 0};
    float y = 0, p = 90;
    CHECK_FALSE(aimassist::Step(cam, y, p, feet, 0.25f, 1.0f / 60).pull);
    CHECK(aimassist::Step(cam, y, p, feet, 1.0f, 1.0f / 60).pull);
    CHECK(y > 0);  // toward +9
    // Yaw wraps across +-180.
    CHECK(aimassist::Wrap180(350) == doctest::Approx(-10));
    CHECK(aimassist::Wrap180(-190) == doctest::Approx(170));
}

TEST_CASE("camkeys: counts per second follow the speed, fractions carry over") {
    float carry = 0;
    int total = 0;
    for (int f = 0; f < 60; ++f) total += camkeys::Counts(carry, 1, 1.0f, 1.0f / 60);
    CHECK(total >= camkeys::kCountsPerSecond - 1);
    CHECK(total <= camkeys::kCountsPerSecond + 1);
    carry = 0;
    total = 0;
    for (int f = 0; f < 60; ++f) total += camkeys::Counts(carry, -1, 0.5f, 1.0f / 60);
    CHECK(total <= -camkeys::kCountsPerSecond / 2 + 1);
    CHECK(total >= -camkeys::kCountsPerSecond / 2 - 1);
    CHECK(camkeys::Counts(carry, 0, 1.0f, 1.0f / 60) == 0);
    CHECK(carry == 0);
}

TEST_CASE("padremap: every button has a drawn glyph") {
    namespace pr = accessinput::padremap;
    for (int b = 0; b < pr::kCount; ++b) {
        CAPTURE(b);
        pr::Glyph g = pr::GlyphOf(b);
        if (g.shape == pr::GlyphShape::DPad) {
            CHECK(g.arm >= 0);
            CHECK(g.arm <= 3);
        } else {
            CHECK(std::strlen(g.text) >= 1);
            CHECK(std::strlen(g.text) <= 5);  // fits the 40 px cap
        }
    }
    CHECK(pr::GlyphOf(pr::A).shape == pr::GlyphShape::Face);
    CHECK(pr::GlyphOf(pr::DLeft).arm == 3);
    CHECK(std::string(pr::GlyphOf(pr::LB).text) == "LB");
}

TEST_CASE("mash: Press, Hold and Automatic") {
    CHECK(mash::ModeOf(L"Press") == mash::Mode::Press);
    CHECK(mash::ModeOf(L"") == mash::Mode::Press);
    CHECK(mash::ModeOf(L"hold") == mash::Mode::Hold);
    CHECK(mash::ModeOf(L"Automatic") == mash::Mode::Automatic);
    CHECK(mash::PressOffset(mash::Mode::Hold, mash::Candidates(2), -1) == -1);         // nothing held: nothing counts
    CHECK(mash::PressOffset(mash::Mode::Hold, mash::Candidates(2), 0xA88) == 0xA88);
    CHECK(mash::PressOffset(mash::Mode::Automatic, mash::Candidates(2), -1) == 0xA88);  // the prompt's own button
    CHECK(mash::PressOffset(mash::Mode::Automatic, mash::Candidates(5), -1) == 0xA83);  // any button
    CHECK(mash::PressOffset(mash::Mode::Automatic, mash::Candidates(4), -1) == -1);     // a prompt without one
}
