#pragma once
// Dust frozen in the air (src/fixes/dust.cpp): the pure decision, unit tested (tests/test_dust.cpp).
//
// After Dust takes off from Death his wander behavior looks for a waypoint of its filter near Death
// (CrowManager.getObjectsInSphere round Death's position). Where there is none (Z1_OS_06 near 16238,275,12737), his
// Behavior.Target stays null: his state goes on to TravelToTarget but he holds the take-off pose in mid-air, and stays
// there as long as Death stays out of range of such a waypoint (measured 1.0 s, 1.4 s and over 10 s with Death
// stopped, 2026-12-10). The fix sends him back to Death (his own forceIdleOnPlayer) once he has been in that state for
// `kHoldSeconds` without interruption; once per freeze (the state must clear before the next send) and not again
// within `kCooldownSeconds`.
#include <string_view>

namespace dustlogic {
inline constexpr double kHoldSeconds = 1.0;
inline constexpr double kCooldownSeconds = 3.0;

// Dust waits for a target: on his way to one (TravelToTargetIntro / TravelToTarget) with none set.
inline bool Waiting(std::string_view state, bool behaviorHasTarget, bool targetNull) {
    return (state == "TravelToTarget" || state == "TravelToTargetIntro") && behaviorHasTarget && targetNull;
}

struct Watch {
    double since = -1;      // when the wait began (-1: not waiting)
    bool sent = false;      // sent back during this wait
    double lastSend = -1e9;
};

// One check at time `now` (seconds). True: send him back now.
inline bool Update(Watch& w, bool waiting, double now) {
    if (!waiting) {
        w.since = -1;
        w.sent = false;
        return false;
    }
    if (w.since < 0) w.since = now;
    if (w.sent || now - w.since < kHoldSeconds || now - w.lastSend < kCooldownSeconds) return false;
    w.sent = true;
    w.lastSend = now;
    return true;
}
}  // namespace dustlogic
