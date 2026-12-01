// Idle footstep probe (see idletest.h).
//
// Stick reads come from fixes::keymove's recorder (game thread), sound events from fixes::audio's PostEvent watch
// (posting thread), animation sound triggers from its playSoundId hook, Death's move states from fixes::camera's
// recorder.

#include "idletest.h"

#include <windows.h>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "audiologic.h"
#include "fixes/audio.h"
#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keymove.h"
#include "log.h"
#include "timing.h"

namespace idletest {
namespace {
namespace cam = fixes::camera;
namespace audio = fixes::audio;
namespace km = fixes::keymove;

constexpr int kMaxCallers = 8;
int g_secs = 15, g_phases = 4;
double g_delay = 0;

// ---- shared with the posting thread / trigger hook (under g_lock)
SRWLOCK g_lock = SRWLOCK_INIT;
bool g_open = false;
audiologic::Tally g_secTally, g_phaseTally;  // "roll" index = second in the phase
int g_secTriggers = 0, g_secTriggersPlayed = 0;
uintptr_t g_callers[kMaxCallers] = {};
int g_callerHits[kMaxCallers] = {};
int g_lastSoundId = 0;
// Objects the played triggers belong to this second (SoundComponent +0x18 -> +0x18), with counts.
constexpr int kMaxOwners = 6;
uintptr_t g_owners[kMaxOwners] = {};
int g_ownerHits[kMaxOwners] = {};

uintptr_t SoundOwner(void* comp) {
    if (!comp) return 0;
    __try {
        auto* a = *reinterpret_cast<char* const*>(static_cast<char*>(comp) + 0x18);
        return a ? *reinterpret_cast<const uintptr_t*>(a + 0x18) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// ---- game thread
int g_reads = 0, g_keyNonZero = 0, g_sentNonZero = 0;  // this second
float g_maxKey = 0, g_maxSent = 0;
int g_phaseKeyNonZero = 0, g_phaseSentNonZero = 0, g_phaseReads = 0;

bool Steppy(const char* name) {
    char low[64];
    size_t i = 0;
    for (; name[i] && i < sizeof low - 1; ++i) low[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    low[i] = 0;
    return std::strstr(low, "foot") || std::strstr(low, "step") || std::strstr(low, "walk") ||
           std::strstr(low, "run") || std::strstr(low, "jog");
}

int g_second = 0;  // second within the phase

void OnPost(const char* name, uint32_t) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_open) {
        g_secTally.Add(name, 0);
        g_phaseTally.Add(name, g_second < 63 ? g_second : 63);
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void OnTrigger(int id, int result, uintptr_t caller) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_open) {
        ++g_secTriggers;
        if (result != -1) {
            ++g_secTriggersPlayed;
            uintptr_t o = SoundOwner(audio::TriggerComponent());
            for (int i = 0; i < kMaxOwners; ++i)
                if (g_owners[i] == o || !g_owners[i]) {
                    g_owners[i] = o;
                    ++g_ownerHits[i];
                    break;
                }
        }
        g_lastSoundId = id;
        for (int i = 0; i < kMaxCallers; ++i)
            if (g_callers[i] == caller || !g_callers[i]) {
                g_callers[i] = caller;
                ++g_callerHits[i];
                break;
            }
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void OnStick(const km::Sample& s) {
    ++g_reads;
    float k = std::sqrt(s.keyX * s.keyX + s.keyY * s.keyY), o = std::sqrt(s.sentX * s.sentX + s.sentY * s.sentY);
    if (k != 0) ++g_keyNonZero;
    if (o != 0) ++g_sentNonZero;
    if (k > g_maxKey) g_maxKey = k;
    if (o > g_maxSent) g_maxSent = o;
}

enum class Step { WaitGameplay, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
int g_phase = 0;
double g_phaseStart = 0, g_secStart = 0;
// Per phase result: 0 = clean idle, 1 = sounds while idle, -1 = keys used (not idle).
int g_result[8] = {};
int g_phaseTriggersPlayed = 0, g_phaseIdleSeconds = 0;
std::string g_phaseSteps;

bool PhaseSmooth(int p) { return p % 2 == 0; }

std::string Moves() {
    cam::AerialStats st = cam::AerialResult();
    std::string m;
    for (int i = 0; i < st.moveCount; ++i) m += std::format("{}{} ({})", m.empty() ? "" : ", ", st.moves[i].name, st.moves[i].frames);
    return m.empty() ? "-" : m;
}

void StartPhase(double now) {
    km::SetSmoothForTest(PhaseSmooth(g_phase));
    AcquireSRWLockExclusive(&g_lock);
    g_phaseTally.Clear();
    g_secTally.Clear();
    g_secTriggers = g_secTriggersPlayed = 0;
    g_open = true;
    g_second = 0;
    ReleaseSRWLockExclusive(&g_lock);
    g_reads = g_keyNonZero = g_sentNonZero = 0;
    g_maxKey = g_maxSent = 0;
    g_phaseKeyNonZero = g_phaseSentNonZero = g_phaseReads = 0;
    g_phaseTriggersPlayed = g_phaseIdleSeconds = 0;
    g_phaseSteps.clear();
    cam::AerialRecord(true);
    g_phaseStart = g_secStart = now;
    logger::Info("IdleTest: phase {} of {}: smooth keyboard movement {}, {} s; leave the keyboard alone", g_phase + 1,
                 g_phases, PhaseSmooth(g_phase) ? "ON" : "OFF", g_secs);
}

void EndSecond() {
    audiologic::Tally t;
    int trig, played, sid;
    AcquireSRWLockExclusive(&g_lock);
    t = g_secTally;
    trig = g_secTriggers;
    played = g_secTriggersPlayed;
    sid = g_lastSoundId;
    uintptr_t owners[kMaxOwners];
    int hits[kMaxOwners];
    for (int i = 0; i < kMaxOwners; ++i) {
        owners[i] = g_owners[i];
        hits[i] = g_ownerHits[i];
        g_owners[i] = 0;
        g_ownerHits[i] = 0;
    }
    g_secTally.Clear();
    g_secTriggers = g_secTriggersPlayed = 0;
    ++g_second;
    ReleaseSRWLockExclusive(&g_lock);
    std::string ev;
    int steps = 0;
    for (int i = 0; i < t.n; ++i) {
        ev += std::format("{}{} x{}", ev.empty() ? "" : ", ", t.e[i].name, t.e[i].posts);
        if (Steppy(t.e[i].name)) steps += t.e[i].posts;
    }
    uintptr_t you = reinterpret_cast<uintptr_t>(fixes::gearscroll::Owner());
    std::string from;
    for (int i = 0; i < kMaxOwners && hits[i]; ++i)
        from += std::format("{}{:#x}{} x{}", from.empty() ? "" : ", ", owners[i], owners[i] == you ? " (you)" : "", hits[i]);
    static uintptr_t lastYou = 0;
    if (you != lastYou) {
        logger::Info("IdleTest: the body you control (gear owner) is {:#x} (was {:#x})", you, lastYou);
        lastYou = you;
    }
    bool idle = g_keyNonZero == 0;
    if (idle) {
        ++g_phaseIdleSeconds;
        g_phaseTriggersPlayed += played;
        for (int i = 0; i < t.n; ++i)
            if (Steppy(t.e[i].name) && g_phaseSteps.find(t.e[i].name) == std::string::npos && g_phaseSteps.size() < 400)
                g_phaseSteps += std::format("{}{}", g_phaseSteps.empty() ? "" : ", ", t.e[i].name);
    }
    logger::Info("IdleTest: [{} {}] s{}: stick reads {} (keys non-zero {}, max {:.3f}; sent non-zero {}, max {:.3f}){}; "
                 "sound triggers {} ({} played, last id {:#x}, from {}); voices {}; step-like events {}; events: {}",
                 g_phase + 1, PhaseSmooth(g_phase) ? "on" : "off", g_second, g_reads, g_keyNonZero, g_maxKey,
                 g_sentNonZero, g_maxSent, idle ? "" : " KEYS USED", trig, played, sid, from.empty() ? "-" : from, audio::Now().voices, steps, ev.empty() ? "-" : ev);
    g_phaseReads += g_reads;
    g_phaseKeyNonZero += g_keyNonZero;
    g_phaseSentNonZero += g_sentNonZero;
    g_reads = g_keyNonZero = g_sentNonZero = 0;
    g_maxKey = g_maxSent = 0;
}

void EndPhase() {
    AcquireSRWLockExclusive(&g_lock);
    g_open = false;
    ReleaseSRWLockExclusive(&g_lock);
    cam::AerialRecord(false);
    bool idleAll = g_phaseKeyNonZero == 0;
    bool sounds = g_phaseTriggersPlayed > 0 || !g_phaseSteps.empty();
    g_result[g_phase] = g_phaseIdleSeconds == 0 ? -1 : sounds ? 1 : 0;
    logger::Info("IdleTest: phase {} (smooth {}): {} stick reads, keys non-zero in {}, sent non-zero in {}; {} idle "
                 "seconds{}: {} sound triggers played, step-like events: {}; move states: {}",
                 g_phase + 1, PhaseSmooth(g_phase) ? "on" : "off", g_phaseReads, g_phaseKeyNonZero, g_phaseSentNonZero,
                 g_phaseIdleSeconds, idleAll ? "" : " (keys used in the others)", g_phaseTriggersPlayed,
                 g_phaseSteps.empty() ? "-" : g_phaseSteps, Moves());
}

void Finish(const char* verdict, const std::string& why) {
    AcquireSRWLockExclusive(&g_lock);
    g_open = false;
    ReleaseSRWLockExclusive(&g_lock);
    cam::AerialRecord(false);
    audio::SetPostListener(nullptr);
    audio::HookSoundTriggers(nullptr);
    km::SetRecorder(nullptr);
    km::Reload();  // smooth movement back to its normal state
    std::string callers;
    for (int i = 0; i < kMaxCallers && g_callers[i]; ++i)
        callers += std::format("{}{:#x} x{}", callers.empty() ? "" : ", ", g_callers[i], g_callerHits[i]);
    if (!callers.empty()) logger::Info("IdleTest: sound trigger callers (return addresses): {}", callers);
    logger::Info("IdleTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Conclude() {
    bool onSounds = false, offSounds = false, onIdle = false, offIdle = false;
    for (int p = 0; p < g_phases; ++p) {
        if (g_result[p] < 0) continue;
        (PhaseSmooth(p) ? onIdle : offIdle) = true;
        if (g_result[p] == 1) (PhaseSmooth(p) ? onSounds : offSounds) = true;
    }
    if (!onIdle && !offIdle) return Finish("SKIP", "a key was used in every phase (leave the keyboard alone)");
    if (!onSounds && !offSounds)
        return Finish("PASS", "no animation sound trigger and no step-like event while Death stood still");
    std::string where = onSounds && offSounds ? "with smooth movement on and off (not the smooth movement)"
                        : onSounds            ? (offIdle ? "only with smooth movement ON (DS2Fix's)"
                                                         : "with smooth movement on (no idle phase with it off)")
                                              : "only with smooth movement OFF";
    Finish("FAIL", "sounds while Death stood still " + where);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_step == Step::WaitGameplay) {
        if (!g_steady.Update(fixes::gamestate::InGameplay() && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay))
            return;
        km::SetRecorder(&OnStick);
        g_phase = 0;
        g_step = Step::Run;
        return StartPhase(now);
    }
    if (!fixes::gamestate::InGameplay()) return Finish("SKIP", "left gameplay");
    if (now - g_secStart >= 1.0) {
        g_secStart += 1.0;
        EndSecond();
    }
    if (now - g_phaseStart < g_secs) return;
    EndPhase();
    if (++g_phase < g_phases) return StartPhase(now);
    Conclude();
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_idletest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    if (const char* s = std::strstr(buf, "secs=")) {
        int n = std::atoi(s + 5);
        if (n >= 5 && n <= 120) g_secs = n;
    }
    if (const char* s = std::strstr(buf, "phases=")) {
        int n = std::atoi(s + 7);
        if (n >= 2 && n <= 8) g_phases = n;
    }
    if (!km::Hooked()) {
        logger::Write("IdleTest: RESULT SKIP the keyboard move stick isn't hooked");
        return;
    }
    audio::SetPostListener(&OnPost);
    audio::HookSoundTriggers(&OnTrigger);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("IdleTest: probe on, {} phases of {} s (smooth movement on / off alternating)", g_phases, g_secs);
}
}  // namespace idletest
