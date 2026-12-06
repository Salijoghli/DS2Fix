// Assist options (all at 100 % by default, [Assist] in DS2Fix.ini, "Accessibility" tab of Mod Settings).
//
// Damage taken / dealt (DamageTaken 25-200 %, DamageDealt 50-300 %): independent of the game's difficulty. The scaling
// itself happens in the damage hooks cheats.cpp already has (Player / Character / Creature applyDamage, which god mode
// and one-hit kills use); this module only holds the settings. See cheats.cpp, "assist", for which hits count:
//   taken  a hit on Death or one of his Soul Splitter bodies (Player::applyDamage, which Death's own applyDamage and
//          the split bodies' call) whose attacker (DamageEvent +0x160) is a character that isn't one of Death's bodies;
//          damage with no character behind it (falls, kill regions, traps, hazards) keeps the game's value.
//   dealt  a hit on another character whose attacker is Death or one of his bodies (+0x160 or +0x168, the check
//          one-hit kills uses), or a character of Death's faction (his summons: Exhume's ghouls, Murder's crows).
// Never scaled: hits that aren't a positive number, the game's set-to-value hits (DamageEvent +0x21 = 4), and, when
// the factor lowers damage, hits of at least twice the victim's maximum health (scripted kills stay kills). The
// event's damage is put back after the game used it. Boss scripts see the scaled hit (their phase gates still apply).
// The difficulty and the game's lowest-difficulty record (what its difficulty achievements check) are not touched.
//
// Game speed (GameSpeed 50-125 %, GameSpeedKey): the game has its own world time scale, the WorldPacer (patches.h
// kWorldPacerUpdate): every frame the frame's dt goes through it and comes out as the world's dt, multiplied by the
// game's own slow-motion entries (script beginSlowTime). Everything in the world (characters, animations, physics,
// AI, effects, script timers) runs on that dt; menus, the HUD and Scaleform run on the frame dt. DS2Fix scales the dt
// going in, so the game's own slow motion still works on top. Its sound "Slowmo" parameter (world dt / frame dt: the
// game lowers the pitch in its slow motion) gets DS2Fix's part taken out again (kSlowmoRatio), so sound keeps its
// pitch. Only while the player controls Death (gamestate::InGameplay): cutscenes and NPC dialogue (cinematic cameras)
// and menus run at the game's speed (voices stay in sync); back in gameplay the speed eases in over about a quarter
// second. The key switches the slow-down off and on for the session. Fixes that work with the frame's dt (climbing,
// move checks, push balls) get the world's dt as before, so they behave as at a higher frame rate.

#include "fixes/assist.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <string>

#include <safetyhook.hpp>

#include "assistlogic.h"
#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::assist {
namespace {
constexpr const wchar_t* kSection = L"Assist";
constexpr float kEaseRate = 2.0f;  // speed units per second: 50 % -> 100 % in a quarter second

std::atomic<float> g_taken{1.f}, g_dealt{1.f}, g_speed{1.f};
std::atomic<int> g_key{0};

SafetyHookInline g_pacerHook;
SafetyHookMid g_slowmoHook;

// Game thread.
std::atomic<float> g_applied{1.f};  // speed this frame
float g_effective = 1.f;            // world dt in / dt the game gave, as the pacer hook last scaled it
std::atomic<bool> g_keyOff{false};
bool g_keyWasDown = false;
bool g_wasSlowed = false;
int g_stateLogs = 0;
timing::DeltaTimer g_realDt;
std::atomic<unsigned> g_slowedFrames{0};

float __fastcall PacerDetour(void* pacer, float dt) {
    float speed = g_applied.load(std::memory_order_relaxed);
    float scaled = assistlogic::ScaledDt(dt, speed);
    g_effective = dt > 0 && scaled != dt ? scaled / dt : 1.f;
    if (scaled != dt) g_slowedFrames.fetch_add(1, std::memory_order_relaxed);
    return g_pacerHook.call<float>(pacer, scaled);
}

void OnSlowmoRatio(safetyhook::Context& ctx) {
    if (g_effective != 1.f) ctx.xmm2.f32[0] = assistlogic::SoundRatio(ctx.xmm2.f32[0], g_effective);
}

// Frame start (game thread): the key, then the speed for this frame.
void OnTick() {
    float realDt = g_realDt.Step();
    float setting = g_speed.load(std::memory_order_relaxed);
    if (int key = g_key.load(std::memory_order_relaxed)) {
        bool down = input::KeyDown(key);
        if (down && !g_keyWasDown && !input::Blocked() && input::HotkeysAllowed()) {
            if (setting == 1.f) {
                logger::Write("Assist: game speed key pressed, but Game speed is 100% (nothing to switch)");
            } else {
                bool off = !g_keyOff.load(std::memory_order_relaxed);
                g_keyOff = off;
                logger::Info("Assist: game speed {} (key)",
                             off ? "back to normal" : std::format("{:.0f}%", setting * 100));
            }
        }
        g_keyWasDown = down;
    }
    if (!g_pacerHook) return;
    bool gameplay = gamestate::InGameplay();
    float target = setting == 1.f || g_keyOff.load(std::memory_order_relaxed) || !gameplay ? 1.f : setting;
    float applied = assistlogic::Approach(g_applied.load(std::memory_order_relaxed), target, realDt, kEaseRate);
    g_applied.store(applied, std::memory_order_relaxed);
    bool slowed = applied != 1.f;
    if (slowed != g_wasSlowed && setting != 1.f && g_stateLogs < 40) {
        if (++g_stateLogs == 40) logger::Write("Assist: game speed changes no longer logged");
        else
            logger::Info("Assist: game speed {}", slowed ? std::format("{:.0f}% (gameplay)", setting * 100)
                                                         : std::format("100% ({})", !gameplay ? gamestate::Reason()
                                                                                              : "switched off"));
    }
    g_wasSlowed = slowed;
}

float Percent(const wchar_t* key, float lo, float hi) {
    return assistlogic::Factor(config::GetFloat(kSection, key, 100.f), lo, hi);
}

void LoadSettings() {
    float taken = Percent(L"DamageTaken", assistlogic::kTakenMin, assistlogic::kTakenMax);
    float dealt = Percent(L"DamageDealt", assistlogic::kDealtMin, assistlogic::kDealtMax);
    float speed = Percent(L"GameSpeed", assistlogic::kSpeedMin, assistlogic::kSpeedMax);
    int key = config::GetKey(kSection, L"GameSpeedKey", 0);
    bool changed = taken != g_taken || dealt != g_dealt || speed != g_speed || key != g_key;
    g_taken = taken;
    g_dealt = dealt;
    if (speed != g_speed) g_keyOff = false;  // a new speed from the menu applies at once
    g_speed = speed;
    g_key = key;
    if (changed) {
        std::string keyName;
        for (wchar_t c : config::KeyLabel(key)) keyName += c < 128 ? static_cast<char>(c) : '?';
        logger::Info("Assist: damage taken {:.0f}%, damage dealt {:.0f}%, game speed {:.0f}% (key {})", taken * 100,
                     dealt * 100, speed * 100, keyName);
    }
}
}  // namespace

float DamageTakenFactor() { return g_taken.load(std::memory_order_relaxed); }
float DamageDealtFactor() { return g_dealt.load(std::memory_order_relaxed); }

SpeedState Speed() {
    SpeedState s;
    s.hooked = static_cast<bool>(g_pacerHook);
    s.setting = g_speed.load(std::memory_order_relaxed);
    s.applied = g_applied.load(std::memory_order_relaxed);
    s.keyOff = g_keyOff.load(std::memory_order_relaxed);
    s.slowedFrames = g_slowedFrames.load(std::memory_order_relaxed);
    return s;
}

void Reload() { LoadSettings(); }

void Install() {
    LoadSettings();
    uintptr_t pacer = memory::Resolve(patches::kWorldPacerUpdate);
    if (pacer)
        g_pacerHook = safetyhook::create_inline(reinterpret_cast<void*>(pacer), reinterpret_cast<void*>(&PacerDetour));
    if (!g_pacerHook) {
        logger::Write("Assist: world time scale not found; Game speed unavailable (damage settings still work)");
    } else if (uintptr_t ratio = memory::Resolve(patches::kSlowmoRatio)) {
        g_slowmoHook = safetyhook::create_mid(reinterpret_cast<void*>(ratio), &OnSlowmoRatio);
    }
    if (g_pacerHook && !g_slowmoHook)
        logger::Write("Assist: sound slow-motion parameter not found; a slowed game also lowers the sound's pitch");
    framelimiter::AddTickListener(OnTick);
    logger::Info("Assist: installed (game speed {}, sound pitch kept {})", g_pacerHook ? "ok" : "NOT available",
                 g_slowmoHook ? "ok" : "no");
}
}  // namespace fixes::assist
