#pragma once
// Skip in-game scenes (src/fixes/cutsceneskip.cpp): which scenes may be skipped and how a skip fast-forwards them.
// Pure, unit tested (tests/test_cutsceneskip.cpp) without a game.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

#include "cutscenetimed.h"
#include "ridelist.h"

namespace cutscenelogic {

// What the skip reads from a playing sequence (CinematicInstance and its DSCinematicDirector desc).
struct Scene {
    bool director = false;   // the sequence has a director group (every scripted scene has one)
    bool main = false;       // MainCinematic: the scene takes the camera (the others animate props in the background)
    bool skippable = false;  // the game's own Skippable flag: those keep the game's own skip
    float length = 0;        // director Length, seconds
    float time = 0;          // current scene time, seconds
};

// Scenes the game gives no skip for: main scenes without the Skippable flag. Pre-rendered videos and the big story
// cutscenes are flagged Skippable in worlds.bin and keep the game's own skip unchanged.
inline bool Eligible(const Scene& s) { return s.director && s.main && !s.skippable; }

// The skip key works once the scene has run this long, so a key still held or pressed from gameplay (a jump into the
// trigger) doesn't skip the scene by accident. The game's own prompt waits 2 s.
constexpr float kMinKeyTime = 1.0f;
inline bool KeyAllowed(const Scene& s) { return Eligible(s) && s.time >= kMinKeyTime; }

// Scenes whose level script runs timed steps alongside them (cutscenetimed.h): they may only be skipped once the last
// of those steps has run, or the script gets "finished" first and its follow-up acts on things that don't exist yet
// (Z2_MD3_Rm04_Combat_Cine). A skip asked for earlier waits until then. 0 = no such steps known.
constexpr float kTimedMargin = 0.3f;
inline bool SameName(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
inline float SkipFrom(std::string_view scene) {
    for (auto& e : cutscenetimed::kScenes)
        if (SameName(e.name, scene)) return e.lastStep + kTimedMargin;
    return 0.0f;
}
// Not worth offering a skip when it could only come in the last second.
inline bool SkipPossible(float skipFrom, float length) { return skipFrom <= 0 || skipFrom < length - 1.0f; }

// Scenes whose finish cancels a walk their start began (cutscenetimed::kWalks). A skip first moves the character to
// the walk's end and waits up to kArrivalWait for the game's own arrival before finishing the scene; if the walk still
// hasn't arrived when the finish comes (skip or not), its arrival output is fired then, before the finish runs.
constexpr double kArrivalWait = 2.0;
inline const cutscenetimed::Walk* FindWalk(std::string_view scene) {
    for (auto& w : cutscenetimed::kWalks)
        if (SameName(w.scene, scene)) return &w;
    return nullptr;
}
// The module a scene's start link leads to is the walk module when its links are the ones worlds.bin gives it.
inline bool WalkLinksMatch(const cutscenetimed::Walk& w, const cutscenetimed::WalkLink* links, int n) {
    if (n != w.links) return false;
    for (int i = 0; i < n; ++i)
        if (links[i].output != w.link[i].output || links[i].input != w.link[i].input) return false;
    return true;
}
// While a skip waits for the arrival: true = keep the scene playing this frame.
inline bool WaitForArrival(bool walking, bool arrived, double waited) {
    return walking && !arrived && waited < kArrivalWait;
}

// The fast-forward: the instance's own update is called again and again with this time step until the director says
// the scene is over (its time passed Length). Every trigger fires in order on the way, curves end on their last key.
// About 100 steps whatever the length, between 1/30 s and 0.5 s each.
struct FastForward {
    float step = 0;
    int maxSteps = 0;  // safety cap (a scene that jumps back in time, e.g. a JumpTrack loop, would never end)
};
inline FastForward PlanFastForward(float length, float time) {
    float remaining = std::isfinite(length) && std::isfinite(time) ? std::max(0.0f, length - time) : 0.0f;
    FastForward f;
    f.step = std::clamp(remaining / 100.0f, 1.0f / 30.0f, 0.5f);
    f.maxSteps = std::min(4000, static_cast<int>(remaining / f.step) + 16);
    return f;
}

// Trigger tracks muted during the fast-forward: they only make noise or shake (all their triggers would fire within
// one frame); everything else (VisScript events, camera states, input / attacks switches, fades, slow time,
// animations, movement) runs so the scene ends in the state its script expects.
inline constexpr const char* kMutedTracks[] = {"SoundTrack", "VOTrack", "RumbleTrack", "CameraShakeTrack"};

// Rides (ridelist.h): a Bird flying the player along a path (the griffon in Z3_AO_03). Known by its path's length; the
// skip moves the flight to the ride's skipTo distance, before every trigger the rest of the path flies through.
inline const ridelist::Ride* FindRide(float length) {
    for (auto& r : ridelist::kRides)
        if (std::fabs(r.length - length) < 1.0f) return &r;
    return nullptr;
}
// Offered once the flight is under way with the player on board and while the jump still saves a real stretch.
constexpr float kRideMinDist = 2000.0f;  // tools/rides.py START
constexpr float kRideMinSaved = 1000.0f;
inline bool RideSkippable(const ridelist::Ride& r, float dist, bool rider) {
    return rider && std::isfinite(dist) && dist >= kRideMinDist && dist < r.skipTo - kRideMinSaved;
}

}  // namespace cutscenelogic
