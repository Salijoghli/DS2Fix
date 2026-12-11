#pragma once
// Short presses at low frame rates (input.cpp "Short presses", docs/development.md "Deathgrip swing points at low
// frame rates", seventh pass). The game reads its input once per frame: the pad with one XInputGetState call, the
// keyboard and mouse by folding the Raw Input events of the frame into a held state. A press that starts and ends
// between two of those reads never reaches an action: at 20 fps a 20-35 ms tap is lost about half the time, and with
// frame spikes of 100-150 ms even an ordinary 80-120 ms press can fall inside one frame (measured 2026-12-11). In a
// Deathgrip swing a lost press means Death falls.
// DS2Fix keeps such a press for one frame:
//   - Raw Input: a release that arrives in the same frame as its press is held back and handed to the game at the
//     start of the next frame (RawKey); the press itself goes through untouched.
//   - Pad: a background poll (every few ms) notes buttons / triggers that went down after the game's last read
//     (PadLatch); the game's next read gets them as down once, then the real state again.
// A press the game already saw, a held button and every release in a later frame are not touched, so at 60 fps
// (frames of 17 ms, presses of 80+ ms) nothing changes. Pure logic, unit tested (tests/test_inputlatch.cpp).
#include <algorithm>
#include <cstdint>

namespace inputlatch {

// ---- Raw Input (keyboard keys, mouse buttons)
struct RawKey {
    bool down = false;        // as the game was told
    uint64_t downFrame = 0;   // the frame its press arrived in
};
enum class RawAct { Pass, Defer };

// One press (isDown) or release of a key / button, arriving while the game is in frame `frame` (the frame counter
// of the frame limiter: it steps once per game frame). A press of a key already down (keyboard auto-repeat) keeps
// the first press's frame. Defer: the release came in the press's frame; hold it back to the next frame.
inline RawAct OnRaw(RawKey& k, bool isDown, uint64_t frame) {
    if (isDown) {
        if (!k.down) k.down = true, k.downFrame = frame;
        return RawAct::Pass;
    }
    bool same = k.down && k.downFrame == frame;
    k.down = false;
    return same ? RawAct::Defer : RawAct::Pass;
}

// Mouse button bits of RAWMOUSE::usButtonFlags: the press bit is the release bit >> 1.
inline constexpr uint16_t kMouseUps[5] = {0x0002, 0x0008, 0x0020, 0x0080, 0x0200};  // left, right, middle, 4, 5

// ---- Pad (XInput)
inline constexpr uint8_t kTrigger = 30;  // XINPUT_GAMEPAD_TRIGGER_THRESHOLD: a trigger above this is pressed

struct PadState {
    uint16_t buttons = 0;
    uint8_t lt = 0, rt = 0;
};

struct PadLatch {
    PadState reported;   // what the game's last read returned
    uint16_t seen = 0;   // buttons pressed after that read (background polls)
    uint8_t seenLt = 0, seenRt = 0;  // the highest trigger values seen after it while the trigger was released there

    // A background poll of the real pad.
    void OnPoll(const PadState& now) {
        seen |= static_cast<uint16_t>(now.buttons & ~reported.buttons);
        if (reported.lt <= kTrigger && now.lt > kTrigger) seenLt = std::max(seenLt, now.lt);
        if (reported.rt <= kTrigger && now.rt > kTrigger) seenRt = std::max(seenRt, now.rt);
    }
    // The game's read: `now` is the real pad; returns what the game gets (a press made and released since the last
    // read is in it once).
    PadState OnGameRead(PadState now) {
        now.buttons |= seen;
        if (now.lt <= kTrigger && seenLt > kTrigger) now.lt = seenLt;
        if (now.rt <= kTrigger && seenRt > kTrigger) now.rt = seenRt;
        reported = now;
        seen = 0;
        seenLt = seenRt = 0;
        return now;
    }
};

}  // namespace inputlatch
