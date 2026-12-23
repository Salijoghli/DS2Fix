#pragma once
// A level-up that XP would trigger during a cutscene or NPC dialogue (or right at its end) is held back and made once
// gameplay resumes; the XP is kept. Fixes the soft-lock / crash when Death meets the Archon (Lostlight) with an almost
// full XP bar. Always on. See leveldefer.cpp.

namespace fixes::leveldefer {
void Install();  // after camera and gamestate, before cheats (it reads addExperience's bytes before cheats hooks it)

// Level-ups asked for on purpose (cheats Level up / Max level buttons) are never held. Game thread; nests.
struct Bypass {
    Bypass();
    ~Bypass();
};

// ---- For the in-game check. Game thread.
bool Ready();                   // hook installed and the player functions found
void SetTestEnabled(bool on);   // dev sw=levelhold: off = level-ups come at once (the game's way)
void SetTestHold(bool on);      // hold level-ups as if a scene were playing
bool Pending();                 // a held level-up waits to be applied
unsigned Held();                // level-ups held so far (session)
unsigned Applied();             // held level-ups applied so far (session)
bool PlayerLevel(int* level, unsigned* required);  // current player's level and the XP that level needs
bool GiveXp(int xp);            // the game's addExperience on the player (cheat XP multiplier applies)
}  // namespace fixes::leveldefer
