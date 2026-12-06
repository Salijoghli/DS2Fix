#pragma once
// Assist options ([Assist] in DS2Fix.ini, the Accessibility tab): damage taken / dealt. See assist.cpp.

namespace fixes::assist {
void Install();  // after cheats (its damage hooks read the settings)
void Reload();   // re-read settings (menu)

// Damage factors for the damage hooks in cheats.cpp (any thread): 1 = the game's own.
float DamageTakenFactor();
float DamageDealtFactor();
}  // namespace fixes::assist
