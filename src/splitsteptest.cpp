// Middle-click split footstep probe (see splitsteptest.h).

#include "splitsteptest.h"

#include <windows.h>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "arenalogic.h"
#include "fixes/arena.h"
#include "fixes/audio.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "fixes/keymove.h"
#include "fixes/splitstore.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace splitsteptest {
namespace {
namespace gs = fixes::gearscroll;
namespace audio = fixes::audio;

constexpr int kCmdForward = 0, kCmdBack = 1;
constexpr int kMaxTries = 20;
int g_triesPer = 5;
double g_delay = 0;
bool g_startStill = true;

// ---- shared with the posting thread / trigger hook (under g_lock)
SRWLOCK g_lock = SRWLOCK_INIT;
bool g_open = false;        // counting (window)
bool g_watchOwners = false;  // collecting trigger owners (from the split on)
int g_steps = 0, g_youTrig = 0, g_otherTrig = 0;
std::string g_stepNames;
constexpr int kMaxOwners = 6;
uintptr_t g_owners[kMaxOwners] = {};
int g_ownerHits[kMaxOwners] = {};  // in the window
uintptr_t g_you = 0;

bool Steppy(const char* name) {
    char low[64];
    size_t i = 0;
    for (; name[i] && i < sizeof low - 1; ++i) low[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    low[i] = 0;
    return std::strstr(low, "foot") || std::strstr(low, "step") || std::strstr(low, "walk") ||
           std::strstr(low, "run") || std::strstr(low, "jog");
}

uintptr_t SoundOwner(void* comp) {
    if (!comp) return 0;
    __try {
        auto* a = *reinterpret_cast<char* const*>(static_cast<char*>(comp) + 0x18);
        return a ? *reinterpret_cast<const uintptr_t*>(a + 0x18) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void OnPost(const char* name, uint32_t) {
    if (!name || !Steppy(name)) return;
    AcquireSRWLockExclusive(&g_lock);
    if (g_open) {
        ++g_steps;
        if (g_stepNames.size() < 200 && g_stepNames.find(name) == std::string::npos)
            g_stepNames += std::format("{}{}", g_stepNames.empty() ? "" : ", ", name);
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void OnTrigger(int, int result, uintptr_t) {
    if (result == -1) return;
    uintptr_t o = SoundOwner(audio::TriggerComponent());
    AcquireSRWLockExclusive(&g_lock);
    if (g_watchOwners && o) {
        bool you = o == g_you;
        if (g_open) ++(you ? g_youTrig : g_otherTrig);
        if (!you)
            for (int i = 0; i < kMaxOwners; ++i)
                if (g_owners[i] == o || !g_owners[i]) {
                    g_owners[i] = o;
                    if (g_open) ++g_ownerHits[i];
                    break;
                }
    }
    ReleaseSRWLockExclusive(&g_lock);
}

// ---- game thread
void SendVk(int vk, bool up) {
    INPUT in{};
    if (vk == VK_MBUTTON) {
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN;
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}
void Wheel(int notches) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(notches * WHEEL_DELTA);
    input::Send(in);
}

enum class Kind { Run, Stand, Control };
struct Try {
    Kind kind;
    bool still;
    bool back;
    // results
    bool split = false;
    double delayMs = -1;
    int steps = 0, you = 0, other = 0;
    bool moved = false;
    float maxMove = 0;
    std::string names, owners;
};
Try g_tries[kMaxTries];
int g_nTries = 0, g_cur = 0;

enum class Step { WaitGameplay, Select, Rejoin0, Prep, Run, WaitSplit, Hold, Gap, Window, Rejoin, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_t = 0;  // step start
double g_clickT = 0, g_splitT = 0;
int g_fwd = 0, g_back = 0, g_moveKey = 0;
int g_splits0 = 0, g_taps = 0;
double g_mbUpT = -1;
arenalogic::Vec3 g_pos0[kMaxOwners];
bool g_has0[kMaxOwners] = {};

void Go(Step s, double now) {
    g_step = s;
    g_t = now;
    g_taps = 0;
}
void Click(double now) {
    SendVk(VK_MBUTTON, false);
    g_mbUpT = now + 0.3;
}
void ReleaseKeys() {
    if (g_moveKey) SendVk(g_moveKey, true);
    g_moveKey = 0;
    if (g_mbUpT >= 0) SendVk(VK_MBUTTON, true);
    g_mbUpT = -1;
}

const char* KindName(const Try& t) {
    return t.kind == Kind::Stand ? "from standing" : t.kind == Kind::Control ? "control: run and stop, no split"
                                                   : t.back                  ? "running Back"
                                                                             : "running Forward";
}

void Finish(const char* verdict, const std::string& why) {
    ReleaseKeys();
    AcquireSRWLockExclusive(&g_lock);
    g_open = g_watchOwners = false;
    ReleaseSRWLockExclusive(&g_lock);
    audio::SetPostListener(nullptr);
    audio::HookSoundTriggers(nullptr);
    gs::SetSplitStill(g_startStill);
    logger::Info("SplitStepTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Conclude() {
    int offN = 0, offFeet = 0, onN = 0, onFeet = 0, noSplit = 0;
    std::string delays;
    for (int i = 0; i < g_nTries; ++i) {
        const Try& t = g_tries[i];
        if (t.kind == Kind::Control) continue;
        if (!t.split) {
            ++noSplit;
            continue;
        }
        bool feet = t.steps > 0 || t.other > 0;
        if (t.still) {
            ++onN;
            onFeet += feet;
            delays += std::format("{}{:.0f}", delays.empty() ? "" : "/", t.delayMs);
        } else {
            ++offN;
            offFeet += feet;
        }
    }
    std::string sum = std::format("off: footsteps after the split in {} of {} tries; on: {} of {}; on split delays {} ms; "
                                  "{} tries without a split",
                                  offFeet, offN, onFeet, onN, delays.empty() ? "-" : delays, noSplit);
    if (offN == 0 || onN == 0) return Finish("SKIP", "too few splits: " + sum);
    if (offFeet == 0) return Finish("SKIP", "not reproduced (no footsteps after an off split): " + sum);
    if (offFeet == offN && onFeet == 0) return Finish("PASS", sum);
    Finish("FAIL", sum);
}

void LogTry(const Try& t, int n) {
    logger::Info("SplitStepTest: try {} (stop first {}, {}): {}; window 3 s: step-like events {} [{}]; triggers you {}, "
                 "others {} [{}]; other bodies {} (max {:.0f} units over the window)",
                 n + 1, t.still ? "on" : "off", KindName(t),
                 t.kind == Kind::Control ? std::string("no split")
                 : t.split               ? std::format("split after {:.0f} ms", t.delayMs)
                                         : std::string("NO SPLIT"),
                 t.steps, t.names.empty() ? "-" : t.names, t.you, t.other, t.owners.empty() ? "-" : t.owners,
                 t.moved ? "MOVED" : "still", t.maxMove);
}

void OpenWindow() {
    AcquireSRWLockExclusive(&g_lock);
    g_steps = g_youTrig = g_otherTrig = 0;
    g_stepNames.clear();
    for (int i = 0; i < kMaxOwners; ++i) g_ownerHits[i] = 0;
    uintptr_t owners[kMaxOwners];
    for (int i = 0; i < kMaxOwners; ++i) owners[i] = g_owners[i];
    g_open = true;
    ReleaseSRWLockExclusive(&g_lock);
    for (int i = 0; i < kMaxOwners; ++i)
        g_has0[i] = owners[i] && fixes::arena::TestPosition(reinterpret_cast<void*>(owners[i]), &g_pos0[i]);
}

void CloseWindow(Try& t) {
    AcquireSRWLockExclusive(&g_lock);
    g_open = false;
    t.steps = g_steps;
    t.you = g_youTrig;
    t.other = g_otherTrig;
    t.names = g_stepNames;
    uintptr_t owners[kMaxOwners];
    int hits[kMaxOwners];
    for (int i = 0; i < kMaxOwners; ++i) {
        owners[i] = g_owners[i];
        hits[i] = g_ownerHits[i];
    }
    g_watchOwners = false;
    for (int i = 0; i < kMaxOwners; ++i) g_owners[i] = 0;
    ReleaseSRWLockExclusive(&g_lock);
    // Positions only while still split (the souls are freed on a rejoin).
    for (int i = 0; i < kMaxOwners && owners[i]; ++i) {
        arenalogic::Vec3 p{};
        std::string mv = "-";
        if (gs::SplitNow() && g_has0[i] && fixes::arena::TestPosition(reinterpret_cast<void*>(owners[i]), &p)) {
            float d = std::sqrt((p.x - g_pos0[i].x) * (p.x - g_pos0[i].x) + (p.y - g_pos0[i].y) * (p.y - g_pos0[i].y) +
                                (p.z - g_pos0[i].z) * (p.z - g_pos0[i].z));
            if (d > t.maxMove) t.maxMove = d;
            if (d > 30) t.moved = true;
            mv = std::format("{:.0f}", d);
        }
        t.owners += std::format("{}{:#x} x{} moved {}", t.owners.empty() ? "" : ", ", owners[i], hits[i], mv);
    }
}

void StartTry(double now) {
    if (g_cur >= g_nTries) return Conclude();
    Try& t = g_tries[g_cur];
    gs::SetSplitStill(t.still);
    Go(Step::Prep, now);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_mbUpT >= 0 && now >= g_mbUpT) {
        SendVk(VK_MBUTTON, true);
        g_mbUpT = -1;
    }
    if (g_step == Step::WaitGameplay) {
        if (!g_steady.Update(fixes::gamestate::InGameplay(), now, 30, 2.0 + g_delay)) return;
        g_fwd = fixes::keybinds::BoundKey(kCmdForward);
        g_back = fixes::keybinds::BoundKey(kCmdBack);
        logger::Info("SplitStepTest: start: Forward key {:#x}, Back key {:#x}, stop first {} at the start", g_fwd, g_back,
                     g_startStill ? "on" : "off");
        if (!g_fwd || !g_back) return Finish("SKIP", "no keyboard key bound to Forward / Back");
        return Go(Step::Select, now);
    }
    if (!fixes::gamestate::InGameplay()) return Finish("SKIP", "left gameplay");
    double dt = now - g_t;
    int splits = fixes::splitstore::Splits();
    switch (g_step) {
        case Step::Select:
            if (gs::InstantSelected()) {
                if (gs::SplitNow()) {
                    if (dt < 1.0) return;
                    Click(now);
                    logger::Info("SplitStepTest: split at the start: middle click to rejoin");
                    return Go(Step::Rejoin0, now);
                }
                logger::Info("SplitStepTest: Soul Splitter selected, body {}", gs::Owner());
                return StartTry(now);
            }
            if (dt < 0.5) return;
            if (++g_taps > 8) return Finish("SKIP", "the wheel never reached Soul Splitter (8 notches; gear=soulsplitter?)");
            Wheel(1);
            g_t = now;
            return;
        case Step::Rejoin0:
            if (dt < 2.5) return;
            return Go(Step::Select, now);
        case Step::Prep: {
            if (dt < 1.0) return;
            Try& t = g_tries[g_cur];
            if (t.kind != Kind::Stand) {
                g_moveKey = t.back ? g_back : g_fwd;
                SendVk(g_moveKey, false);
            }
            return Go(Step::Run, now);
        }
        case Step::Run: {
            if (dt < 1.5) return;
            Try& t = g_tries[g_cur];
            g_splits0 = splits;
            AcquireSRWLockExclusive(&g_lock);
            g_you = reinterpret_cast<uintptr_t>(gs::Owner());
            for (int i = 0; i < kMaxOwners; ++i) g_owners[i] = 0;
            ReleaseSRWLockExclusive(&g_lock);
            g_clickT = now;
            if (t.kind == Kind::Control) {
                g_splitT = now;
                AcquireSRWLockExclusive(&g_lock);
                g_watchOwners = true;
                ReleaseSRWLockExclusive(&g_lock);
                return Go(Step::Hold, now);
            }
            Click(now);
            return Go(Step::WaitSplit, now);
        }
        case Step::WaitSplit: {
            Try& t = g_tries[g_cur];
            if (splits > g_splits0) {
                t.split = true;
                g_splitT = now;
                t.delayMs = (now - g_clickT) * 1000.0;
                AcquireSRWLockExclusive(&g_lock);
                g_you = reinterpret_cast<uintptr_t>(gs::Owner());
                g_watchOwners = true;
                ReleaseSRWLockExclusive(&g_lock);
                return Go(Step::Hold, now);
            }
            if (dt < 2.0) return;
            ReleaseKeys();
            LogTry(t, g_cur);
            ++g_cur;
            return StartTry(now);
        }
        case Step::Hold:
            if (now - g_splitT < 0.15) return;
            // The body in control after the split (it may change in the split frame).
            AcquireSRWLockExclusive(&g_lock);
            g_you = reinterpret_cast<uintptr_t>(gs::Owner());
            ReleaseSRWLockExclusive(&g_lock);
            if (now - g_splitT < 1.0) return;
            if (g_moveKey) SendVk(g_moveKey, true);
            g_moveKey = 0;
            return Go(Step::Gap, now);
        case Step::Gap:
            if (now - g_splitT < 2.0) return;
            OpenWindow();
            return Go(Step::Window, now);
        case Step::Window: {
            if (now - g_splitT < 5.0) return;
            Try& t = g_tries[g_cur];
            CloseWindow(t);
            LogTry(t, g_cur);
            if (t.kind == Kind::Control || !gs::SplitNow()) {
                ++g_cur;
                return StartTry(now);
            }
            Click(now);
            return Go(Step::Rejoin, now);
        }
        case Step::Rejoin:
            if (dt < 2.5) return;
            if (gs::SplitNow()) {
                if (++g_taps > 3) return Finish("SKIP", "could not rejoin");
                Click(now);
                g_t = now;
                return;
            }
            ++g_cur;
            return StartTry(now);
        default:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_splitsteptest";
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
    if (const char* s = std::strstr(buf, "tries=")) {
        int n = std::atoi(s + 6);
        if (n >= 1 && n <= 8) g_triesPer = n;
    }
    if (!fixes::keymove::Hooked()) {
        logger::Write("SplitStepTest: RESULT SKIP the keyboard move stick isn't hooked");
        return;
    }
    g_startStill = gs::SplitStill();
    // Off / on by turns, Forward / Back by pairs; then from standing (on) and the control run.
    for (int i = 0; i < 2 * g_triesPer; ++i) g_tries[g_nTries++] = {Kind::Run, i % 2 == 1, (i / 2) % 2 == 1};
    g_tries[g_nTries++] = {Kind::Stand, true, false};
    g_tries[g_nTries++] = {Kind::Control, true, true};
    audio::SetPostListener(&OnPost);
    audio::HookSoundTriggers(&OnTrigger);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("SplitStepTest: probe on, {} tries (stop first off / on by turns, then standing and a control run)",
                 g_nTries);
}
}  // namespace splitsteptest
