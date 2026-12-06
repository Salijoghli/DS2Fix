#pragma once

// The Drenchfort's push balls (the blue balls on the Atlas statues): a ball that fell out of the level (or whose
// saved position is broken) leaves its puzzle unsolvable, e.g. the entrance ball "missing" from its statue. DS2Fix
// puts such a ball back where the level places it, the way the game itself already does for two other balls. Always
// on. See rolleyball.cpp.
namespace fixes::rolleyball {
void Install();
// Death holds or drags a push ball (any rolleyball: its drag field set, or right at him above his head), seen within
// the last 0.5 s. Any thread. The gear wheel uses it: the gear button throws the ball, Soul Splitter must not take it.
bool PlayerHoldsBall();

// ---- For the in-game check (src/balltest.cpp). Game thread.
struct Seen {
    void* ball = nullptr;
    const char* name = nullptr;  // the table entry's name
    float pos[3] = {};
    float home[3] = {};
    int resets = 0;  // put back by the fix so far (this ball, this session)
};
// The covered ball that updated most recently (within the last second); false if none.
bool TestCurrent(Seen* out);
// Moves `ball` with the game's setPosition (the probe drops it below the level).
bool TestMove(void* ball, const float pos[3]);
// The probe's wait before a put-back, instead of the fix's 3 s.
void SetTestDelay(double seconds);
}  // namespace fixes::rolleyball
