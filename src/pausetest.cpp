// Pause menu flicker probe (see pausetest.h).

#include "pausetest.h"

#include <windows.h>

#include <algorithm>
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
#include "probedelay.h"
#include "timing.h"

namespace pausetest {
namespace {
constexpr int kOpens = 7;
constexpr int kDraws = 10;        // draws logged per opening, from the first one
constexpr int kRows = 8;          // row clips looked at (the vanilla five and DS2Fix's three)
constexpr double kPress = 0.1;    // key held
constexpr double kOpenWait = 5;   // for the list after Esc
constexpr double kDrawWait = 3;   // for the 10 draws
constexpr double kCloseAfter = 0.5, kCloseWait = 4, kGap = 1.5;
// Rows DS2Fix leaves out per opening (menu::native::SetTestDrop): all of them, without Photo mode, without Restart
// and Photo mode (8, 7 and 6 rows with the game's usual five).
constexpr int kDrop[kOpens] = {0, 1, 2, 0, 0, 0, 0};
// Regression checks for the pause menu without DS2Fix's rows (2026-12-02: a fault inside one of DS2Fix's own movie
// calls, caught by its guard, left the game's calls into movies unseen for the rest of the session). Before opening
// kFaultOpen a fault inside an own call is simulated and taken by an __except (gfx::TestOwnCallFault); the rows must
// still come at ShowDialog. For opening kFiltersOffOpen the game's calls are hidden from DS2Fix (gfx::TestFiltersOff,
// the bug itself) until its verdict; the rows must then be added at the list's draw (menu::native's fallback).
constexpr int kFaultOpen = 5, kFiltersOffOpen = 6;  // 0-based
constexpr double kStageH = 720, kRowH = 37.25, kFirstRowY = 256, kFrameBorder = 11;
constexpr const char* kResume = "$UI.PauseMenu.Resume";
constexpr const char* kQuit = "$UI.PauseMenu.Quit";
constexpr const char* kOptions = "$UI.PauseMenu.Options";
constexpr const char* kOurLabels[] = {"Mod Settings", "Restart from checkpoint", "Photo mode"};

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
std::string g_preFail;     // found before this opening's Esc
bool g_filtersOff = false;  // gfx::TestFiltersOff(true) is in force (game thread)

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
menu::native::PauseInfo g_info;  // the list as DS2Fix set it up for this opening
double g_total = 0, g_scroll = 0, g_selected = -1;  // the CLIK list: row clips it uses, scroll position, selection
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

bool Ours(const std::string& t) {
    for (const char* l : kOurLabels)
        if (t == l) return true;
    return false;
}

// Rows, labels, actions and layout of this opening's list (first draw `s0`); adds what is wrong.
template <class Add>
void CheckList(const Sample& s0, Add add) {
    const auto& rows = g_info.rows;
    const int n = static_cast<int>(rows.size());
    const int drop = kDrop[g_open];
    auto at = [&](const char* action) {
        for (int i = 0; i < n; ++i)
            if (rows[i].action == action) return i;
        return -1;
    };
    const int restart = at("restart"), photo = at("photo"), mod = std::max(at("modsettings"), at("f2menu"));
    // Count and which of ours are there.
    if (n != g_listRows) add(std::format("{} rows set up but {} reported shown", n, g_listRows));
    int expect = g_info.gameRows + 1 + (restart >= 0) + (photo >= 0);
    if (n != expect) add(std::format("{} rows for {} game rows (expected {})", n, g_info.gameRows, expect));
    if (g_info.gameRows == 5 && (n < 6 || n > 8)) add(std::format("{} rows with the game's five (expected 6..8)", n));
    if (mod < 0) add("no Mod Settings row");
    if (drop >= 1 && photo >= 0) add("Photo mode shown although left out");
    if (drop >= 2 && restart >= 0) add("Restart shown although left out");
    if (drop == 0 && g_info.gameRows > 2 && restart < 0 && !g_info.late) add("no Restart row");
    if (g_info.late && restart >= 0) add("Restart offered with rows added late (its confirmation can't be retitled)");
    // Order: Resume first, then Restart, Photo mode; Mod Settings right before Quit, Quit last.
    if (n > 0 && rows[0].label != kResume) add(std::format("row 1 is '{}', not Resume", rows[0].label));
    if (restart >= 0 && restart != 1) add(std::format("Restart is row {}, not 2", restart + 1));
    if (photo >= 0 && photo != (restart >= 0 ? restart + 1 : 1)) add(std::format("Photo mode is row {}", photo + 1));
    if (n > 0 && rows[n - 1].label != kQuit) add(std::format("last row is '{}', not Quit", rows[n - 1].label));
    if (mod >= 0 && mod != n - 2) add(std::format("Mod Settings is row {} of {}", mod + 1, n));
    // Actions: each row runs its own.
    std::vector<int> seen(g_info.gameRows, 0);
    for (int i = 0; i < n; ++i) {
        const auto& r = rows[i];
        bool ok = true;
        if (r.action == "game") {
            ok = r.game >= 0 && r.game < g_info.gameRows && r.gameText == r.label;
            if (ok) ++seen[r.game];
        } else if (r.action == "restart") ok = r.gameText == kQuit;
        else if (r.action == "photo") ok = r.gameText == kResume;
        else if (r.action == "modsettings") ok = r.gameText == kOptions;
        else if (r.action == "f2menu") ok = r.game < 0;
        else ok = false;
        if (!ok)
            add(std::format("row {} '{}' runs {} with the game's row {} '{}'", i + 1, r.label, r.action, r.game,
                            r.gameText));
    }
    for (int j = 0; j < g_info.gameRows; ++j)
        if (seen[j] != 1) add(std::format("the game's row {} is chosen by {} rows", j, seen[j]));
    // Layout at the first draw: every row inside the frame, the frame inside the stage, no scrolling.
    if (g_info.frameBottom <= 0 || g_info.frameBottom > kStageH)
        add(std::format("frame bottom at y {:.1f} (stage {:.0f})", g_info.frameBottom, kStageH));
    for (int i = 0; i < n && i < kRows; ++i) {
        const Row& r = s0.rows[i];
        if (!r.exists) continue;  // reported by Verdict
        double want = kFirstRowY + g_info.rowStep * i;
        if (std::fabs(r.y - want) > 0.05) add(std::format("row {} at y {:.2f}, not {:.2f}", i + 1, r.y, want));
        if (r.y + kRowH > g_info.frameBottom - kFrameBorder + 0.01)
            add(std::format("row {} ends at y {:.2f}, below the frame's inside ({:.1f})", i + 1, r.y + kRowH,
                            g_info.frameBottom - kFrameBorder));
        bool ours = Ours(rows[i].label);
        if (ours && r.text != rows[i].label) add(std::format("row {} shows '{}', not '{}'", i + 1, r.text, rows[i].label));
        if (!ours && Ours(r.text)) add(std::format("game row {} shows '{}'", i + 1, r.text));
    }
    if (n > kRows) add(std::format("{} rows, the probe looks at {}", n, kRows));
    for (int i = n; i < kRows; ++i)
        if (s0.rows[i].exists && s0.rows[i].visible != 0 && !s0.rows[i].text.empty())
            add(std::format("row clip {} shows a label with {} rows ('{}')", i + 1, n, s0.rows[i].text));
    if (g_total < n) add(std::format("the list uses {:.0f} row clips for {} rows (it scrolls)", g_total, n));
    if (g_scroll != 0) add(std::format("the list is scrolled by {:.0f}", g_scroll));
    if (g_selected != 0) add(std::format("row {:.0f} selected, not Resume", g_selected + 1));
}

void Verdict(const char* failure) {
    std::string why;
    auto add = [&](const std::string& text) {
        if (!why.empty()) why += "; ";
        why += text;
    };
    if (failure) add(failure);
    if (!g_preFail.empty()) add(g_preFail);
    if (g_filtersOff) {
        gfx::TestFiltersOff(false);
        g_filtersOff = false;
    }
    if (!g_samples.empty() || g_listRows > 0) {
        if (g_open == kFiltersOffOpen && !g_info.late)
            add("the game's calls were hidden from DS2Fix, yet the rows were not added by the fallback at the draw");
        if (g_open != kFiltersOffOpen && g_info.late)
            add("DS2Fix's rows were added only at a later draw: the game's ShowDialog did not reach DS2Fix");
    }
    if (!g_samples.empty()) {
        const Sample& s0 = g_samples[0];
        CheckList(s0, add);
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
    g_info = menu::native::GetPauseInfo();
    g_total = g_scroll = 0;
    g_selected = -1;
    gfx::GetNumber(root, "_root.m_PageMC.m_List.totalRenderers", g_total);
    gfx::GetNumber(root, "_root.m_PageMC.m_List.scrollPosition", g_scroll);
    gfx::GetNumber(root, "_root.m_PageMC.m_List.selectedIndex", g_selected);
    g_step = Step::Sample;
    g_t = timing::Seconds();
    std::string list;
    for (size_t i = 0; i < g_info.rows.size(); ++i) {
        const auto& r = g_info.rows[i];
        list += std::format(" [{}] '{}' -> {}", i + 1, r.label, r.action);
        if (r.game >= 0) list += std::format(" (game row {} '{}')", r.game, r.gameText);
    }
    logger::Info("PauseTest: open {}: pause list set up with {} rows at {} (drop {}; {} game rows; frame bottom y "
                 "{:.1f}, rows {:.2f} px apart, seam y {:.0f}; list: {:.0f} row clips, scroll {:.0f}, selected "
                 "{:.0f}):{}",
                 g_open + 1, rows, g_info.late ? "a later draw (fallback)" : "ShowDialog", kDrop[g_open],
                 g_info.gameRows, g_info.frameBottom, g_info.rowStep, g_info.seam, g_total, g_scroll, g_selected, list);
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
    if (g_filtersOff) {
        gfx::TestFiltersOff(false);
        g_filtersOff = false;
    }
    ++g_open;
    g_root = nullptr;
    g_listRows = 0;
    if (g_open >= kOpens) {
        g_step = Step::Done;
        logger::Info("PauseTest: RESULT {} {} of {} openings steady with correct rows", g_failed ? "FAIL" : "PASS",
                     g_passed, kOpens);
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
            g_preFail.clear();
            if (!gfx::FiltersOn())
                g_preFail = "before Esc the game's calls into movies did not reach DS2Fix (Invoke filters off)";
            if (g_open == kFaultOpen) {
                bool on = gfx::TestOwnCallFault();
                logger::Info("PauseTest: open {}: simulated a fault inside one of DS2Fix's own movie calls, caught "
                             "outside it; the game's calls {}",
                             g_open + 1, on ? "still reach DS2Fix" : "NO LONGER reach DS2Fix");
                if (!on) {
                    g_preFail = "after a caught fault inside an own movie call the game's calls no longer reach DS2Fix";
                    gfx::TestFiltersOff(false);  // the later openings test the rest
                }
            }
            if (g_open == kFiltersOffOpen) {
                gfx::TestFiltersOff(true);
                g_filtersOff = true;
                logger::Info("PauseTest: open {}: the game's calls into movies hidden from DS2Fix (as in the "
                             "2026-12-02 bug); the rows must come at the list's draw", g_open + 1);
            }
            logger::Info("PauseTest: open {}: pressing Esc", g_open + 1);
            menu::native::SetTestDrop(kDrop[g_open]);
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
    if (!probedelay::Read("PauseTest", buf, g_delay)) return;
    menu::native::SetPauseShownListener(&OnShown);
    fixes::hud::AddDrawListener(&OnDraw);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("PauseTest: probe on ({} openings of the pause menu, {} draws logged each, first {:.0f} s after "
                 "gameplay starts)",
                 kOpens, kDraws, g_delay);
}
}  // namespace pausetest
