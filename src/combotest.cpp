// Key combo modifier test probe (see combotest.h).
//
// The keys are sent with input::Send like a real keyboard, on the game thread at the start of a frame, so they take the
// game's normal raw input path through DS2Fix's key combo filter. The probe's own key filter is added after that one
// (when the check starts, long after keycombos installed its filter), so it sees exactly the key events the game gets:
// rewritten (combo key -> spare key, a tap's release -> the modifier's press), hidden ones (VKey 0xFF) left out, and
// the presses / releases DS2Fix sends itself.

#include "combotest.h"

#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keycombos.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace combotest {
namespace {
namespace kc = fixes::keycombos;

enum What : uint8_t { kMod, kSpare, kKey, kOther, kWhatCount };
const char* const kWhatText[] = {"modifier (its own action)", "spare key (the combo's action)", "combo key as itself",
                                 "other key"};

struct Event {
    double t;
    uint8_t what;
    bool up;
};

// Filled by the observer filter (raw input thread), read by the check (game thread).
SRWLOCK g_lock = SRWLOCK_INIT;
Event g_events[256];
int g_eventCount = 0;
bool g_observing = false;

int g_mod = 1;  // 1 Shift, 2 Ctrl, 3 Alt
int g_key = 'J', g_other = 'K', g_spare = 0;
const char* const kModText[] = {"", "Shift", "Ctrl", "Alt"};

int ModOfKey(const RAWKEYBOARD& k) {
    switch (k.VKey) {
        case VK_SHIFT: return (k.Flags & RI_KEY_E0) ? 0 : 1;  // E0 Shift: the fake one around extended keys
        case VK_LSHIFT: case VK_RSHIFT: return 1;
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return 2;
        case VK_MENU: case VK_LMENU: case VK_RMENU: return 3;
        default: return 0;
    }
}

void Observe(RAWKEYBOARD& k) {
    if (k.VKey == 0 || k.VKey >= 0xFF) return;  // hidden by a filter before us
    int what = -1;
    if (ModOfKey(k) == g_mod) what = kMod;
    else if (k.VKey == g_spare) what = kSpare;
    else if (k.VKey == g_key) what = kKey;
    else if (k.VKey == g_other) what = kOther;
    if (what < 0) return;
    AcquireSRWLockExclusive(&g_lock);
    if (g_observing && g_eventCount < 256)
        g_events[g_eventCount++] = {timing::Seconds(), static_cast<uint8_t>(what), (k.Flags & RI_KEY_BREAK) != 0};
    ReleaseSRWLockExclusive(&g_lock);
}

bool SendKey(int vk, bool up) {
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    return input::Send(in);
}

int ModVk() { return g_mod == 1 ? VK_LSHIFT : g_mod == 2 ? VK_LCONTROL : VK_LMENU; }

std::string KeyText(int vk) {
    std::wstring w = config::KeyName(vk);
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

// ---- sequences
enum Seq { kTap, kCombo, kHold, kOtherKey, kSeqCount };
const char* const kSeqText[] = {"tap", "combo", "hold", "other"};

struct Act {
    double at;  // seconds after the sequence's start
    int vk;
    bool up;
    double sent;  // when it was really sent (relative to the start)
};

int Script(Seq q, double hold, Act* a) {
    int m = ModVk();
    int n = 0;
    auto add = [&](double at, int vk, bool up) { a[n++] = {at, vk, up, -1}; };
    switch (q) {
        case kTap: add(0, m, false); add(0.06, m, true); break;
        case kCombo: add(0, m, false); add(0.05, g_key, false); add(0.13, g_key, true); add(0.18, m, true); break;
        case kHold: add(0, m, false); add(hold + 0.3, m, true); break;
        case kOtherKey: add(0, m, false); add(0.05, g_other, false); add(0.10, g_other, true); add(0.15, m, true); break;
        default: break;
    }
    return n;
}

constexpr double kSettle = 0.5;  // after a sequence's last key: DS2Fix's delayed tap release, then a gap

// ---- the check (game thread, start of each frame)
enum class Step { WaitGameplay, Begin, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)
int g_mode = 1;  // keycombologic::Mode: 1 Wait (first), 0 Instant
int g_seq = 0;
Act g_acts[8];
int g_actCount = 0, g_actNext = 0;
double g_t0 = 0, g_waitUntil = 0;
int g_fails = 0, g_checks = 0;
bool g_sendFailed = false;
bool g_evaluated = true;
std::string g_failed;

void Finish(const char* verdict, const std::string& why) {
    for (int vk : {ModVk(), g_key, g_other}) SendKey(vk, true);  // nothing stays held
    AcquireSRWLockExclusive(&g_lock);
    g_observing = false;
    ReleaseSRWLockExclusive(&g_lock);
    kc::TestEnd();
    logger::Info("ComboTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Check(bool ok, const char* what) {
    ++g_checks;
    logger::Info("ComboTest:   {} {}", ok ? "ok  " : "FAIL", what);
    if (ok) return;
    ++g_fails;
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s%s/%s: %s", g_failed.empty() ? "" : "; ", g_mode ? "Wait" : "Instant",
                  kSeqText[g_seq], what);
    g_failed += buf;
}

void Evaluate(double hold) {
    Event ev[256];
    int n;
    AcquireSRWLockExclusive(&g_lock);
    n = g_eventCount;
    std::memcpy(ev, g_events, sizeof(Event) * n);
    g_eventCount = 0;
    ReleaseSRWLockExclusive(&g_lock);
    const char* mode = g_mode ? "Wait" : "Instant";
    std::string sent;
    for (int i = 0; i < g_actCount; ++i) {
        char b[64];
        std::snprintf(b, sizeof b, "%s%s %s +%.3f", i ? ", " : "", KeyText(g_acts[i].vk).c_str(),
                      g_acts[i].up ? "up" : "down", g_acts[i].sent);
        sent += b;
    }
    logger::Info("ComboTest: {} / {}: sent {}", mode, kSeqText[g_seq], sent);
    int presses[kWhatCount] = {}, releases[kWhatCount] = {};
    double firstPress[kWhatCount] = {-1, -1, -1, -1};
    for (int i = 0; i < n; ++i) {
        double t = ev[i].t - g_t0;
        logger::Info("ComboTest:   +{:.3f} s game got {} {}", t, kWhatText[ev[i].what], ev[i].up ? "release" : "press");
        if (ev[i].up) {
            ++releases[ev[i].what];
        } else {
            if (!presses[ev[i].what]) firstPress[ev[i].what] = t;
            ++presses[ev[i].what];
        }
    }
    // Send times of the sequence's keys: the modifier's release, the other key's press.
    double modUp = g_acts[g_actCount - 1].sent, keyDown = g_actCount > 1 ? g_acts[1].sent : 0;
    double modPress = firstPress[kMod];
    bool modOnce = presses[kMod] == 1 && releases[kMod] == 1;
    constexpr double kAtOnce = 0.05, kEps = 0.002;
    if (g_mode == 0) {  // Instant
        Check(modOnce && modPress <= kAtOnce, "modifier pressed at once and released once");
    } else {
        switch (g_seq) {
            case kTap:
                Check(modOnce && modPress >= modUp - kEps, "modifier pressed at the release (a tap), released once");
                break;
            case kCombo:
                Check(presses[kMod] == 0 && releases[kMod] == 0, "modifier never reaches the game");
                break;
            case kHold:
                Check(modOnce && modPress >= hold - kEps && modPress <= hold + 0.1 && modPress < modUp,
                      "modifier pressed at the hold time while still held, released once");
                break;
            case kOtherKey:
                Check(modOnce && modPress >= keyDown - kEps && modPress <= keyDown + kAtOnce,
                      "modifier pressed right after the other key, released once");
                break;
            default: break;
        }
    }
    if (g_seq == kCombo)
        Check(presses[kSpare] == 1 && releases[kSpare] == 1 && presses[kKey] == 0 && releases[kKey] == 0,
              "the combo's spare key pressed and released once, the combo key never as itself");
    else
        Check(presses[kSpare] == 0 && releases[kSpare] == 0, "no combo");
    if (g_seq == kOtherKey) Check(presses[kOther] == 1 && releases[kOther] == 1, "the other key reaches the game as itself");
}

bool CanSend() { return input::IsGameActive() && !input::Blocked() && !kc::PromptOpen(); }

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && CanSend(), now, 30, 2.0 + g_delay)) return;
            g_step = Step::Begin;
            [[fallthrough]];
        case Step::Begin: {
            g_spare = kc::TestBegin(g_mod, g_key);
            if (!g_spare) {
                logger::Info("ComboTest: RESULT SKIP no free spare key (F13-F24) for the test combo");
                g_step = Step::Done;
                return;
            }
            input::AddKeyFilter(Observe);  // after keycombos' filter: sees what the game gets
            AcquireSRWLockExclusive(&g_lock);
            g_observing = true;
            g_eventCount = 0;
            ReleaseSRWLockExclusive(&g_lock);
            logger::Info("ComboTest: combo {} + {} on spare key {:#x}, other key {}, Wait hold time {} ms",
                         kModText[g_mod], KeyText(g_key), g_spare, KeyText(g_other), kc::HoldMs());
            g_mode = 1;
            g_seq = -1;
            g_evaluated = true;
            g_actCount = g_actNext = 0;
            g_waitUntil = now;
            g_step = Step::Run;
            return;
        }
        case Step::Run: {
            double hold = kc::HoldMs() / 1000.0;
            if (g_actNext < g_actCount) {  // sequence running: send what is due
                for (; g_actNext < g_actCount && now - g_t0 >= g_acts[g_actNext].at; ++g_actNext) {
                    g_acts[g_actNext].sent = timing::Seconds() - g_t0;
                    if (!SendKey(g_acts[g_actNext].vk, g_acts[g_actNext].up)) g_sendFailed = true;
                }
                if (g_actNext == g_actCount) g_waitUntil = now + kSettle;
                return;
            }
            if (now < g_waitUntil) return;
            if (!g_evaluated) {  // a sequence just settled
                g_evaluated = true;
                if (g_sendFailed) return Finish("SKIP", "input could not be sent (game window not active?)");
                Evaluate(hold);
            }
            int seq = g_seq + 1, mode = g_mode;
            if (seq == kSeqCount) {
                if (g_mode == 0) {
                    char why[64];
                    std::snprintf(why, sizeof why, "%d of %d checks ok", g_checks - g_fails, g_checks);
                    return Finish(g_fails ? "FAIL" : "PASS", g_fails ? std::string(why) + ": " + g_failed : why);
                }
                mode = 0;
                seq = 0;
            }
            if (!CanSend()) {  // focus lost, DS2Fix menu or key prompt open: wait (a long wait ends the check)
                if (now - g_waitUntil > 30.0) return Finish("SKIP", "game window inactive or a menu open for 30 s");
                return;
            }
            g_seq = seq;
            g_mode = mode;
            g_evaluated = false;
            if (g_seq == 0) {
                kc::TestMode(g_mode);
                logger::Info("ComboTest: --- mode {} ---", g_mode ? "Wait" : "Instant");
            }
            AcquireSRWLockExclusive(&g_lock);
            g_eventCount = 0;
            ReleaseSRWLockExclusive(&g_lock);
            g_actCount = Script(static_cast<Seq>(g_seq), hold, g_acts);
            g_actNext = 0;
            g_t0 = timing::Seconds();
            return;
        }
        case Step::Done:
            return;
    }
}

int ParseMod(const char* s) {
    if (!_strnicmp(s, "Shift", 5)) return 1;
    if (!_strnicmp(s, "Ctrl", 4) || !_strnicmp(s, "Control", 7)) return 2;
    if (!_strnicmp(s, "Alt", 3)) return 3;
    return 0;
}

int ParseKeyArg(const char* s) {
    std::wstring w;
    while (*s && !isspace(static_cast<unsigned char>(*s))) w += static_cast<wchar_t>(*s++);
    auto vk = config::ParseKey(w);
    return vk ? *vk : 0;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_combotest";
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
    if (const char* s = std::strstr(buf, "mod="))
        if (int m = ParseMod(s + 4)) g_mod = m;
    if (const char* s = std::strstr(buf, "key="))
        if (int vk = ParseKeyArg(s + 4)) g_key = vk;
    if (const char* s = std::strstr(buf, "other="))
        if (int vk = ParseKeyArg(s + 6)) g_other = vk;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ComboTest: probe on, combo {} + {}, other key {}; starts after 2 s of gameplay", kModText[g_mod],
                 KeyText(g_key), KeyText(g_other));
}
}  // namespace combotest
