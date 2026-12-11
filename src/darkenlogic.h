#pragma once
// Screen darkening detector (diag/darken.cpp): the scene's brightness is measured every frame (a 32x18 copy of the back
// buffer, read back a frame or more later: its average and its 576 tiles) and three kinds of change are logged once
// with the place, the camera and the ambient volumes round it (the Weeping Crag darkening, 2026-12-11):
// - a step with the camera barely moving: darker than kDropRatio or brighter than kRiseRatio of the level one or two
//   frames before, held for kHoldSamples samples;
// - the same step while the camera turns (up to kMaxTurnTurning degrees a frame): only when most tiles changed the
//   same way at the shift of the old picture that matches the new one best (a turn slides the picture sideways, a lighting switch
//   changes it everywhere at once; Vulgrim, game MCP launch 40, went dark during a pad sweep and only the way back
//   out was logged);
// - a dark state: the picture stays under kStuckRatio of the area's running level for kStuckSamples samples while the
//   camera stays within kStuckRadius of where it went dark (a drop the step checks missed, e.g. in a fast turn);
// - a step in the shaded half only: the mean of the darker half of the tiles steps (kShadeDrop / kShadeRise) while the
//   whole picture doesn't, the camera barely moving, and most of those tiles changed the same way (the Vulgrim switch
//   of 2026-12-12: the user's report saw the shaded parts flip between a darker and a brighter look while the sunlit
//   rock and the sky stayed, under the whole-picture 0.6x / 80 %-of-tiles rule).
// Flashes (lightning, hits, Reaper form) last only a few frames and don't hold; camera cuts move the camera too far;
// walking into a cave leaves the radius; the first seconds after a load settle first.
// Pure logic; unit tested in tests/test_darken.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace darkenlogic {
constexpr double kDropRatio = 0.6, kRiseRatio = 1.6;  // the step, against the frame one or two before
constexpr double kHoldDrop = 0.75, kHoldRise = 1.33;  // still beyond these (against the level before the step) ...
constexpr int kHoldSamples = 8;                       // ... for this many samples, the step's own included
constexpr int kMaxGapFrames = 2;                      // "within one or two frames"
constexpr double kMinLuma = 6.0;                      // 0..255: both levels above it (black screens, fades)
constexpr float kMaxMovePerFrame = 60.0f;             // game units per frame (Despair at a gallop: ~15-25 at 60 fps)
constexpr float kMaxTurnPerFrame = 4.0f;              // degrees per frame, yaw and pitch: "still"
constexpr int kSettleSamples = 120;                   // eligible samples in a row first (~2 s: a load's arrival
                                                      // settles; 103 -> 42 right after a travel, 2026-12-11)
constexpr double kMinGapSec = 10.0;                   // at most one event per this many seconds
constexpr int kMaxEvents = 30;                        // logged per run

// The tiles (a step while turning).
constexpr int kTilesW = 32, kTilesH = 18, kTiles = kTilesW * kTilesH;
constexpr float kMaxTurnTurning = 15.0f;  // degrees per frame: faster turns are not checked (and cut a held step)
constexpr double kTileStep = 0.75;        // a tile "went darker": under this x its old level (brighter: over 1/x)
constexpr double kTileShare = 0.8;        // that share of the compared tiles, at the best-matching shift
constexpr double kMinTileLuma = 4.0;      // tiles darker than this before are not compared (noise)
constexpr int kMinTilesCompared = 120;    // of 576: a shift leaving fewer is not tried
constexpr double kTilesPerDeg = 0.6;      // the shift searched: up to this many tiles per degree turned (+1) ...
constexpr int kMaxShiftX = 12, kMaxShiftY = 9;  // ... at most

// The dark state.
constexpr double kStuckRatio = 0.4;     // under this x the running level ...
constexpr double kStuckLeave = 0.55;    // ... until it comes back over this x (then it is over)
constexpr int kStuckSamples = 180;      // for this many samples (~3 s)
constexpr float kStuckRadius = 400.0f;  // with the camera within this of where it went dark (walking leaves it)
constexpr double kLevelSamples = 480;   // the running level: a moving average over ~8 s of gameplay

// The shaded half: the darker half of the tiles (at or under the median), its mean.
constexpr double kShadeDrop = 0.7, kShadeRise = 1.0 / 0.7;    // the step, against the frame one or two before
constexpr double kShadeHoldDrop = 0.8, kShadeHoldRise = 1.25;  // held beyond these for kHoldSamples samples
constexpr double kMinShade = 3.0;         // 0..255: both levels above it
constexpr double kShadeTileStep = 0.8;    // a shaded tile "changed": under this x its old level (brighter: over 1/x)
constexpr double kShadeTileShare = 0.6;   // that share of the old picture's shaded tiles, at the best-matching shift
constexpr int kMinShadeTiles = 100;       // of the 288 shaded tiles compared

struct Sample {
    uint64_t frame = 0;     // Present count when the copy was made
    double luma = 0;        // 0..255, Rec. 709 weights
    bool eligible = false;  // gameplay: no menu, loading screen, cutscene, photo mode, F2 menu; camera known
    float cam[3] = {};
    float yaw = 0, pitch = 0;  // degrees
    bool hasTiles = false;
    float tiles[kTiles] = {};  // row by row, 0..255
    double shade = 0;          // mean of the darker half of the tiles (SetShade)
    float shadeCut = 0;        // the median tile: tiles at or under it are the shaded half
};

// Fills s.shade / s.shadeCut from the tiles.
inline void SetShade(Sample& s) {
    if (!s.hasTiles) return;
    float t[kTiles];
    std::copy(s.tiles, s.tiles + kTiles, t);
    std::nth_element(t, t + kTiles / 2 - 1, t + kTiles);
    s.shadeCut = t[kTiles / 2 - 1];
    double sum = 0;
    for (int i = 0; i < kTiles / 2; ++i) sum += t[i];
    s.shade = sum / (kTiles / 2);
}

inline float WrapDeg(float d) {
    d = std::fmod(d + 180.0f, 360.0f);
    if (d < 0) d += 360.0f;
    return d - 180.0f;
}
inline float Moved(const Sample& a, const Sample& b) {
    float dx = a.cam[0] - b.cam[0], dy = a.cam[1] - b.cam[1], dz = a.cam[2] - b.cam[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
inline float TurnedYaw(const Sample& a, const Sample& b) { return std::fabs(WrapDeg(a.yaw - b.yaw)); }
inline float TurnedPitch(const Sample& a, const Sample& b) { return std::fabs(a.pitch - b.pitch); }
inline float Turned(const Sample& a, const Sample& b) { return std::fmax(TurnedYaw(a, b), TurnedPitch(a, b)); }
inline double Frames(const Sample& a, const Sample& b) {
    return a.frame > b.frame ? static_cast<double>(a.frame - b.frame) : 1.0;
}
// The camera between two samples moved and turned little (no cut, no fast spin).
inline bool CameraStill(const Sample& a, const Sample& b) {
    double frames = Frames(a, b);
    return Moved(a, b) <= kMaxMovePerFrame * frames && Turned(a, b) <= kMaxTurnPerFrame * frames;
}
// No cut and no fast spin: the two pictures can still be compared tile by tile.
inline bool CameraTurning(const Sample& a, const Sample& b) {
    double frames = Frames(a, b);
    return Moved(a, b) <= kMaxMovePerFrame * frames && Turned(a, b) <= kMaxTurnTurning * frames;
}
// 0 no step, -1 darker, +1 brighter.
inline int Step(double before, double after) {
    if (before < kMinLuma || after < kMinLuma) return 0;  // to / from black: a fade, not this
    double r = after / before;
    return r < kDropRatio ? -1 : r > kRiseRatio ? 1 : 0;
}
inline bool Holds(int dir, double before, double now) {
    if (before <= 0) return false;
    double r = now / before;
    return dir < 0 ? r < kHoldDrop : r > kHoldRise;
}
inline int ShadeStep(double before, double after) {
    if (before < kMinShade || after < kMinShade) return 0;
    double r = after / before;
    return r < kShadeDrop ? -1 : r > kShadeRise ? 1 : 0;
}
inline bool ShadeHolds(int dir, double before, double now) {
    if (before <= 0) return false;
    double r = now / before;
    return dir < 0 ? r < kShadeHoldDrop : r > kShadeHoldRise;
}

// How much of the picture changed the `dir` way from `a` to `b`: `a`'s picture is shifted (searched up to the turn's
// size) to where it matches `b` best whatever the overall brightness (the least spread of the tiles' log ratios), and
// the share of compared tiles that went darker / brighter (kTileStep) there is returned. A turn alone: the matching
// shift shows no change; a lighting switch: nearly every tile changed at that shift too.
struct TileCheck {
    double share = 0;  // 0..1
    int compared = 0;  // tiles compared at that shift
    int dx = 0, dy = 0;
    bool ok = false;   // both had tiles and at least one shift compared enough of them
};
// shaded = only a's shaded half (tiles at or under a.shadeCut) is compared, with kShadeTileStep / kMinShadeTiles.
inline TileCheck CompareTiles(const Sample& a, const Sample& b, int dir, bool shaded = false) {
    TileCheck best;
    if (!a.hasTiles || !b.hasTiles || !dir) return best;
    const double step = shaded ? kShadeTileStep : kTileStep;
    const int minCompared = shaded ? kMinShadeTiles : kMinTilesCompared;
    int mx = std::min(kMaxShiftX, static_cast<int>(std::ceil(TurnedYaw(a, b) * kTilesPerDeg)) + 1);
    int my = std::min(kMaxShiftY, static_cast<int>(std::ceil(TurnedPitch(a, b) * kTilesPerDeg)) + 1);
    float la[kTiles], lb[kTiles];
    for (int i = 0; i < kTiles; ++i) {
        bool use = a.tiles[i] >= kMinTileLuma && (!shaded || a.tiles[i] <= a.shadeCut);
        la[i] = use ? std::log(a.tiles[i]) : -1e9f;  // not compared
        lb[i] = std::log(std::max(b.tiles[i], 0.5f));
    }
    const double limit = std::log(dir < 0 ? step : 1.0 / step);
    double bestSpread = 1e300;
    for (int dy = -my; dy <= my; ++dy)
        for (int dx = -mx; dx <= mx; ++dx) {
            int n = 0, hit = 0;
            double sum = 0, sum2 = 0;
            for (int y = std::max(0, dy); y < std::min(kTilesH, kTilesH + dy); ++y)
                for (int x = std::max(0, dx); x < std::min(kTilesW, kTilesW + dx); ++x) {
                    float ta = la[(y - dy) * kTilesW + (x - dx)];
                    if (ta < -1e8f) continue;
                    double r = lb[y * kTilesW + x] - ta;
                    ++n, sum += r, sum2 += r * r;
                    if (dir < 0 ? r < limit : r > limit) ++hit;
                }
            if (n < minCompared) continue;
            double mean = sum / n, spread = sum2 / n - mean * mean;
            if (spread < bestSpread) {
                bestSpread = spread;
                best = TileCheck{static_cast<double>(hit) / n, n, dx, dy, true};
            }
        }
    return best;
}

enum Kind { kStill = 0, kTurning = 1, kStuck = 2, kShaded = 3 };

struct Event {
    Sample before, after;  // the last sample before the step and the first after it (dark state: the last sample of
                           // the running level and the first dark one)
    int dir = 0;           // -1 darker, +1 brighter
    int heldSamples = 0;
    int kind = kStill;
    TileCheck tiles;       // before -> after
    double level = 0;      // dark state: the running level it is compared with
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
    // The running level and the dark state.
    double level = 0;
    bool levelOn = false;
    bool dark = false;      // under kStuckRatio x level since `darkFrom`
    bool darkDone = false;  // logged (by either check): not again until the dark state ends
    int darkN = 0;
    Sample darkFrom, levelLast;

    void Reset() { histN = 0, run = 0, pending = false, levelOn = false, dark = false, darkDone = false; }
    void Push(const Sample& s) {
        hist[1] = hist[0];
        hist[0] = s;
        if (histN < 2) ++histN;
    }
    bool Emit(double nowSec, const Event& e, Event& out) {
        if (nowSec - lastEventAt < kMinGapSec || events >= kMaxEvents) {
            ++suppressed;
            return false;
        }
        lastEventAt = nowSec;
        ++events;
        out = e;
        return true;
    }

    // The running level and the dark state (after the settle time, every sample). True when a dark state is confirmed.
    bool Stuck(const Sample& s, double nowSec, Event& out) {
        if (!levelOn) {
            level = s.luma, levelOn = true, levelLast = s;
            return false;
        }
        if (dark) {
            bool left = Moved(s, darkFrom) > kStuckRadius;
            if (left || s.luma >= kStuckLeave * level) {
                dark = darkDone = false;  // over; or the camera left: a new area, its own level from here
                if (left) level = s.luma;
                levelLast = s;
                return false;
            }
            if (darkDone || ++darkN < kStuckSamples) return false;
            darkDone = true;
            if (pending) return false;  // the step check has it
            Event e;
            e.before = levelLast, e.after = darkFrom, e.dir = -1, e.kind = kStuck, e.heldSamples = darkN;
            e.level = level;
            e.tiles = CompareTiles(levelLast, darkFrom, -1);
            return Emit(nowSec, e, out);
        }
        if (s.luma >= kMinLuma && s.luma < kStuckRatio * level) {
            dark = true, darkDone = false, darkN = 1, darkFrom = s;
            return false;
        }
        level += (s.luma - level) / kLevelSamples;
        levelLast = s;
        return false;
    }

    // One sample, in frame order. True when a step or a dark state was confirmed and is to be logged (`out`).
    bool Add(const Sample& s, double nowSec, Event& out) {
        if (!s.eligible) {
            Reset();
            return false;
        }
        ++run;
        if (run >= kSettleSamples && Stuck(s, nowSec, out)) {
            Push(s);
            return true;
        }
        if (pending) {
            bool cut = !CameraTurning(s, last);
            bool holds = cand.kind == kShaded ? CameraStill(s, last) && ShadeHolds(cand.dir, cand.before.shade, s.shade)
                                              : Holds(cand.dir, cand.before.luma, s.luma);
            if (!cut && holds) {
                last = s;
                if (++cand.heldSamples >= kHoldSamples) {
                    pending = false;
                    Push(s);
                    if (cand.dir < 0) darkDone = true;  // a dark state from this step: logged once
                    return Emit(nowSec, cand, out);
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
            if (!dir) continue;
            int kind = kStill;
            TileCheck tc = CompareTiles(h, s, dir);
            if (!CameraStill(s, h)) {
                if (!CameraTurning(s, h) || !tc.ok || tc.share < kTileShare) continue;  // a cut, or the turn explains it
                kind = kTurning;
            }
            pending = true;
            cand = Event{};
            cand.before = h, cand.after = s, cand.dir = dir, cand.heldSamples = 1, cand.kind = kind, cand.tiles = tc;
            last = s;
            break;
        }
        // The shaded half only (the whole picture didn't step): the camera still, most shaded tiles changed.
        for (int i = 0; !pending && i < histN; ++i) {
            const Sample& h = hist[i];
            if (s.frame <= h.frame || s.frame - h.frame > static_cast<uint64_t>(kMaxGapFrames)) continue;
            if (!h.hasTiles || !s.hasTiles || !CameraStill(s, h)) continue;
            int dir = ShadeStep(h.shade, s.shade);
            if (!dir) continue;
            TileCheck tc = CompareTiles(h, s, dir, true);
            if (!tc.ok || tc.share < kShadeTileShare) continue;
            pending = true;
            cand = Event{};
            cand.before = h, cand.after = s, cand.dir = dir, cand.heldSamples = 1, cand.kind = kShaded, cand.tiles = tc;
            last = s;
        }
        Push(s);
        return false;
    }
};
}  // namespace darkenlogic
