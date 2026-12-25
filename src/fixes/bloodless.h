#pragma once

// The Bloodless (side quest of the Blademaster, quest_z2sq6_the_bloodless): a Bloodless killed by anything but Death
// himself (his summoned ghouls or crows, ...) is never counted, and it doesn't come back, so the quest stays at 2/3.
// DS2Fix credits such a kill to Death, the way the game already credits kills by his horse. Always on. See
// bloodless.cpp.
#include <string>

namespace fixes::bloodless {
void Install();

// ---- For the in-game check. Game thread.
struct Death {
    std::string victim, attacker;  // class names ("" = no attacker)
    bool credited = false;         // DS2Fix sent the kill to Death
    bool callOk = false;           // ... and the game's call returned normally
};
// Test only: credit every creature's death by a non-Death attacker, not just the Bloodless.
void SetTestAllCreatures(bool on);
void SetTestEnabled(bool on);  // dev sw=bloodless: off = kills by others are not sent to Death (the game's way)
// Called for every creature death the hook sees (test only; null = none).
void SetDeathListener(void (*fn)(const Death&));
}  // namespace fixes::bloodless
