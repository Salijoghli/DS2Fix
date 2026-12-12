#pragma once
// Pole jump help (fixes/polejump.cpp applies it; tests/test_polejump.cpp): the decision, free of game types.
//
// On a pole (Traversal PoleClimb) the game jumps off only with the stick pointing away from the pole (the controller's
// stick quadrant 3: the stick's camera-relative direction behind Death) and Jump; but the pole update reads the raw
// stick in the same frame and starts a climb (vertical stick over 0.5) or a move around the pole (sideways over 0.9),
// which wins over the jump. Jump with the stick at rest does nothing at all.
//   A (block):  while a Jump press is fresh (the press frame and kWindow after it) and the stick points away from the
//               pole (quadrant 3), the pole update sees the stick's vertical part at rest: no climb, the jump fires.
//               Its sideways part stays: sideways over 0.9 leans / moves around the pole, and from a lean the game's
//               own Jump moves win (the wall run off a pole beside a wall: LeanLeft / LeanRight + Jump; v0.7.2 hid the
//               whole stick and that wall run never came, the intro's Z0_CF_Rm04 pillar). Every other stick direction
//               keeps the game's moves (the side jumps need quadrants 1 / 2).
//               Only for a stick that left rest in the press frame or after it (`lead`, kLead = 0): one frame of stick
//               before the press already starts a climb (MoveUp / MoveDown), the game's JumpBack is not reachable from
//               a climb, and the block only stopped the climb for kWindow (game test 2026-12-12, RN02a pillar, block
//               forced for any lead: stick 0 ms before Jump -> JumpBack; 16-50 ms and 0.5 s -> MoveUp > Idle >
//               MoveUp or the climb, never a jump); there the game's own move stays.
//   B (feed):   Jump pressed with the stick at rest feeds a full stick pointing away from the pole for as long as Jump
//               stays held within kWindow (and the stick stays at rest); the pole update sees none of the fed stick
//               (no climb, no lean): with the stick at rest no game move needs it.
#include <cmath>

namespace polejumplogic {
constexpr double kWindow = 0.25;   // seconds after a Jump press that count as "with Jump"
constexpr float kRest = 0.2f;      // dead-zoned stick length below this = at rest
constexpr int kAway = 3;           // the controller's stick quadrant "behind Death" (135..225 degrees)
constexpr double kLead = 0.0;      // A: the stick may leave rest at most this long before the Jump press

struct State {
    double pressAt = -1e9;  // time of the last Jump press on the pole
    bool feeding = false;   // B: this press feeds the away stick
    double offAt = -1e9;    // when the stick last left rest (on this pole)
    bool off = false;       // the stick was off rest in the last frame
};

struct In {
    bool onPole = false;
    bool jumpDown = false;      // this frame
    bool jumpPrevDown = false;  // the previous frame's state
    float stickX = 0, stickY = 0;  // dead-zoned move stick
    int quadrant = 0;           // the game's stick quadrant this frame
    double now = 0;
    bool helpA = true, helpB = true;
    double lead = kLead;        // A: see kLead
};

struct Out {
    bool feed = false;        // B: write the away stick into this frame's controller state
    bool blockClimb = false;  // A / B: the pole update sees the stick's vertical part at rest this frame
    bool blockSide = false;   // B: ... and its sideways part (the fed stick; a real stick keeps it)
    bool press = false;       // a Jump press on the pole this frame
};

inline bool AtRest(float x, float y) { return x * x + y * y < kRest * kRest; }

inline Out Step(State& s, const In& in) {
    Out o;
    if (!in.onPole) {
        s = State{};
        return o;
    }
    const bool rest = AtRest(in.stickX, in.stickY);
    if (!rest && !s.off) s.offAt = in.now;
    s.off = !rest;
    if (in.jumpDown && !in.jumpPrevDown) {
        o.press = true;
        s.pressAt = in.now;
        s.feeding = in.helpB && rest;
    }
    const bool fresh = in.now - s.pressAt <= kWindow && in.now >= s.pressAt;
    if (s.feeding && !(fresh && in.jumpDown && rest)) s.feeding = false;
    o.feed = s.feeding;
    const int quadrant = o.feed ? kAway : in.quadrant;
    const bool withJump = s.offAt >= s.pressAt - in.lead;  // the stick left rest with the press, not long before
    o.blockClimb = fresh && quadrant == kAway && (o.feed || (in.helpA && !rest && withJump));
    o.blockSide = o.blockClimb && o.feed;
    return o;
}

// v with its z dropped, unit length; false when it is (nearly) vertical.
inline bool Horizontal(const float v[3], float out[3]) {
    float len = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    if (!(len > 1e-3f)) return false;
    out[0] = v[0] / len;
    out[1] = v[1] / len;
    out[2] = 0;
    return true;
}

// The stick (x, y) whose world direction x * right + y * fwd (camera axes, horizontal, unit length; fwd = the axis stick y moves along)
// points along -facing (behind Death, away from the pole). Unit length; false when the basis is degenerate.
inline bool AwayStick(const float facing[3], const float right[3], const float fwd[3], float& x, float& y) {
    float bx = -facing[0], by = -facing[1], bz = -facing[2];
    x = bx * right[0] + by * right[1] + bz * right[2];
    y = bx * fwd[0] + by * fwd[1] + bz * fwd[2];
    float len = std::sqrt(x * x + y * y);
    if (!(len > 1e-3f)) return false;
    x /= len;
    y /= len;
    return true;
}
}  // namespace polejumplogic
