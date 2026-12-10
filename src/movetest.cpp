// Smooth keyboard movement test probe (see movetest.h).
//
// The samples come from fixes::keymove's recorder: every read of the player's keyboard move stick, with the keys'
// vector and the vector sent on. Keys are sent with input::Send like a real keyboard, from the frame tick on the game
// thread, so the game sees them through its normal raw input path.

#include "movetest.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "fixes/keymove.h"
#include "input.h"
#include "log.h"
#include "smoothmove.h"
#include "timing.h"

namespace movetest {
namespace {
namespace km = fixes::keymove;
using smoothmove::HeadingDeg;
using smoothmove::HeadingDiff;

// GameplayCommandId values (table at 0x1402685F8): GAMEPLAY_UP 0 (forward), GAMEPLAY_DOWN 1, GAMEPLAY_RIGHT 3.
constexpr int kCmdForward = 0, kCmdBack = 1, kCmdRight = 3;
constexpr double kSettle = 1.0, kEnd = 4.3, kLogEvery = 0.05;
constexpr float kSame = 1.0f;      // degrees: "at the keys' direction"
constexpr float kSnapDeg = 135.0f;  // as smoothmove::kSnapDeg

enum Key { kFwd, kRight, kBack, kKeys };
int g_vk[kKeys] = {};
const char* const kKeyName[kKeys] = {"forward", "right", "back"};
bool g_held[kKeys] = {};

struct Event {
    double at;
    Key key;
    bool down;
};
// W, W+D, D, -, W, S (W released as S goes down: the reversal), -.
constexpr Event kScript[] = {{0.0, kFwd, true},  {0.8, kRight, true}, {1.4, kFwd, false}, {2.2, kRight, false},
                             {2.6, kFwd, true},  {3.2, kFwd, false},  {3.2, kBack, true}, {3.8, kBack, false}};
constexpr int kEvents = sizeof kScript / sizeof kScript[0];

int g_pairs = 1;
enum class Step { WaitGameplay, Settle, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)
double g_t = 0;
int g_round = 0, g_next = 0;
std::string g_problems;
float g_turnTotal[2] = {}, g_turnExpected[2] = {};

std::vector<km::Sample> g_samples;  // game thread (recorder and tick)
bool g_recording = false;

void Record(const km::Sample& s) {
    if (g_recording && g_samples.size() < 20000) g_samples.push_back(s);
}

void SendVk(int vk, bool up) {
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void ReleaseAll() {
    for (int k = 0; k < kKeys; ++k)
        if (g_held[k]) {
            SendVk(g_vk[k], true);
            g_held[k] = false;
        }
}

bool SmoothFor(int round) { return round % 2 == 1; }  // game behaviour first, then smoothing, alternating

void Finish(const char* verdict, const std::string& why) {
    ReleaseAll();
    g_recording = false;
    km::SetRecorder(nullptr);
    km::Reload();  // SmoothKeyboard back to the ini value
    logger::Info("MoveTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

float Len(float x, float y) { return std::sqrt(x * x + y * y); }
bool Moving(float x, float y) { return Len(x, y) > 1e-3f; }

std::string Dir(float x, float y) {
    if (!Moving(x, y)) return "none";
    char b[48];
    std::snprintf(b, sizeof b, "%+5.1f deg |%.2f|", HeadingDeg(x, y), Len(x, y));
    return b;
}

void Problem(int round, const char* fmt, double a = 0, double b = 0, double c = 0) {
    char msg[200];
    std::snprintf(msg, sizeof msg, fmt, a, b, c);
    char buf[240];
    std::snprintf(buf, sizeof buf, "; round %d: %s", round + 1, msg);
    g_problems += buf;
}

// Timeline and checks for one round.
void Analyse(int round, bool smooth) {
    const auto& s = g_samples;
    float speed = smoothmove::kTurnDegPerSec;
    logger::Info("MoveTest: round {} ({}): {} reads of the keyboard move stick in {:.2f} s", round + 1,
                 smooth ? "smooth" : "game behaviour", s.size(), s.empty() ? 0.0 : s.back().t - s.front().t);
    if (s.size() < 20) {
        Problem(round, "the player's keyboard move stick was hardly read (%.0f reads)", static_cast<double>(s.size()));
        return;
    }
    double t0 = s.front().t, lastLog = -1;
    for (size_t i = 0; i < s.size(); ++i) {
        bool change = i == 0 || s[i].keyX != s[i - 1].keyX || s[i].keyY != s[i - 1].keyY ||
                      (i + 1 < s.size() && (s[i + 1].keyX != s[i].keyX || s[i + 1].keyY != s[i].keyY));
        if (change || s[i].t - lastLog >= kLogEvery || i + 1 == s.size()) {
            logger::Info("MoveTest:   t={:+.3f}  keys {:<20} sent {}", s[i].t - t0, Dir(s[i].keyX, s[i].keyY),
                         Dir(s[i].sentX, s[i].sentY));
            lastLog = s[i].t;
        }
    }
    int eased = 0, releasedReads = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const auto& c = s[i];
        bool keys = Moving(c.keyX, c.keyY);
        if (!keys) {
            ++releasedReads;
            if (Moving(c.sentX, c.sentY)) Problem(round, "sent a move at t=%+.3f with no key down", c.t - t0);
            continue;
        }
        if (smooth && Moving(c.sentX, c.sentY) &&
            std::fabs(Len(c.sentX, c.sentY) - Len(c.keyX, c.keyY)) > 0.01f * Len(c.keyX, c.keyY))
            Problem(round, "sent length %.2f instead of the keys' %.2f at t=%+.3f", Len(c.sentX, c.sentY),
                    Len(c.keyX, c.keyY), c.t - t0);
        if (!smooth && (c.sentX != c.keyX || c.sentY != c.keyY)) {
            Problem(round, "changed the stick with smoothing off at t=%+.3f", c.t - t0);
            break;
        }
        bool changed = i == 0 || c.keyX != s[i - 1].keyX || c.keyY != s[i - 1].keyY;
        if (!changed) continue;
        bool fromRest = i == 0 || !Moving(s[i - 1].keyX, s[i - 1].keyY);
        float from = fromRest ? 0 : HeadingDeg(s[i - 1].keyX, s[i - 1].keyY);
        float to = HeadingDeg(c.keyX, c.keyY);
        float turn = HeadingDiff(to, from);
        if (fromRest || std::fabs(turn) >= kSnapDeg - 0.01f) {
            if (c.sentX != c.keyX || c.sentY != c.keyY)
                Problem(round, fromRest ? "press from rest not sent at once (t=%+.3f)" : "reversal not sent at once (t=%+.3f)",
                        c.t - t0);
            else
                logger::Info("MoveTest:   {} to {:.0f} deg sent at once (t={:+.3f})",
                             fromRest ? "press from rest" : "reversal", to, c.t - t0);
            continue;
        }
        if (!smooth) continue;
        // An eased turn: sent must stay between `from` and `to`, and reach `to` after |turn| / speed.
        double expected = std::fabs(turn) / speed, took = -1;
        float prevOff = std::fabs(turn) + kSame;
        bool between = true;
        for (size_t j = i; j < s.size() && s[j].keyX == c.keyX && s[j].keyY == c.keyY; ++j) {
            float off = HeadingDiff(to, HeadingDeg(s[j].sentX, s[j].sentY));
            if (std::fabs(off) > prevOff + 0.01f || off * turn < -0.01f) between = false;
            prevOff = std::fabs(off);
            if (std::fabs(off) <= kSame) {
                took = s[j].t - s[i - 1].t;  // from the last read before the keys changed
                break;
            }
        }
        if (took < 0) {
            Problem(round, "the %.0f deg turn at t=%+.3f never reached the keys' direction", turn, c.t - t0);
            continue;
        }
        ++eased;
        g_turnTotal[smooth] += static_cast<float>(took);
        g_turnExpected[smooth] += static_cast<float>(expected);
        logger::Info("MoveTest:   turn {:+.0f} deg at t={:+.3f}: reached in {:.0f} ms (expected {:.0f} ms){}", turn,
                     c.t - t0, took * 1000, expected * 1000, between ? "" : ", NOT always between old and new");
        if (!between) Problem(round, "the %.0f deg turn at t=%+.3f left the old..new range", turn, c.t - t0);
        if (took < 0.5 * expected - 0.02 || took > 1.5 * expected + 0.05)
            Problem(round, "the %.0f deg turn took %.0f ms, expected %.0f ms", turn, took * 1000, expected * 1000);
    }
    if (releasedReads == 0) Problem(round, "no read with all keys released");
    if (smooth && eased < 2) Problem(round, "only %.0f eased turns measured (expected 2)", eased);
}

void StartRound(double now) {
    km::SetSmoothForTest(SmoothFor(g_round));
    g_step = Step::Settle;
    g_t = now;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_step != Step::WaitGameplay && !fixes::gamestate::InGameplay()) return Finish("SKIP", "left gameplay");
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay(), now, 30, 2.0 + g_delay)) return;
            g_vk[kFwd] = fixes::keybinds::BoundKey(kCmdForward);
            g_vk[kRight] = fixes::keybinds::BoundKey(kCmdRight);
            g_vk[kBack] = fixes::keybinds::BoundKey(kCmdBack);
            logger::Info("MoveTest: keys (VK): forward {:#x}, right {:#x}, back {:#x}; turn speed {:.0f} deg/s; {} "
                         "round pairs",
                         g_vk[kFwd], g_vk[kRight], g_vk[kBack], smoothmove::kTurnDegPerSec, g_pairs);
            if (!km::Hooked()) return Finish("SKIP", "the keyboard move stick isn't hooked (see KeyMove: lines)");
            for (int k = 0; k < kKeys; ++k)
                if (g_vk[k] < 8)  // none, or a mouse button
                    return Finish("SKIP", std::string("no keyboard key bound to move ") + kKeyName[k]);
            km::SetRecorder(&Record);
            g_round = 0;
            StartRound(now);
            return;
        case Step::Settle:
            if (now - g_t < kSettle) return;
            g_samples.clear();
            g_recording = true;
            g_step = Step::Run;
            g_t = now;
            g_next = 0;
            return;
        case Step::Run: {
            double t = now - g_t;
            while (g_next < kEvents && t >= kScript[g_next].at) {
                const Event& e = kScript[g_next++];
                SendVk(g_vk[e.key], !e.down);
                g_held[e.key] = e.down;
            }
            if (t < kEnd) return;
            g_recording = false;
            ReleaseAll();
            Analyse(g_round, SmoothFor(g_round));
            if (++g_round < 2 * g_pairs) return StartRound(now);
            char sum[200];
            std::snprintf(sum, sizeof sum,
                          "turn speed %.0f deg/s; eased turns took %.0f ms in all (expected %.0f ms)", smoothmove::kTurnDegPerSec,
                          g_turnTotal[1] * 1000, g_turnExpected[1] * 1000);
            return Finish(g_problems.empty() ? "PASS" : "FAIL", sum + g_problems);
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_movetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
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
    if (const char* s = std::strstr(buf, "rounds=")) {
        int n = std::atoi(s + 7);
        if (n >= 1 && n <= 3) g_pairs = n;
    }
    g_samples.reserve(4096);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("MoveTest: probe on, {} round pairs (game behaviour / smooth)", g_pairs);
}
}  // namespace movetest
