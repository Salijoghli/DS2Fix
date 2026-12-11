#pragma once
// Dust frozen in the air (src/fixes/dust.cpp): the pure decision, unit tested (tests/test_dust.cpp).
//
// After Dust takes off from Death his wander behavior looks for a waypoint of its filter near Death
// (CrowManager.getObjectsInSphere round Death's position). Where there is none (Z1_OS_06 near 16238,275,12737; the
// meadow east of 12956,-4499), his Behavior.Target is or becomes null: his state goes on to TravelToTarget but he holds
// the take-off pose in mid-air as long as Death stays out of range of such a waypoint.
// The fix keeps him on Death there. While he is on Death under an idle behavior and his wander behavior finds no
// waypoint in range (and while he flies in to land on Death), his DefaultBehavior member is pointed at that idle
// behavior: the idle
// behavior's checkPlayerMove (Death moves) hands him to "the default behavior" = the one he is in, so he never takes
// off. It is pointed back at the wander behavior as soon as a waypoint is in range (he then takes off as usual) or he
// is no longer on Death. Fallbacks: a take-off for the wander behavior with nothing in range is undone at once
// (forceIdleOnPlayer), and in the air with no target for `kHoldSeconds` he is sent back to Death once (not again
// within `kCooldownSeconds`).
#include <string_view>

namespace dustlogic {
inline constexpr double kHoldSeconds = 1.0;
inline constexpr double kCooldownSeconds = 3.0;

// Dust waits for a target: on his way to one (TravelToTargetIntro / TravelToTarget) with none set.
inline bool Waiting(std::string_view state, bool behaviorHasTarget, bool targetNull) {
    return (state == "TravelToTarget" || state == "TravelToTargetIntro") && behaviorHasTarget && targetNull;
}

// Dust sits on Death, lands on him, or is taking off from him (still on him).
inline bool OnDeath(std::string_view state) {
    return state == "PerchOnOwnerIdle" || state == "PerchOnOwnerFlip" || state == "ForceLandOnOwner" ||
           state == "OwnerTakeOff";
}

// Within this distance of Death he sits on him or is about to (perched: 50-56 units on foot, ~100 on Despair).
inline constexpr double kOnDeathDistance = 250.0;

// Hold him on Death (DefaultBehavior = his idle behavior)? onDeath: OnDeath(); idleBehavior: his behavior is one of
// the idle-on-Death ones (no Target member); nearDeath: within kOnDeathDistance of Death; noneInRange: his wander
// behavior finds no waypoint (it searches round Dust, so it only speaks for Death once he is near); holding: held now.
// While he flies in to land (not near yet) he is held anyway: the idle behavior can hand him off the moment he lands,
// before a check could see him there (2026-12-11: two take-offs within 0.35 s of landing while Death ran). Once near,
// held only while nothing is in range: with a waypoint in range he is let go and the game's take-off follows.
inline bool Hold(bool onDeath, bool idleBehavior, bool nearDeath, bool noneInRange, bool holding) {
    if (!onDeath || !(holding || idleBehavior)) return false;
    return !nearDeath || noneInRange;
}

// The fallback: he takes off for his wander behavior with no waypoint in range.
inline bool TakingOff(std::string_view state, bool wanderBehavior) {
    return state == "OwnerTakeOff" && wanderBehavior;
}

enum class Act {
    None,
    Keep,      // a take-off with no waypoint in range: back on Death at once
    SendBack,  // frozen in the air: back to Death
};

struct Watch {
    double since = -1;      // when the wait in the air began (-1: not waiting)
    bool sent = false;      // sent back during this wait
    double lastSend = -1e9;
};

// One check at time `now` (seconds). waiting: Waiting(); takingOff: TakingOff(); noneInRange: his wander behavior
// finds no waypoint in range.
inline Act Update(Watch& w, bool waiting, bool takingOff, bool noneInRange, double now) {
    if (takingOff) {
        w.since = -1;
        w.sent = false;
        return noneInRange ? Act::Keep : Act::None;
    }
    if (!waiting) {
        w.since = -1;
        w.sent = false;
        return Act::None;
    }
    if (w.since < 0) w.since = now;
    if (w.sent || now - w.since < kHoldSeconds || now - w.lastSend < kCooldownSeconds) return Act::None;
    w.sent = true;
    w.lastSend = now;
    return Act::SendBack;
}

// getValidTargets()'s result as text: "()" (or nothing) is an empty list.
inline bool EmptyList(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '(')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == ')')) text.remove_suffix(1);
    return text.empty();
}
}  // namespace dustlogic
