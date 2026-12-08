#pragma once
// Dialogue line skip fix (src/fixes/dialogskip.cpp): when to clear the dialog manager's "early topic wheel" flag.
// Pure, unit tested.
//
// The game's dialog manager sets the flag while it shows the topic wheel early (during a dialog's last line); while
// it is set, Jump (Space / pad A) doesn't skip dialogue lines. It is cleared when the wheel step runs or a topic is
// picked, but not when the conversation ends, so a talk that ends with it on leaves Space dead in every later talk
// until a wheel shows (game bug). The flag only means something while a dialog runs (the manager holds dialog frames),
// so it is cleared once it has been on with no dialog running for a moment.

namespace dialogskiplogic {

// How long the flag must stay on with no dialog running before it is cleared (seconds): never in the middle of the
// game's own steps.
constexpr double kSettle = 0.5;

struct Watch {
    double stuckFor = 0;  // seconds the flag has been on with no dialog frames, in a row

    // earlyFlag: the manager's flag; frames: its dialog frame count (< 0 = unreadable); dt: seconds since the last
    // look. True when the flag should be cleared now.
    bool Step(bool earlyFlag, int frames, double dt) {
        if (!earlyFlag || frames != 0) {
            stuckFor = 0;
            return false;
        }
        stuckFor += dt;
        if (stuckFor < kSettle) return false;
        stuckFor = 0;
        return true;
    }
};

// One log line per clear, at most one per `gap` seconds; clears in between are counted into the next line.
struct LogLimit {
    double next = -1e9;
    int held = 0;  // clears not logged yet

    // True when this clear is logged; `unlogged` then holds how many earlier clears weren't.
    bool Allow(double now, int& unlogged, double gap = 60.0) {
        if (now < next) {
            ++held;
            return false;
        }
        unlogged = held;
        held = 0;
        next = now + gap;
        return true;
    }
};
}  // namespace dialogskiplogic
