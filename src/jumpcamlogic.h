#pragma once
// Jump camera hold: when Death leaves the ground by a jump or an attack, the rendered camera keeps its take-off height
// and pitch until he lands (fixes/camera.cpp applies it). This is the decision part, one step per platform camera
// update, free of game types so it can be unit-tested.
//
// Take-off: the first update in which Death is in an air move state: InAir / AirAttack flag, a launch (IsLaunchName)
// or a slam on its way down. The platform camera's grounded flag alone is not one (it reads clear during rolls and on
// stairs and slopes, where the game's own camera must follow Death), and a roll / dodge (IsEvadeName) never starts a
// hold, nor does a teleport attack (IsTeleportName). The take-off height is Death's height on the last update that
// was not a take-off. The camera is held from that update on ("tentative"); the take-off is then
//  - a jump or an attack when an AirAttack move state shows up or Death rises kRise above his take-off height: held
//    until he lands;
//  - a fall (walked off a ledge, down stairs, knocked off) when he drops kDrop below it first: released, the game's
//    camera follows the fall as always. A jump or an air attack later in that fall (a move state named "Jump ..."
//    that isn't a fall state, or an AirAttack one) starts a hold from where the camera is then.
// After the hold (camera.cpp) the rendered camera catches up with the game's camera within about a second, without a
// step (Release).
// The hold ends when Death is grounded again and out of the air move states, at once when he is in a ground move state
// (IsGroundName: "Land", "Idle - Move", ...; also while the grounded flag still reads clear, e.g. landed on stairs and
// running up them), when he is kOffAir in a move state that is neither an air state nor the one he took off in and is
// a traversal state (grabbed a ledge, runs on a wall; IsTraversalName, or not a CharacterMoveState) or isn't falling
// (moving down faster than kSteady units/s), or after kMaxHold.
// While held the camera follows Death down only once he is kSlack below the take-off height (a jump off a ledge), and
// up to the ground he touches while still in an attack (a landing on a higher step: never held below that ground).
// Slam (an air attack that drives Death down to the ground: "Heavy - Air Slam - Start / Fall / Strike", the air
// combo's "... - Fall" finisher; move state name, IsSlamName, in an air state or going down) and launch (a ground
// attack that sends Death into the air: a combo's jump finisher "Jump - FlipKick - Start / Launch", "Jump - Launcher
// Attack", a secondary weapon's "Heavy - SP - Axe Launch" / "SP Air" specials, uppercuts; IsLaunchName, an air state
// and an air attack from its first frame, also while the grounded flag is still set): from the first such frame to the
// landing the held camera doesn't move up or down at all (the drop stays where it was), and a slam never ends the hold
// as "left the air states" while Death is still going down.
// ClampHold keeps the applied height correction within kMaxHoldDz of the game's own camera, and KeepInFrame turns the
// held view toward Death as far as needed to keep him within kFrameShare of the half view height of where the game's
// own camera frames him (a launch that throws him high above, a fall far below: he never leaves the picture).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jumpcam {
constexpr float kRise = 8.0f, kDrop = 8.0f, kSlack = 10.0f;  // game units (focus height)
constexpr float kSteady = 30.0f;  // game units / s: slower up / down counts as keeping his height (hanging, standing)
constexpr double kOffAir = 0.25, kMaxHold = 15.0;  // seconds
constexpr float kMaxHoldDz = 120.0f;    // the held camera stays within this of the game's camera height (units)
constexpr float kFrameShare = 0.6f;     // Death stays within this share of the half vertical FOV of the game's framing

enum class Phase { Ground, Tentative, Hold, Free };

struct Frame {
    bool grounded = true;   // the platform camera's grounded flag (PlatformCameraState +0x1D4)
    bool inAir = false;     // move state flag InAir
    bool airAttack = false; // move state flag AirAttack
    bool jumpName = false;  // move state named "Jump ..." and not a fall state
    bool slam = false;      // move state of a slam (IsSlamName)
    bool launch = false;    // move state of a ground-to-air attack (IsLaunchName)
    bool evade = false;     // move state of a roll / dodge on the ground (IsEvadeName)
    bool teleport = false;  // move state of a teleport attack (IsTeleportName): never a take-off
    bool traversal = false; // traversal move state (IsTraversalName) or not a CharacterMoveState
    bool groundName = false; // ground move state by name (IsGroundName)
    uintptr_t move = 0;     // the move state's desc (identity only)
    float focus = 0;        // focus height (Death + focus height offset)
    double now = 0;         // seconds
};

struct Tracker {
    Phase phase = Phase::Ground;
    float groundFocus = 0;     // focus height on the last update that was not a take-off
    bool haveGround = false;
    float focus0 = 0;          // take-off focus height of the current hold
    uintptr_t takeoffMove = 0;
    double start = 0, offAirSince = -1;
    bool slamming = false;     // a slam / launch state showed up in this hold: the drop is frozen until landing
    float slamDrop = 0;        // the drop when the slam started
    float lift = 0;            // ground touched above the take-off height while held (>= 0)
    bool leftGround = false;   // the grounded flag read clear since take-off
    float lastFocus = 0;       // focus height on the previous update
    double lastNow = -1;       // time of the previous update
    unsigned holds = 0;        // holds started (counts up; a new value = a new take-off)
    const char* why = "";      // why the last phase change happened (log)

    bool Holding() const { return phase == Phase::Tentative || phase == Phase::Hold; }

    // How far the held camera moves from its take-off height: down (< 0) only past kSlack below the take-off height,
    // during a slam / launch where it was when that started; up (> 0) to ground touched above the take-off height.
    float Drop(float focus) const {
        if (!Holding()) return 0.0f;
        float d = slamming ? slamDrop : std::min(0.0f, focus - focus0 + kSlack);
        return lift > 0.0f ? std::max(d, lift) : d;
    }

    // Returns true when the phase changed.
    bool Step(const Frame& f) {
        Phase before = phase;
        bool airState = f.inAir || f.airAttack || f.launch;
        bool airborne = !f.grounded || airState;
        bool descending = f.focus < lastFocus;
        double dt = lastNow < 0 ? 0.0 : f.now - lastNow;
        float speed = f.focus > lastFocus ? f.focus - lastFocus : lastFocus - f.focus;
        bool falling = descending && dt > 0 && speed > kSteady * dt;
        lastFocus = f.focus;
        lastNow = f.now;
        // A slam state in the air (a ground attack named "... Slam" with a grounded flag that reads clear is not one).
        bool slam = f.slam && (f.inAir || f.airAttack || descending);
        bool freeze = slam || f.launch;  // no up / down until the landing
        bool attack = f.airAttack || freeze;
        switch (phase) {
            case Phase::Ground:
                // Grounded flag alone, a roll, or a teleport attack (Teleport Slash puts Death at its target in one
                // update (seen 55-75 units higher), flagged AirAttack while grounded: held from the old height,
                // the view looked up from below him and then stepped up): no take-off.
                if (!(airState || slam) || (f.evade && !attack) || f.teleport) {
                    groundFocus = f.focus;
                    haveGround = true;
                    break;
                }
                Begin(f, haveGround ? groundFocus : f.focus, attack ? Phase::Hold : Phase::Tentative,
                      f.launch ? "launch attack from the ground"
                               : attack ? "air attack from the ground" : "left the ground");
                Slam(f.focus, freeze);
                break;
            case Phase::Tentative:
            case Phase::Hold:
                if (!airborne) {  // grounded, and out of the air move states (a landing attack keeps it held)
                    Land(f, "landed");
                    break;
                }
                if (!airState && !slam && f.groundName) {  // a ground move state: landed (stairs: flag still clear)
                    Land(f, "landed (ground move state)");
                    break;
                }
                if (f.now - start >= kMaxHold) {
                    End("held too long");
                    break;
                }
                if (!f.grounded) leftGround = true;
                // Touching ground again in an attack (not the launch's first frames, still on the take-off ground).
                if (f.grounded && leftGround) lift = std::max(lift, f.focus - focus0);
                Slam(f.focus, freeze);
                if (slam && descending) {  // a slam on its way down: never "left the air states"
                    offAirSince = -1;
                } else if (!airState && f.move != takeoffMove && (f.traversal || !falling)) {
                    if (offAirSince < 0) offAirSince = f.now;
                    if (f.now - offAirSince >= kOffAir) {
                        End("left the air states (ledge, wall)");
                        break;
                    }
                } else {
                    offAirSince = -1;
                }
                if (phase == Phase::Tentative) {
                    if (attack || f.focus >= focus0 + kRise) {
                        phase = Phase::Hold;
                        why = slam ? "slam"
                                   : f.launch ? "launch attack"
                                              : f.airAttack ? "air attack" : "rising: a jump or a launch";
                    } else if (f.focus <= focus0 - kDrop) {
                        End("dropping: a fall");
                    }
                }
                break;
            case Phase::Free:
                if (!airborne) {
                    Land(f, "landed");
                } else if (attack || (f.jumpName && f.inAir)) {
                    Begin(f, f.focus, Phase::Hold, attack ? "air attack in a fall" : "jump in a fall");
                    Slam(f.focus, freeze);
                }
                break;
        }
        return phase != before;
    }

private:
    void Begin(const Frame& f, float focus, Phase p, const char* reason) {
        phase = p;
        focus0 = focus;
        takeoffMove = f.move;
        start = f.now;
        offAirSince = -1;
        slamming = false;
        slamDrop = 0;
        lift = 0;
        leftGround = !f.grounded;
        ++holds;
        why = reason;
    }
    // The first slam / launch frame of a hold freezes the drop.
    void Slam(float focus, bool freeze) {
        if (!freeze || slamming || !Holding()) return;
        slamDrop = Drop(focus);
        slamming = true;
    }
    void End(const char* reason) {
        phase = Phase::Free;
        why = reason;
    }
    void Land(const Frame& f, const char* reason) {
        phase = Phase::Ground;
        slamming = false;
        groundFocus = f.focus;
        haveGround = true;
        why = reason;
    }
};

// The height correction the hold applies to the game's camera, limited so the held camera never ends far below /
// above the game's own camera.
inline float ClampHold(float dz) { return std::clamp(dz, -kMaxHoldDz, kMaxHoldDz); }

// Where Death sits in a view, in degrees above (+) / below the view's center line: his elevation seen from the camera
// minus the view's pitch (both + = up).
// KeepInFrame: `dp` is the pitch correction of the held view (held pitch = gamePitch + dp). `elevGame` is Death's
// elevation seen from the game's camera, `elevHeld` from the held camera (its height corrected). Changes dp as little
// as needed so Death's place in the held view is within kFrameShare * fovDeg / 2 of his place in the game's view.
// Returns how far (degrees) dp was turned toward him (0 = he was in frame).
inline float KeepInFrame(float gamePitch, float elevGame, float elevHeld, float fovDeg, float& dp) {
    float limit = kFrameShare * 0.5f * std::clamp(fovDeg, 10.0f, 120.0f);
    float d = (elevHeld - (gamePitch + dp)) - (elevGame - gamePitch);
    float turn = d > limit ? d - limit : d < -limit ? d + limit : 0.0f;
    dp += turn;
    return turn;
}

// Smooth 1 -> 0 over [0, 1] (the release ease's weight).
inline float EaseOutWeight(float t);

// The release after landing: the rendered camera catches up with the game's camera within about a second, smoothly.
// The correction (rendered minus game: height, pitch) left at landing decays like a critically damped spring (kOmega:
// 20 degrees come down to under 1 in ~0.85 s, starting and ending at rest, never overshooting). While it runs, a move
// of the game's camera toward the rendered one (its own settle after a landing, up to 7 degrees in one frame) is taken
// out of the correction instead of shown, so the view never swings back and forth; a move away from it (the player
// turns the view, Death walks down a slope or off a ledge) passes as it comes. The rendered pitch never turns faster
// than kMaxRate while releasing (a game snap away from the view is spread over a few frames). Over once the
// correction is below kDoneZ / kDoneP and at rest (what's left is dropped; too small to see).
struct Release {
    static constexpr float kOmega = 5.5f;                 // 1 / s
    static constexpr float kMaxRate = 45.0f;              // degrees / s of rendered pitch while releasing
    static constexpr float kDoneZ = 0.05f, kDoneP = 0.02f;  // units, degrees
    static constexpr double kMaxDt = 0.1;                 // s: a longer frame counts as this long

    bool active = false;
    float dz = 0, dp = 0;          // the correction to apply now
    float vz = 0, vp = 0;          // its rate of change (per s)
    float dzLand = 0, dpLand = 0;  // ... at landing
    double start = 0, last = -1;
    float gameZ = 0, gameP = 0;  // the game's camera on the last step

    // `renderedZ / P`: the camera as rendered on the last held frame; `gZ / gP`: the game's camera now.
    void Begin(double now, float renderedZ, float renderedP, float gZ, float gP) {
        active = true;
        dz = dzLand = renderedZ - gZ;
        dp = dpLand = renderedP - gP;
        vz = vp = 0;
        start = last = now;
        gameZ = gZ;
        gameP = gP;
    }

    // One rendered frame with the game's camera at gZ / gP; sets dz / dp. False once the release is over (dz = dp = 0).
    bool Step(double now, float gZ, float gP) {
        if (!active) return false;
        double dtd = std::clamp(now - last, 0.0, kMaxDt);
        last = now;
        float dt = static_cast<float>(dtd);
        float renderedP = gameP + dp;  // the pitch rendered on the last step
        Absorb(dz, vz, gZ - gameZ);
        Absorb(dp, vp, gP - gameP);
        gameZ = gZ;
        gameP = gP;
        Decay(dz, vz, dt);
        Decay(dp, vp, dt);
        float step = gP + dp - renderedP, lim = kMaxRate * dt;
        if (std::fabs(step) > lim) dp = renderedP + (step > 0 ? lim : -lim) - gP;
        if (std::fabs(dz) < kDoneZ && std::fabs(dp) < kDoneP && std::fabs(vz) < 1.0f && std::fabs(vp) < 0.5f) {
            active = false;
            dz = dp = 0;
        }
        return active;
    }

    // The game's camera moved by `g`: the part that brings it toward the rendered camera is taken out of `c` (the
    // rendered camera stays), never past zero.
    static void Absorb(float& c, float& v, float g) {
        if (g * c <= 0.0f) return;
        float n = std::fabs(g) < std::fabs(c) ? c - g : 0.0f;
        v = c != 0.0f ? v * (n / c) : 0.0f;
        c = n;
    }
    // Critically damped spring toward 0 over dt (exact step: stable at any frame time).
    static void Decay(float& c, float& v, float dt) {
        float e = std::exp(-kOmega * dt), b = v + kOmega * c;
        c = (c + b * dt) * e;
        v = (v - kOmega * b * dt) * e;
    }
};

inline float EaseOutWeight(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// Whether `s` contains `w` (ASCII letters, case-insensitive).
inline bool NameHas(const char* s, const char* w) {
    for (const char* p = s; *p; ++p) {
        const char* a = p;
        const char* b = w;
        while (*a && *b && ((*a | 0x20) == (*b | 0x20))) ++a, ++b;
        if (!*b) return true;
    }
    return false;
}

// Whether a move state's name text (the desc's Name fields, any order) is a jump: contains "Jump" but no "Fall".
inline bool IsJumpName(const char* s) { return s && NameHas(s, "jump") && !NameHas(s, "fall"); }

// Whether a move state is part of a slam (an air attack that drives Death down to the ground): its name contains
// "Slam" ("Heavy - Air Slam - Start / Fall / Strike", "Ghost Hook Air Slam"), or it is an air combo's fall
// ("Melee - Air Combo 4 - Fall").
inline bool IsSlamName(const char* s) {
    return s && (NameHas(s, "slam") || (NameHas(s, "air combo") && NameHas(s, "fall")));
}

// Whether a move state is a traversal one (ledge, wall, climbing, rope, beam, swimming, ghost hook): leaving the air
// states into one of these ends a hold after kOffAir, whether Death still moves or not.
inline bool IsTraversalName(const char* s) {
    if (!s) return false;
    for (const char* w : {"traversal", "ledge", "wall", "climb", "rope", "beam", "swim", "ghosthook", "ghost hook", "zip"})
        if (NameHas(s, w)) return true;
    return false;
}

// Whether a move state is a ground attack that sends Death into the air (or one of its air parts): a combo's jump
// finisher ("Jump - FlipKick - Start / Launch", "Jump - Flip Kick End", "Jump - Launcher Attack"), launchers and
// uppercuts ("Heavy - SP - Axe - Strike JF - Launch", "Melee - Godfist - Launch", "Scythe Staff - Uppercut2Launch",
// "Melee - Rising Upper", "Melee - Godfist - Upper A"), a secondary weapon's air specials ("Heavy - SP Air - Hammer -
// Intro Base", "Melee - SP Air - Claw - Dash"). Traversal states (ghost hook zip "Air Launch", wall run jumps) are not.
inline bool IsLaunchName(const char* s) {
    if (!s || IsTraversalName(s)) return false;
    for (const char* w : {"flipkick", "flip kick", "launch", "upper", "sp air"})
        if (NameHas(s, w)) return true;
    return false;
}

// Whether a move state is one on the ground after a landing: "Land", "Gun1H - Land", "Idle - Move", "Gun1H - Idle",
// running / walking. Checked only outside the air states (an "SP Air - ... - Land" launch part stays an air state).
inline bool IsGroundName(const char* s) {
    if (!s) return false;
    for (const char* w : {"land", "idle", "run", "walk", "sprint"})
        if (NameHas(s, w)) return true;
    return false;
}

// Whether a move state is a teleport attack ("Wrath - Teleport Slash - Dash Strike1 / 2 / 3"): Death is put at the
// target, on the ground, at its height; the game's camera follows that like a step, not like a jump.
inline bool IsTeleportName(const char* s) { return s && NameHas(s, "teleport"); }

// Whether a move state is a roll / dodge on the ground ("Evade - Dash", "Dark - Dash Forward", "Gun2H - Dash Left"):
// never a take-off. Air dodges ("Evade - Switch - Air") are not.
inline bool IsEvadeName(const char* s) {
    if (!s || NameHas(s, "air")) return false;
    for (const char* w : {"evade", "roll", "dodge", "dash"})
        if (NameHas(s, w)) return true;
    return false;
}
}  // namespace jumpcam
