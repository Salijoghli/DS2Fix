// Assist options (all at 100 % by default, [Assist] in DS2Fix.ini, "Accessibility" tab of Mod Settings).
//
// Damage taken / dealt (DamageTaken 25-200 %, DamageDealt 50-300 %): independent of the game's difficulty. The scaling
// itself happens in the damage hooks cheats.cpp already has (Player / Character / Creature applyDamage, which god mode
// and one-hit kills use); this module only holds the settings. See cheats.cpp, "assist", for which hits count:
//   taken  a hit on Death or one of his Soul Splitter bodies (Player::applyDamage, which Death's own applyDamage and the
//          split bodies' call) whose attacker (DamageEvent +0x160) is a character that isn't one of Death's bodies;
//          damage with no character behind it (falls, kill regions, traps, hazards) keeps the game's value.
//   dealt  a hit on another character whose attacker is Death or one of his bodies (+0x160 or +0x168, the check
//          one-hit kills uses), or a character of Death's faction (his summons: Exhume's ghouls, Murder's crows).
// Never scaled: hits that aren't a positive number, the game's set-to-value hits (DamageEvent +0x21 = 4), and, when
// the factor lowers damage, hits of at least twice the victim's maximum health (scripted kills stay kills). The
// event's damage is put back after the game used it. Boss scripts see the scaled hit (their phase gates still apply).
// The difficulty and the game's lowest-difficulty record (what its difficulty achievements check) are not touched.

#include "fixes/assist.h"

#include <windows.h>
#include <atomic>
#include <string>

#include "assistlogic.h"
#include "config.h"
#include "log.h"

namespace fixes::assist {
namespace {
constexpr const wchar_t* kSection = L"Assist";

std::atomic<float> g_taken{1.f}, g_dealt{1.f};

float Percent(const wchar_t* key, float lo, float hi) {
    return assistlogic::Factor(config::GetFloat(kSection, key, 100.f), lo, hi);
}

void LoadSettings() {
    float taken = Percent(L"DamageTaken", assistlogic::kTakenMin, assistlogic::kTakenMax);
    float dealt = Percent(L"DamageDealt", assistlogic::kDealtMin, assistlogic::kDealtMax);
    bool changed = taken != g_taken || dealt != g_dealt;
    g_taken = taken;
    g_dealt = dealt;
    if (changed) logger::Info("Assist: damage taken {:.0f}%, damage dealt {:.0f}%", taken * 100, dealt * 100);
}
}  // namespace

float DamageTakenFactor() { return g_taken.load(std::memory_order_relaxed); }
float DamageDealtFactor() { return g_dealt.load(std::memory_order_relaxed); }

void Reload() { LoadSettings(); }

void Install() {
    LoadSettings();
    logger::Write("Assist: installed (damage taken / dealt through the cheats' damage hooks)");
}
}  // namespace fixes::assist
