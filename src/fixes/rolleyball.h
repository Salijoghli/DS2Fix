#pragma once

// Push balls (rolleyballs) that can't be used any more: a Drenchfort ball that fell out of the level (or whose saved
// position is broken, e.g. the entrance ball "missing" from its statue), and the Abyssal Forge DLC's balls that end up
// wedged where they can't be moved (the Shadow Helm's rotating bridge) or out of their room. DS2Fix puts such a ball
// back where the level places it, the way the game itself already does for two other balls. Always on. See
// rolleyball.cpp and balllogic.h.
namespace fixes::rolleyball {
void Install();
// Death holds or drags a push ball (any rolleyball: its drag field set, or right at him above his head), seen within
// the last 0.5 s. Any thread. The gear wheel uses it: the gear button throws the ball, Soul Splitter must not take it.
bool PlayerHoldsBall();

// F2 Dev > Testing switches (session only, on by default) until the DLC rules are confirmed in game.
void SetDrenchfortFix(bool on);  // dev sw=ballfort
bool ShadowHelmFix();
void SetShadowHelmFix(bool on);
bool AbyssalForgeFix();
void SetAbyssalForgeFix(bool on);

// ---- For the in-game check. Game thread.
struct Seen {
    void* ball = nullptr;
    const char* name = nullptr;  // the table entry's name
    float pos[3] = {};
    float home[3] = {};
    int resets = 0;         // put back by the fix so far (this ball, this session)
    int stuckRule = 0;      // 0 none (Drenchfort), 1 trap zone (Shadow Helm bridge), 2 Death trying at it
    float trap[3] = {};     // stuckRule 1: a resting place inside the trap
    bool lastStuck = false; // the last put-back was for "stuck" (not "out of its area")
    bool onPlate = false;   // resting on one of its puzzle's pressure plates (solved: the fix leaves it there)
};
// The covered ball that updated most recently (within the last second); false if none.
bool TestCurrent(Seen* out);
// Every covered ball that updated within the last second (at most `max`); how many.
int TestAll(Seen* out, int max);
// The same for one ball (updated within the last second); false if not.
bool TestBall(void* ball, Seen* out);
// Moves `ball` with the game's setPosition (the probe drops it below the level / into the trap).
bool TestMove(void* ball, const float pos[3]);
// Death's position; false without a player.
bool TestPlayer(float out[3]);
// The probe's waits instead of the fix's (seconds; -1 = the fix's own): out of its area (3 s), stuck (60 / 90 s).
void SetTestDelay(double seconds);
void SetTestStuckDelay(double seconds);
}  // namespace fixes::rolleyball
