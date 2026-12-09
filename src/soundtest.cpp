// Roll sound probe (see soundtest.h).
//
// Input is sent with input::Send like a real keyboard, from the frame tick on the game thread (as jumptest). Sound
// events come from fixes::audio's PostEvent watch (posting thread), animation sound triggers from its playSoundId hook;
// both only count while a roll's window is open. Death's move states come from fixes::camera's recorder.

#include "soundtest.h"

#include <windows.h>
#include <cctype>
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
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace soundtest {
namespace {
namespace cam = fixes::camera;
namespace audio = fixes::audio;

// GameplayCommandId values (table at 0x1402685F8): GAMEPLAY_UP 0 (forward), GAMEPLAY_BLOCK 6 (evade / roll).
constexpr int kCmdForward = 0x00, kCmdEvade = 0x06;
constexpr double kRollPress = 0.2, kPress = 0.08, kForwardUp = 1.0, kWindow = 1.3, kGap = 0.5, kSettle = 1.5;
constexpr int kMaxPhases = 4, kMaxCallers = 8;

int g_rolls = 8;
int g_phases = 2;
double g_caps[kMaxPhases] = {60, 0};
int g_rollKey = 0, g_fwdKey = 0;
double g_delay = 0;

// ---- shared with the posting thread / trigger hook (under g_lock)
SRWLOCK g_lock = SRWLOCK_INIT;
bool g_open = false;  // a roll's window is open
int g_roll = 0;       // its number in the phase
audiologic::Tally g_tally;
int g_triggers = 0, g_triggersSilent = 0, g_refusedInRoll = 0;
std::string g_rollEvents;
uintptr_t g_callers[kMaxCallers] = {};
int g_callerHits[kMaxCallers] = {};

void OnPost(const char* name, uint32_t id) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_open) {
        g_tally.Add(name, g_roll);
        if (g_rollEvents.size() < 600) {
            if (!g_rollEvents.empty()) g_rollEvents += ", ";
            g_rollEvents += name;
            if (!id) g_rollEvents += " (REFUSED)";
        }
        if (!id) ++g_refusedInRoll;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void OnTrigger(int, int result, uintptr_t caller) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_open) {
        ++g_triggers;
        if (result == -1) ++g_triggersSilent;
        for (int i = 0; i < kMaxCallers; ++i)
            if (g_callers[i] == caller || !g_callers[i]) {
                g_callers[i] = caller;
                ++g_callerHits[i];
                break;
            }
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

bool LooksLikeRoll(const char* name) {
    char low[128];
    size_t i = 0;
    for (; name[i] && i < sizeof low - 1; ++i) low[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    low[i] = 0;
    return std::strstr(low, "roll") || std::strstr(low, "evade") || std::strstr(low, "dodge");
}

enum class Step { WaitGameplay, Settle, Roll, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
int g_phase = 0;
double g_t = 0;  // start of the current step / roll
bool g_fwdDown = false, g_rollDown = false, g_rollSent = false;
int g_performed = 0;
uint64_t g_missing[kMaxPhases] = {};  // per phase: bit r = roll r had no roll move state
uint64_t g_frame0 = 0;
double g_phaseStart = 0;
audio::Stats g_stats0;
std::string g_problems;
bool g_anyRoll = false;
int g_totalPerformed = 0;

void ReleaseKeys() {
    if (g_fwdDown) SendVk(g_fwdKey, true);
    if (g_rollDown) SendVk(g_rollKey, true);
    g_fwdDown = g_rollDown = false;
}

void Finish(const char* verdict, const std::string& why) {
    ReleaseKeys();
    AcquireSRWLockExclusive(&g_lock);
    g_open = false;
    ReleaseSRWLockExclusive(&g_lock);
    cam::AerialRecord(false);
    audio::SetPostListener(nullptr);
    audio::HookSoundTriggers(nullptr);
    fixes::framelimiter::SetTestGameplayCap(-1);
    std::string callers;
    for (int i = 0; i < kMaxCallers && g_callers[i]; ++i)
        callers += std::format("{}{:#x} x{}", callers.empty() ? "" : ", ", g_callers[i], g_callerHits[i]);
    if (!callers.empty()) logger::Info("SoundTest: sound trigger callers (return addresses): {}", callers);
    logger::Info("SoundTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

std::string CapName(double cap) { return cap > 0 ? std::format("{:g} fps cap", cap) : std::string("uncapped"); }

void StartPhase(double now) {
    fixes::framelimiter::SetTestGameplayCap(g_caps[g_phase]);
    AcquireSRWLockExclusive(&g_lock);
    g_tally.Clear();
    ReleaseSRWLockExclusive(&g_lock);
    g_performed = 0;
    g_roll = 0;
    g_step = Step::Settle;
    g_t = now;
}

void EndPhase(double now) {
    double secs = now - g_phaseStart;
    double fps = secs > 0 ? (fixes::framelimiter::Frame() - g_frame0) / secs : 0;
    audio::Stats s = audio::Now();
    logger::Info("SoundTest: phase {} ({}): {:.0f} fps measured, {} of {} rolls performed; {} voices stopped by the "
                 "voice limit ({}), {} events refused, voices peak {}",
                 g_phase + 1, CapName(g_caps[g_phase]), fps, g_performed, g_rolls, s.culled - g_stats0.culled, s.limit,
                 s.refused - g_stats0.refused, s.voicesPeak);
    g_totalPerformed += g_performed;
    if (g_performed) g_anyRoll = true;
    AcquireSRWLockExclusive(&g_lock);
    audiologic::Tally t = g_tally;
    ReleaseSRWLockExclusive(&g_lock);
    uint64_t performedMask = 0;
    for (int r = 0; r < g_rolls; ++r)
        if (!(g_missing[g_phase] >> r & 1)) performedMask |= 1ull << r;
    for (int i = 0; i < t.n; ++i) {
        uint64_t in = t.e[i].rolls & performedMask;
        int with = audiologic::Tally::Bits(in);
        if (!audiologic::RollEvent(with, g_performed)) continue;
        uint64_t miss = performedMask & ~t.e[i].rolls;
        std::string list;
        for (int r = 0; r < g_rolls; ++r)
            if (miss >> r & 1) list += std::format("{}{}", list.empty() ? "" : ", ", r + 1);
        logger::Info("SoundTest:   event '{}' in {} of {} performed rolls{}", t.e[i].name, with, g_performed,
                     list.empty() ? std::string() : " - MISSING in roll " + list);
        if (!list.empty())
            g_problems += std::format("; {}: '{}' missing in {} of {} rolls", CapName(g_caps[g_phase]), t.e[i].name,
                                      g_performed - with, g_performed);
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_step != Step::WaitGameplay && !fixes::gamestate::InGameplay()) return Finish("SKIP", "left gameplay");
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay))
                return;
            if (!g_fwdKey) g_fwdKey = fixes::keybinds::BoundKey(kCmdForward);
            if (!g_rollKey) g_rollKey = fixes::keybinds::GameplayInput(kCmdEvade);
            logger::Info("SoundTest: keys (VK): forward {:#x}, evade {:#x}; {} rolls per phase, {} phases", g_fwdKey,
                         g_rollKey, g_rolls, g_phases);
            if (!g_fwdKey || !g_rollKey || g_rollKey < 8) return Finish("SKIP", "no keyboard key bound to Forward or Evade");
            g_phase = 0;
            return StartPhase(now);
        case Step::Settle:
            if (now - g_t < kSettle) return;
            g_frame0 = fixes::framelimiter::Frame();
            g_phaseStart = now;
            g_stats0 = audio::Now();
            g_missing[g_phase] = 0;
            g_step = Step::Roll;
            g_t = now;
            g_rollSent = false;
            return;
        case Step::Roll: {
            double t = now - g_t;
            if (t < kWindow + kGap && !g_fwdDown && !g_rollSent && t < kForwardUp) {  // roll start
                AcquireSRWLockExclusive(&g_lock);
                g_open = true;
                g_triggers = g_triggersSilent = g_refusedInRoll = 0;
                g_rollEvents.clear();
                ReleaseSRWLockExclusive(&g_lock);
                cam::AerialRecord(true);
                SendVk(g_fwdKey, false);
                g_fwdDown = true;
            }
            if (!g_rollSent && t >= kRollPress) {
                SendVk(g_rollKey, false);
                g_rollDown = true;
                g_rollSent = true;
            }
            if (g_rollDown && t >= kRollPress + kPress) {
                SendVk(g_rollKey, true);
                g_rollDown = false;
            }
            if (g_fwdDown && t >= kForwardUp) {
                SendVk(g_fwdKey, true);
                g_fwdDown = false;
            }
            if (t < kWindow) return;
            bool wasOpen;
            int trig, silent, refused;
            std::string events;
            AcquireSRWLockExclusive(&g_lock);
            wasOpen = g_open;
            g_open = false;
            trig = g_triggers;
            silent = g_triggersSilent;
            refused = g_refusedInRoll;
            events = g_rollEvents;
            ReleaseSRWLockExclusive(&g_lock);
            if (wasOpen) {
                cam::AerialRecord(false);
                cam::AerialStats st = cam::AerialResult();
                std::string moves;
                bool rolled = false;
                for (int i = 0; i < st.moveCount; ++i) {
                    rolled |= LooksLikeRoll(st.moves[i].name);
                    moves += std::format("{}{} ({})", moves.empty() ? "" : ", ", st.moves[i].name, st.moves[i].frames);
                }
                if (rolled) ++g_performed;
                else g_missing[g_phase] |= 1ull << g_roll;
                logger::Info("SoundTest: [{}] roll {}: {}; moves {}; {} sound triggers ({} played nothing); events "
                             "({} refused): {}",
                             CapName(g_caps[g_phase]), g_roll + 1, rolled ? "rolled" : "NO roll move state seen",
                             moves.empty() ? "-" : moves, trig, silent, refused, events.empty() ? "-" : events);
            }
            if (t < kWindow + kGap) return;
            if (++g_roll < g_rolls) {
                g_t = now;
                g_rollSent = false;
                return;
            }
            EndPhase(now);
            if (++g_phase < g_phases) return StartPhase(now);
            if (!g_anyRoll)
                return Finish("SKIP", "no roll move state seen (needs open ground; check the move names above and the "
                                      "evade key)");
            return Finish(g_problems.empty() ? "PASS" : "FAIL",
                          std::format("{} rolls performed over {} phases{}", g_totalPerformed, g_phases,
                                      g_problems.empty() ? "; every roll sound came with every roll" : g_problems));
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_soundtest";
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
    if (const char* s = std::strstr(buf, "rolls=")) {
        int n = std::atoi(s + 6);
        if (n >= 2 && n <= 32) g_rolls = n;
    }
    if (const char* s = std::strstr(buf, "fps=")) {
        s += 4;
        int n = 0;
        while (n < kMaxPhases && *s && (std::isdigit(static_cast<unsigned char>(*s)) || *s == '.')) {
            char* end = nullptr;
            double v = std::strtod(s, &end);
            if (end == s) break;
            g_caps[n++] = v < 0 ? 0 : v;
            s = end;
            if (*s != ',') break;
            ++s;
        }
        if (n) g_phases = n;
    }
    if (const char* s = std::strstr(buf, "rollkey=")) g_rollKey = static_cast<int>(std::strtol(s + 8, nullptr, 0));
    if (const char* s = std::strstr(buf, "forwardkey=")) g_fwdKey = static_cast<int>(std::strtol(s + 11, nullptr, 0));
    audio::SetPostListener(&OnPost);
    audio::HookSoundTriggers(&OnTrigger);
    fixes::framelimiter::AddTickListener(&OnTick);
    std::string caps;
    for (int i = 0; i < g_phases; ++i) caps += (i ? ", " : "") + CapName(g_caps[i]);
    logger::Info("SoundTest: probe on, {} rolls per phase at {}", g_rolls, caps);
}
}  // namespace soundtest
