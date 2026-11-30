// Pause menu flicker probe (see pausetest.h).

#include "pausetest.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "menu/native.h"
#include "timing.h"

namespace pausetest {
namespace {
constexpr int kOpens = 5;
constexpr int kDraws = 10;        // draws logged per opening, from the first one
constexpr int kRows = 7;          // row clips looked at (the vanilla five and DS2Fix's two)
constexpr double kPress = 0.1;    // key held
constexpr double kOpenWait = 5;   // for the list after Esc
constexpr double kDrawWait = 3;   // for the 10 draws
constexpr double kCloseAfter = 0.5, kCloseWait = 4, kGap = 1.5;

enum class Step { Wait, Open, Sample, Close, Gap, Done };

std::atomic<DWORD> g_thread{0};
Step g_step = Step::Wait;
double g_delay = 5;
double g_t = 0;          // when the current step started
double g_gameplayAt = -1;
int g_open = 0;          // openings done (0-based index of the current one)
int g_passed = 0, g_failed = 0;
bool g_down = false;
double g_downAt = 0;
bool g_escSent = false;

struct Row {
    bool exists = false;
    double y = 0, alpha = 0, visible = 0;
    std::string text;
};
struct Sample {
    Row rows[kRows];
    int pending = 0;
};
void* g_root = nullptr;
int g_listRows = 0;
double g_hiddenDraws = 0;
std::vector<Sample> g_samples;

bool PauseUp() {
    return std::strstr(fixes::gamestate::ActiveWindowName(), "pausemenu") != nullptr ||
           std::strncmp(fixes::gamestate::Reason(), "paused", 6) == 0;
}

void SendVk(int vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void PressEsc(double now) {
    SendVk(VK_ESCAPE, false);
    g_down = true;
    g_downAt = now;
}

void Release() {
    if (g_down) SendVk(VK_ESCAPE, true);
    g_down = false;
}

bool Pending(void* root, const std::string& clip) {
    double id = 0;
    return gfx::GetNumber(root, (clip + ".invalidationIntervalID").c_str(), id) && id != 0;
}

Sample Take(void* root) {
    Sample s;
    for (int i = 0; i < kRows; ++i) {
        Row& r = s.rows[i];
        std::string clip = "_root.m_PageMC.m_Renderer" + std::to_string(i + 1);
        r.exists = gfx::GetNumber(root, (clip + "._y").c_str(), r.y);
        if (!r.exists) continue;
        gfx::GetNumber(root, (clip + "._alpha").c_str(), r.alpha);
        gfx::GetNumber(root, (clip + "._visible").c_str(), r.visible);
        gfx::GetString(root, (clip + ".textField.text").c_str(), r.text);
        if (Pending(root, clip)) ++s.pending;
    }
    if (Pending(root, "_root.m_PageMC.m_List")) ++s.pending;
    return s;
}

std::string Describe(const Sample& s) {
    std::string out;
    for (int i = 0; i < kRows; ++i) {
        const Row& r = s.rows[i];
        if (!r.exists) continue;
        out += std::format(" [{}] y {:.1f} a {:.0f} v {:.0f} '{}'", i + 1, r.y, r.alpha, r.visible, r.text);
    }
    return out + std::format(" pending {}", s.pending);
}

bool Placeholder(const std::string& t) { return t.empty() || t == "textField" || t == "Empty"; }

void Verdict(const char* failure) {
    std::string why;
    auto add = [&](const std::string& text) {
        if (!why.empty()) why += "; ";
        why += text;
    };
    if (failure) add(failure);
    if (!g_samples.empty()) {
        const Sample& s0 = g_samples[0];
        for (int i = 0; i < g_listRows && i < kRows; ++i) {
            const Row& r = s0.rows[i];
            if (!r.exists) add(std::format("row {} has no clip", i + 1));
            else if (r.visible == 0 || r.alpha < 99.5 || Placeholder(r.text))
                add(std::format("row {} not ready at the first draw (v {:.0f} a {:.0f} '{}')", i + 1, r.visible,
                                r.alpha, r.text));
        }
        for (size_t d = 1; d < g_samples.size(); ++d)
            for (int i = 0; i < kRows; ++i) {
                const Row& a = g_samples[d - 1].rows[i];
                const Row& b = g_samples[d].rows[i];
                if (!a.exists && !b.exists) continue;
                if (a.visible == 0 && b.visible == 0) continue;  // a row that stays hidden can't flicker
                if (a.exists != b.exists || std::fabs(a.y - b.y) > 0.01 || std::fabs(a.alpha - b.alpha) > 0.01 ||
                    a.visible != b.visible || a.text != b.text)
                    add(std::format("row {} changed at draw {}: y {:.1f}->{:.1f} a {:.0f}->{:.0f} v {:.0f}->{:.0f} "
                                    "'{}'->'{}'",
                                    i + 1, d, a.y, b.y, a.alpha, b.alpha, a.visible, b.visible, a.text, b.text));
            }
    }
    bool ok = why.empty();
    if (ok) ++g_passed;
    else ++g_failed;
    logger::Info("PauseTest: open {}: {} ({} list rows, {} draws logged, {:.0f} draw(s) before the list was set up){}{}",
                 g_open + 1, ok ? "PASS" : "FAIL", g_listRows, g_samples.size(), g_hiddenDraws, ok ? "" : ": ", why);
}

// From menu::native: the pause list was set up and drawn (game thread).
void OnShown(void* root, int rows) {
    if (g_step != Step::Open) return;
    g_root = root;
    g_listRows = rows;
    g_samples.clear();
    g_hiddenDraws = 0;
    gfx::GetNumber(root, "_root.ds2fixHiddenDraws", g_hiddenDraws);
    g_step = Step::Sample;
    g_t = timing::Seconds();
    logger::Info("PauseTest: open {}: pause list set up with {} rows", g_open + 1, rows);
}

// Every UI movie draw (right before it is drawn).
void OnDraw(void* root) {
    if (g_step != Step::Sample || root != g_root || GetCurrentThreadId() != g_thread.load(std::memory_order_relaxed))
        return;
    if (static_cast<int>(g_samples.size()) >= kDraws) return;
    g_samples.push_back(Take(root));
    logger::Info("PauseTest: open {} draw {}:{}", g_open + 1, g_samples.size() - 1, Describe(g_samples.back()));
    if (static_cast<int>(g_samples.size()) == kDraws) {
        Verdict(nullptr);
        g_step = Step::Close;
        g_t = timing::Seconds();
        g_escSent = false;
    }
}

void Next(double now) {
    ++g_open;
    g_root = nullptr;
    if (g_open >= kOpens) {
        g_step = Step::Done;
        logger::Info("PauseTest: RESULT {} {} of {} openings steady", g_failed ? "FAIL" : "PASS", g_passed, kOpens);
        return;
    }
    g_step = Step::Gap;
    g_t = now;
}

void OnTick() {
    g_thread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_down && now - g_downAt >= kPress) Release();
    switch (g_step) {
        case Step::Wait:
            if (!fixes::gamestate::InGameplay()) {
                g_gameplayAt = -1;
                return;
            }
            if (g_gameplayAt < 0) {
                g_gameplayAt = now;
                logger::Info("PauseTest: in gameplay, first opening in {:.0f} s", g_delay);
            }
            if (now - g_gameplayAt < g_delay) return;
            [[fallthrough]];
        case Step::Gap:
            if (g_step == Step::Gap && (now - g_t < kGap || !fixes::gamestate::InGameplay())) return;
            logger::Info("PauseTest: open {}: pressing Esc", g_open + 1);
            PressEsc(now);
            g_step = Step::Open;
            g_t = now;
            return;
        case Step::Open:
            if (now - g_t > kOpenWait) {
                g_samples.clear();
                Verdict("the pause list did not come up within 5 s");
                if (PauseUp()) {
                    g_step = Step::Close;
                    g_t = now;
                    g_escSent = false;
                } else {
                    Next(now);
                }
            }
            return;
        case Step::Sample:
            if (now - g_t > kDrawWait) {
                Verdict(std::format("only {} draws in {:.0f} s", g_samples.size(), kDrawWait).c_str());
                g_step = Step::Close;
                g_t = now;
                g_escSent = false;
            }
            return;
        case Step::Close:
            if (!g_escSent) {
                if (now - g_t < kCloseAfter || g_down) return;
                PressEsc(now);
                g_escSent = true;
                g_t = now;
                return;
            }
            if (!PauseUp() && !g_down) {
                logger::Info("PauseTest: open {}: menu closed after {:.2f} s", g_open + 1, now - g_t);
                Next(now);
            } else if (now - g_t > kCloseWait) {
                logger::Info("PauseTest: open {}: menu still up {:.0f} s after Esc, pressing it again", g_open + 1,
                             kCloseWait);
                g_escSent = false;
                g_t = now - kCloseAfter;
            }
            return;
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_pausetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    const char* s = std::strstr(buf, "delay=");
    if (!s) return;  // a pause menu test mode of menu/native.cpp, not this probe
    DeleteFileW(flag.c_str());
    int n = std::atoi(s + 6);
    if (n >= 0 && n <= 3600) g_delay = n;
    menu::native::SetPauseShownListener(&OnShown);
    fixes::hud::AddDrawListener(&OnDraw);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("PauseTest: probe on ({} openings of the pause menu, {} draws logged each, first {:.0f} s after "
                 "gameplay starts)",
                 kOpens, kDraws, g_delay);
}
}  // namespace pausetest
