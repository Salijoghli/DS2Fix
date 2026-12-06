#pragma once
// Assist options ([Assist] in DS2Fix.ini, the Accessibility tab): damage taken / dealt and game speed. See assist.cpp.

namespace fixes::assist {
void Install();  // after gamestate (its frame listener decides gameplay first) and cheats (the damage hooks)
void Reload();   // re-read settings (menu)

// Damage factors for the damage hooks in cheats.cpp (any thread): 1 = the game's own.
float DamageTakenFactor();
float DamageDealtFactor();

// Game speed, for logs and probes.
struct SpeedState {
    bool hooked = false;     // the world time scale was found and hooked
    float setting = 1;       // [Assist] GameSpeed as a factor
    float applied = 1;       // the speed in use this frame (1 in cutscenes, dialogue, menus, or switched off)
    bool keyOff = false;     // the key switched it off for now
    unsigned slowedFrames = 0;  // world updates run at a speed other than the game's own
};
SpeedState Speed();
}  // namespace fixes::assist
