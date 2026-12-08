#pragma once
// Sound: more memory for the Wwise sound engine and a higher voice limit (both always on), mono output ([Audio] Mono),
// and
// diagnostics in DS2Fix.log for sounds that don't play (events the engine refused, voices stopped by the voice limit,
// nearly full sound memory, sound categories paused / resumed).
#include <cstdint>

namespace fixes::audio {
// DllMain, before the game starts its sound engine: raises the pool sizes it will ask Wwise for.
void InstallEarly();
// With the other hooks, before fixes::background (resolves the sound manager through the window suspend's code).
void Install();
// Re-reads [Audio] Mono (menu); applied at the next frame tick.
void Reload();
// Mono audio is not checked in game yet: while false its output voice isn't looked up, [Audio] Mono in DS2Fix.ini is
// ignored and its Mod Settings row is greyed out (the rest of this module is unaffected). Set to true once checked.
constexpr bool kMonoAvailable = false;
inline bool MonoAvailable() { return kMonoAvailable; }

// Roll probe (soundtest.cpp). Listener for every sound event the game posts (name, playing ID; 0 = refused), called on
// the posting thread; nullptr = none.
void SetPostListener(void (*fn)(const char* name, uint32_t playingId));
// A second listener of the same kind, for a fix (the gear wheel during focus watches the target-change sound);
// nullptr = none. PostHooked: the event post hook is in place (else no listener is ever called).
void SetPostWatcher(void (*fn)(const char* name, uint32_t playingId));
bool PostHooked();
// Sound captions (fixes/captions.cpp): every event that started (playing ID != 0), with its Wwise game object (the
// emitter; AK::SoundEngine::Query::GetPosition gives its place). Posting thread; nullptr = none.
void SetCaptionWatcher(void (*fn)(const char* name, uint32_t playingId, uint64_t gameObject));
// A third listener of the same kind, for the subtitle speaker names (fixes/subtitles.cpp), called only for events that
// started (playing ID != 0); nullptr = none.
void SetVoiceWatcher(void (*fn)(const char* name, uint32_t playingId));
// Hooks SoundComponent::playSoundId (animation sound triggers and two other trigger kinds) and calls fn for each call:
// sound ID, the result (-1 = nothing played), return address (who fired it). Once, at startup.
void HookSoundTriggers(void (*fn)(int soundId, int result, uintptr_t caller));
// Inside that listener only: the SoundComponent the trigger is for (its +0x18 -> +0x18 is the object it belongs to).
void* TriggerComponent();

struct Stats {
    uint64_t posted = 0, refused = 0, culled = 0;  // since startup
    int voices = -1, voicesPeak = 0, limit = 0;    // -1: not known
};
Stats Now();
}  // namespace fixes::audio
