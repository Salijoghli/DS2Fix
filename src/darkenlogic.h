#pragma once
// Screen darkening detector (diag/darken.cpp): the scene's average brightness is measured every frame (a tiny copy of
// the back buffer, read back a frame or more later); a sudden step (darker than kDropRatio or brighter than kRiseRatio
// of the level one or two frames before) while the camera barely moved, that then holds for kHoldSamples samples, is
// logged once with the place, the camera and the ambient volumes round it (the Weeping Crag darkening, 2026-12-11).
// Flashes (lightning, hits, Reaper form) last only a few frames and don't hold; camera cuts move the camera too far.
// Pure logic; unit tested in tests/test_darken.cpp.
#include <cmath>
#include <cstdint>

namespace darkenlogic {
constexpr double kDropRatio = 0.6, kRiseRatio = 1.6;  // the step, against the frame one or two before
constexpr double kHoldDrop = 0.75, kHoldRise = 1.33;  // still beyond these (against the level before the step) ...
constexpr int kHoldSamples = 8;                       // ... for this many samples, the step's own included
constexpr int kMaxGapFrames = 2;                      // "within one or two frames"
constexpr double kMinLuma = 6.0;                      // 0..255: both levels above it (black screens, fades)
constexpr float kMaxMovePerFrame = 60.0f;             // game units per frame (Despair at a gallop: ~15-25 at 60 fps)
constexpr float kMaxTurnPerFrame = 4.0f;              // degrees per frame, yaw and pitch
constexpr int kSettleSamples = 120;                   // eligible samples in a row first (~2 s: a load's arrival
                                                      // settles; 103 -> 42 right after a travel, 2026-12-11)
constexpr double kMinGapSec = 10.0;                   // at most one event per this many seconds
constexpr int kMaxEvents = 30;                        // logged per run

struct Sample {
    uint64_t frame = 0;     // Present count when the copy was made
    double luma = 0;        // 0..255, Rec. 709 weights
    bool eligible = false;  // gameplay: no menu, loading screen, cutscene, photo mode, F2 menu; camera known
    float cam[3] = {};
    float yaw = 0, pitch = 0;  // degrees
};

inline float WrapDeg(float d) {
    d = std::fmod(d + 180.0f, 360.0f);
    if (d < 0) d += 360.0f;
    return d - 180.0f;
}
inline float Moved(const Sample& a, const Sample& b) {
    float dx = a.cam[0] - b.cam[0], dy = a.cam[1] - b.cam[1], dz = a.cam[2] - b.cam[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
inline float Turned(const Sample& a, const Sample& b) {
    return std::fmax(std::fabs(WrapDeg(a.yaw - b.yaw)), std::fabs(a.pitch - b.pitch));
}
// The camera between two samples `frames` frames apart moved and turned little (no cut, no fast spin).
inline bool CameraStill(const Sample& a, const Sample& b) {
    double frames = a.frame > b.frame ? static_cast<double>(a.frame - b.frame) : 1.0;
    return Moved(a, b) <= kMaxMovePerFrame * frames && Turned(a, b) <= kMaxTurnPerFrame * frames;
}
// 0 no step, -1 darker, +1 brighter.
inline int Step(double before, double after) {
    if (before < kMinLuma && after < kMinLuma) return 0;
    if (before < kMinLuma || after < kMinLuma) return 0;  // to / from black: a fade, not this
    double r = after / before;
    return r < kDropRatio ? -1 : r > kRiseRatio ? 1 : 0;
}
inline bool Holds(int dir, double before, double now) {
    if (before <= 0) return false;
    double r = now / before;
    return dir < 0 ? r < kHoldDrop : r > kHoldRise;
}

struct Event {
    Sample before, after;  // the last sample before the step and the first after it
    int dir = 0;           // -1 darker, +1 brighter
    int heldSamples = 0;
};

struct Detector {
    Sample hist[2];      // the last eligible samples, newest first
    int histN = 0;
    int run = 0;         // eligible samples in a row
    bool pending = false;
    Event cand;
    Sample last;         // the last sample of the pending step (camera cut check while it holds)
    double lastEventAt = -1e9;
    int events = 0, suppressed = 0;

    void Reset() { histN = 0, run = 0, pending = false; }
    void Push(const Sample& s) {
        hist[1] = hist[0];
        hist[0] = s;
        if (histN < 2) ++histN;
    }

    // One sample, in frame order. True when a step was confirmed and is to be logged (`out`).
    bool Add(const Sample& s, double nowSec, Event& out) {
        if (!s.eligible) {
            Reset();
            return false;
        }
        ++run;
        if (pending) {
            bool cut = !CameraStill(s, last);
            if (!cut && Holds(cand.dir, cand.before.luma, s.luma)) {
                last = s;
                if (++cand.heldSamples >= kHoldSamples) {
                    pending = false;
                    Push(s);
                    if (nowSec - lastEventAt < kMinGapSec || events >= kMaxEvents) {
                        ++suppressed;
                        return false;
                    }
                    lastEventAt = nowSec;
                    ++events;
                    out = cand;
                    return true;
                }
                Push(s);
                return false;
            }
            pending = false;  // a flash, or the camera cut: start over from here
            histN = 0;
            Push(s);
            return false;
        }
        if (run < kSettleSamples) {
            Push(s);
            return false;
        }
        // The step: against the sample a frame back, else the one two frames back (a step spread over two frames).
        for (int i = 0; i < histN; ++i) {
            const Sample& h = hist[i];
            if (s.frame <= h.frame || s.frame - h.frame > static_cast<uint64_t>(kMaxGapFrames)) continue;
            int dir = Step(h.luma, s.luma);
            if (!dir || !CameraStill(s, h)) continue;
            pending = true;
            cand = Event{h, s, dir, 1};
            last = s;
            break;
        }
        Push(s);
        return false;
    }
};
}  // namespace darkenlogic
