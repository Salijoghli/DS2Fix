#pragma once
// The HUD in its chosen layout from the first frame it shows (fixes/hud.cpp; unit tested in tests/test_hudstart.cpp).
//
// The layout ([HUDLayout]) needs things the game only gives once its HUD movies were drawn: where the game puts each
// part (the viewports it passes to SetViewport) and, with a preset, the X / Y / Scale worked out from those for this
// screen. On a world entry (Continue, a load, a travel) and on a screen change those are not known for a frame or two,
// and the parts that follow another part (the potion slots, the ammo pips) read where it was drawn last frame. Until
// then the HUD's movies are drawn off screen (their viewport moved past the screen's right edge: nothing is drawn, the
// movies and the game's own show / hide state untouched), so the first frame anyone sees is the finished layout.
// Before (v0.7.0): the parts showed in the game's layout (or placed from their whole stage) for about a second, until
// the next once-a-second measurement.

#include <cmath>
#include <cstdint>

namespace hudstart {

// A preset's values are not worked out for this screen and HUD corner yet: `level` is a real preset (not Original,
// not Custom: hudpresets Level 1..count-1) and the screen it was last worked out for (`doneW` x `doneH`, `doneCorner`)
// is not this one.
inline bool PresetPending(int level, int count, int doneW, int doneH, int doneCorner, int w, int h, int corner) {
    if (level <= 0 || level >= count) return false;
    return doneW != w || doneH != h || doneCorner != corner;
}

// What a HUD update found (game thread): the HUD's movies must not be shown as drawn this frame.
struct UpdateState {
    bool firstUpdate = false;     // the first HUD update in the world (no part drawn yet: followers can't follow)
    bool presetPending = false;   // PresetPending for the screen of the last draw
    bool presetApplied = false;   // a preset was applied in this update (the followers saw last frame's places)
    bool contentMissing = false;  // a moved part whose content is not known yet (placed from its whole stage)
};
inline bool HoldFor(const UpdateState& s) { return s.firstUpdate || s.presetPending || s.presetApplied || s.contentMissing; }

// Per draw (the drawing thread): hold while `want`, but never longer than `maxFrames` frames in a row (a part that
// can't be measured, e.g. its movie never drawn, must not keep the HUD away); gives up until `want` clears again.
struct HoldGate {
    bool on = false;      // holding (or gave up) since `start`
    bool gaveUp = false;  // this run of `want` went over maxFrames
    uint64_t start = 0;
    uint64_t held = 0;    // frames held in this run (for the log)
    uint64_t lastFrame = ~0ull;
    // Returns true when the movie drawn now goes off screen. Call for every draw; `frame` counts frames.
    bool Step(bool want, uint64_t frame, uint64_t maxFrames) {
        if (!want) {
            on = gaveUp = false;
            return false;
        }
        if (!on) {
            on = true;
            gaveUp = false;
            start = frame;
            held = 0;
        }
        if (gaveUp) return false;
        if (frame - start >= maxFrames) {
            gaveUp = true;
            return false;
        }
        if (frame != lastFrame) ++held, lastFrame = frame;
        return true;
    }
};

// One part's movie given its set-up viewport (fixes/hud.cpp OddViewport: a movie made again on a load or when a menu
// closes first gets its full size, not its place): that draw is kept off screen and the viewport not stored, whether
// the HUD updates or not. At most `maxFrames` frames in a row (a screen where it never ends must still show the part).
struct OddRun {
    uint64_t lastFrame = ~0ull;
    uint64_t run = 0;
    bool Step(bool odd, uint64_t frame, uint64_t maxFrames) {
        if (!odd) {
            run = 0;
            return false;
        }
        if (frame != lastFrame) {
            run = lastFrame != ~0ull && frame == lastFrame + 1 ? run + 1 : 1;
            lastFrame = frame;
        }
        return run <= maxFrames;
    }
};

// The game hands a movie's own stored viewport back to SetViewport when it sets the movie's scale mode (MovieImpl vtable
// +0x60, 0x140A21060: the UI re-init of a live resolution change and a movie's set-up). What is stored is what DS2Fix
// handed out last: the part moved by its layout, or parked past the screen's right edge (the draws held off screen).
// Taken as the game's place it was wrong until the part's next draw, and for a part the game isn't showing (the gilt
// counter) the preset was worked out from it: "Souls viewport 2576,0 2560x1440" = 2560 + 16, Souls X / Y -466,-84
// instead of about -208,25 at 2560x720 (2026-12-17). Such a viewport stands for the one the game gave before.
struct ViewRect {
    int l = 0, t = 0, w = 0, h = 0, bufferW = 0, bufferH = 0;
    bool operator==(const ViewRect&) const = default;
};
struct ViewEcho {
    const void* movie = nullptr;
    ViewRect game, out;
    void Handed(const void* m, const ViewRect& g, const ViewRect& o) { movie = m, game = g, out = o; }
    // `in` is our own viewport coming back: `g` = the game's it stands for.
    bool Echo(const void* m, const ViewRect& in, ViewRect& g) const {
        if (m != movie || out == game || !(in == out)) return false;
        g = game;
        return true;
    }
};

// The hudcanvas clips HudStartTest judges, one frame of one clip. What counts is what the screen shows:
//   - a clip with its art faded out shows nothing wherever it is. The Soul Splitter prompt is always at its place and
//     `_visible`; its art (internal_mc) is at alpha 0 until the game calls SplitterPrompt_Show;
//   - the parked place (far off screen: hidden, e.g. the game hides the HUD for a conversation) is not a place of the
//     layout: the frames before it are compared with the last place the clip had on screen;
//   - a clip that shows while it is to be hidden is wrong wherever it is.
constexpr double kParkedY = -10000;  // where fixes/hud.cpp puts the Splitter prompt while it is hidden
struct ClipFrame {
    bool have = false;        // its values could be read
    bool visible = false;     // its _visible
    bool wantHidden = false;  // a setting or the hide-UI flag hides it
    double artAlpha = 100;    // _alpha of the art inside
    double x = 0, y = 0, sx = 0, sy = 0;
    bool parked() const { return y <= kParkedY + 1; }
    bool shows() const { return have && visible && artAlpha > 0 && !parked(); }
    bool samePlace(const ClipFrame& o) const {
        return std::fabs(x - o.x) <= 0.75 && std::fabs(y - o.y) <= 0.75 && std::fabs(sx - o.sx) <= 0.75 &&
               std::fabs(sy - o.sy) <= 0.75;
    }
};
// A frame whose place can be the finished layout's.
inline bool ClipHasPlace(const ClipFrame& c) { return c.have && !c.parked(); }
enum class ClipVerdict { Fine, Elsewhere, ShownWhileHidden };
// `finished`: the clip's last frame with a place (null = none).
inline ClipVerdict JudgeClip(const ClipFrame& c, const ClipFrame* finished) {
    if (!c.shows()) return ClipVerdict::Fine;
    if (c.wantHidden) return ClipVerdict::ShownWhileHidden;
    return finished && !c.samePlace(*finished) ? ClipVerdict::Elsewhere : ClipVerdict::Fine;
}

}  // namespace hudstart
