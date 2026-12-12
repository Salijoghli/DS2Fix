#include "videokeystest.h"

#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace videokeystest {
namespace {
namespace cs = fixes::cutsceneskip;

struct Key {
    std::string name;
    bool onPrompt = false;  // ~: pressed while the prompt is up
};
struct Round {
    std::string mode;  // on, old, vanilla
    std::vector<Key> keys;
};
std::vector<Round> g_rounds;

enum class Step { WaitVideo, Start, WaitHidden, Held, Watch, CloseMenu, Done };
Step g_step = Step::WaitVideo;
size_t g_round = 0, g_key = 0;
double g_t = 0;
bool g_sawShown = false, g_sawPaused = false;
int g_fails = 0, g_checks = 0;
int g_downVk = 0;
WORD g_downPad = 0;
bool g_downClick = false;

constexpr double kHold = 0.15, kWatch = 1.5;

bool PauseMenuUp() {
    return std::strstr(fixes::gamestate::ActiveWindowName(), "pausemenu") != nullptr ||
           std::strncmp(fixes::gamestate::Reason(), "paused", 6) == 0;
}

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void SendClick(bool up) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN;
    input::Send(in);
}

void Pad(WORD buttons) {
    XINPUT_GAMEPAD g{};
    g.wButtons = buttons;
    input::SetFakePad(&g);
}

void Down(const std::string& k) {
    g_downVk = 0;
    g_downPad = 0;
    g_downClick = false;
    if (k == "esc") g_downVk = VK_ESCAPE;
    else if (k == "w") g_downVk = 'W';
    else if (k == "enter") g_downVk = VK_RETURN;
    else if (k == "space") g_downVk = VK_SPACE;
    else if (k == "click") g_downClick = true;
    else if (k == "pada") g_downPad = XINPUT_GAMEPAD_A;
    else if (k == "padb") g_downPad = XINPUT_GAMEPAD_B;
    else if (k == "padstart") g_downPad = XINPUT_GAMEPAD_START;
    if (g_downVk) SendVk(g_downVk, false);
    if (g_downClick) SendClick(false);
    if (g_downPad) Pad(g_downPad);
}

void Up() {
    if (g_downVk) SendVk(g_downVk, true);
    if (g_downClick) SendClick(true);
    if (g_downPad) Pad(0);
    g_downVk = 0;
    g_downPad = 0;
    g_downClick = false;
}

int ModeNum(const std::string& m) { return m == "old" ? 1 : m == "vanilla" ? 2 : 0; }

const Round& Cur() { return g_rounds[g_round]; }

bool Playing() { return cs::VideoNow().active; }

// The expected result of a key in DS2Fix's mode; nullptr = no check.
const char* Expect(const Key& k) {
    if (k.name == "space" || k.name == "click") return "skip";
    if (k.onPrompt && (k.name == "enter" || k.name == "padb")) return "skip";
    if (k.name == "esc" || k.name == "w" || k.name == "enter" || k.name == "pada" || k.name == "padstart") return "prompt";
    return nullptr;
}

int g_modeBefore = 0;  // the video keys switch at launch, put back at the end

void Finish(const char* why) {
    g_step = Step::Done;
    cs::SetVideoTestMode(g_modeBefore);
    cs::SetVideoDryRun(false);
    logger::Info("VideoKeysTest: RESULT {} {} of {} DS2Fix-mode key check(s) failed{}",
                 g_checks == 0 ? "SKIP" : g_fails ? "FAIL" : "PASS", g_fails, g_checks, why);
}

void SetPhase() {
    const auto& m = Cur().mode;
    bool real = m == "real" || m == "gamereal";
    cs::SetVideoTestMode(m == "gamereal" ? 2 : ModeNum(m == "real" ? "on" : m));
    cs::SetVideoDryRun(!real);
    logger::Info("VideoKeysTest: phase {} ({}{})", g_round + 1, m, real ? ": skips for real" : ", dry run");
}

void NextKey(double now) {
    ++g_key;
    while (g_round < g_rounds.size() && g_key >= Cur().keys.size()) {
        ++g_round;
        g_key = 0;
        if (g_round < g_rounds.size()) SetPhase();
    }
    if (g_round >= g_rounds.size()) return Finish("");
    g_step = Step::WaitHidden;
    g_t = now;
}

unsigned g_skipsBefore = 0;

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    auto v = cs::VideoNow();
    switch (g_step) {
    case Step::WaitVideo:
        if (!v.active) return;
        logger::Info("VideoKeysTest: video seen at {:.1f} s", v.time);
        SetPhase();
        g_step = Step::Start;
        return;
    case Step::Start:
        if (!Playing()) return Finish(": the video ended before the keys");
        if (v.time < 4.0f) return;
        g_step = Step::WaitHidden;
        g_t = now;
        return;
    case Step::WaitHidden: {
        if (!Playing()) return Finish(": the video ended");
        const Key& k = Cur().keys[g_key];
        bool ready = k.onPrompt ? v.shown : !v.shown;
        if (!ready && !k.onPrompt && now - g_t > 0.2) cs::HideVideoPrompt();
        if (!ready && now - g_t < 3.0) return;
        if (!ready)
            logger::Info("VideoKeysTest: {} {}: the prompt is still {} after 3 s; pressed anyway", Cur().mode, k.name,
                         v.shown ? "up" : "down");
        Down(k.name);
        g_sawShown = false;
        g_sawPaused = false;
        g_skipsBefore = v.skips;
        g_step = Step::Held;
        g_t = now;
        return;
    }
    case Step::Held:
        if (v.shown) g_sawShown = true;
        if (PauseMenuUp()) g_sawPaused = true;
        if (now - g_t < kHold) return;
        Up();
        g_step = Step::Watch;
        logger::Info("VideoKeysTest: SHOT p{}_{}_{}{}", g_round + 1, Cur().mode, Cur().keys[g_key].onPrompt ? "on_" : "",
                     Cur().keys[g_key].name);
        return;
    case Step::Watch: {
        if (v.shown) g_sawShown = true;
        if (PauseMenuUp()) g_sawPaused = true;
        if (now - g_t < kHold + kWatch && Playing()) return;  // a video that ended: at once (close tests)
        const Key& k = Cur().keys[g_key];
        bool ended = !Playing();
        bool skipped = ended || v.skips != g_skipsBefore;
        std::string what = ended                  ? "video ENDED (skipped)"
                           : skipped              ? std::string("SKIP (") + v.lastSkip + ")"
                           : g_sawShown           ? "prompt shown, no skip"
                                                  : "no prompt, no skip";
        if (g_sawPaused) what += ", PAUSE MENU opened";
        const char* exp = Cur().mode != "vanilla" ? Expect(k) : nullptr;
        const char* verdict = "";
        if (exp) {
            ++g_checks;
            bool ok = std::strcmp(exp, "skip") == 0 ? skipped : (g_sawShown && !skipped && !g_sawPaused);
            if (!ok) ++g_fails;
            verdict = ok ? " -> ok" : " -> WRONG";
        }
        logger::Info("VideoKeysTest: {} {}{}: {} (window {}, video time {:.1f}){}{}{}", Cur().mode,
                     k.onPrompt ? "~" : "", k.name, what, fixes::gamestate::ActiveWindowName(), v.time,
                     exp ? ", expected " : "", exp ? exp : "", verdict);
        if (g_sawPaused && PauseMenuUp()) {
            Down("esc");
            g_step = Step::CloseMenu;
            g_t = now;
            return;
        }
        if (ended) {
            ++g_key;
            if (g_round + 1 < g_rounds.size() || g_key < Cur().keys.size()) return Finish(": the video ended before the last key");
            return Finish("");
        }
        return NextKey(now);
    }
    case Step::CloseMenu:
        if (now - g_t < kHold) return;
        Up();
        if (now - g_t < 1.5) return;
        logger::Info("VideoKeysTest: pause menu closed with Esc: {}", PauseMenuUp() ? "STILL UP" : "gone");
        return NextKey(now);
    default:
        return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_videokeystest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::string text;
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        char buf[1024]{};
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        text.assign(buf, n);
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    std::string spec = "on:esc,w,~enter;real:space";
    if (auto p = text.find("phases="); p != std::string::npos) {
        auto e = text.find_first_of(" \r\n", p);
        spec = text.substr(p + 7, e == std::string::npos ? std::string::npos : e - p - 7);
    }
    size_t i = 0;
    while (i < spec.size()) {
        size_t e = spec.find(';', i);
        std::string r = spec.substr(i, e == std::string::npos ? std::string::npos : e - i);
        i = e == std::string::npos ? spec.size() : e + 1;
        auto c = r.find(':');
        if (c == std::string::npos) continue;
        Round rd;
        rd.mode = r.substr(0, c);
        size_t j = c + 1;
        while (j < r.size()) {
            size_t k = r.find(',', j);
            std::string key = r.substr(j, k == std::string::npos ? std::string::npos : k - j);
            j = k == std::string::npos ? r.size() : k + 1;
            if (key.empty()) continue;
            Key kk;
            if (key[0] == '~') {
                kk.onPrompt = true;
                key.erase(0, 1);
            }
            kk.name = key;
            rd.keys.push_back(kk);
        }
        g_rounds.push_back(rd);
    }
    if (g_rounds.empty()) return;
    for (auto& r : g_rounds)
        if (r.keys.empty()) return;
    g_modeBefore = cs::VideoTestMode();
    SetPhase();
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("VideoKeysTest: probe on ({} phase(s)): {}", g_rounds.size(), spec);
}
}  // namespace videokeystest
