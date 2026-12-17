// Black bars probe (see barstest.h).
//
// Runs on the game thread at the start of each frame (framelimiter tick listener); the back buffer is read at Present
// (d3d9hook listener) when a phase asks for it. Input is sent with input::Send like a real keyboard / mouse.
#include "barstest.h"

#include <windows.h>
#include <d3d9.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "blackbarslogic.h"
#include "config.h"
#include "d3d9hook.h"
#include "fixes/blackbars.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "probedelay.h"
#include "timing.h"

namespace barstest {
namespace {
namespace bt = fixes::blackbars::test;

constexpr int kCmdFocus = 0x07;      // GameplayCommandId GAMEPLAY_FOCUS (table at 0x1402685F8)
constexpr UINT kW = 96, kH = 72;     // read-back size
const char* const kSet[2] = {"cutscene", "lockon"};

double g_delay = 5, g_hold = 3, g_watch = -1;
bool g_force = true, g_lockon = true;
std::vector<std::string> g_dev;

// ---- back buffer read-back (Present)
std::atomic<int> g_readRows{0};      // > 0: read the top `rows` rows at the next Present
std::atomic<int> g_readSeq{0};
std::atomic<float> g_topLuma{-1}, g_midLuma{-1};
IDirect3DSurface9 *g_small = nullptr, *g_sys = nullptr;
bool g_readFailed = false;

void ReleaseSurfaces() {
    if (g_small) g_small->Release();
    if (g_sys) g_sys->Release();
    g_small = g_sys = nullptr;
}

void OnPresent(IDirect3DDevice9* device) {
    int rows = g_readRows.exchange(0);
    if (rows <= 0 || g_readFailed) return;
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
    D3DSURFACE_DESC desc{};
    bb->GetDesc(&desc);
    bool ok = desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8;
    if (ok && !g_small)
        ok = SUCCEEDED(device->CreateRenderTarget(kW, kH, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &g_small,
                                                  nullptr)) &&
             SUCCEEDED(device->CreateOffscreenPlainSurface(kW, kH, desc.Format, D3DPOOL_SYSTEMMEM, &g_sys, nullptr));
    ok = ok && SUCCEEDED(device->StretchRect(bb, nullptr, g_small, nullptr, D3DTEXF_POINT)) &&
         SUCCEEDED(device->GetRenderTargetData(g_small, g_sys));
    bb->Release();
    D3DLOCKED_RECT lr{};
    if (ok) ok = SUCCEEDED(g_sys->LockRect(&lr, nullptr, D3DLOCK_READONLY));
    if (!ok) {
        g_readFailed = true;
        logger::Info("BarsTest: back buffer read-back not possible (format {}), no picture checks",
                     static_cast<int>(desc.Format));
        ReleaseSurfaces();
        return;
    }
    auto band = [&](UINT y0, UINT y1) {
        double sum = 0;
        int n = 0;
        for (UINT y = y0; y < y1 && y < kH; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(lr.pBits) + y * lr.Pitch;
            for (UINT x = kW / 4; x < kW * 3 / 4; ++x, ++n)
                sum += 0.299 * row[x * 4 + 2] + 0.587 * row[x * 4 + 1] + 0.114 * row[x * 4];
        }
        return n ? static_cast<float>(sum / n) : -1.f;
    };
    g_topLuma = band(0, static_cast<UINT>(rows));
    g_midLuma = band(kH / 2 - 4, kH / 2 + 4);
    g_sys->UnlockRect();
    g_readSeq.fetch_add(1);
}

// ---- input
void SendVk(int vk, bool up) {
    INPUT in{};
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) {
        in.type = INPUT_MOUSE;
        if (vk == VK_LBUTTON) in.mi.dwFlags = up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN;
        else if (vk == VK_RBUTTON) in.mi.dwFlags = up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN;
        else in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN;
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}

// ---- parts
enum class Src { Forced, LockOn, Scene };
const char* SrcName(Src s) { return s == Src::Forced ? "forced" : s == Src::LockOn ? "lockon" : "scene"; }

enum class Ph { Start, WaitIn, Game, GameHold, Hidden, HiddenHold, WaitOut };
struct Part {
    int kind = 0;
    Src src = Src::Forced;
    Ph ph = Ph::Start;
    double t = 0, sampleT = 0;  // time in phase, time since the last sample line
    uint32_t drawn0 = 0, hidden0 = 0;
    float maxHeight = 0, expected = 0, gameTop = -1;
    int readSeq0 = 0, rows = 0;
    bool readAsked = false;
    int vk = 0;
    std::string fail;
};

enum class Step { Delay, Parts, Watch, Done };
Step g_step = Step::Delay;
std::vector<Part> g_queue;  // parts still to run (front first)
Part g_cur;
bool g_running = false;
double g_played = 0, g_last = 0, g_watchT = 0;
bool g_cineWasOn = true;
int g_pass = 0, g_fail = 0, g_skip = 0;
std::string g_failWhy;

std::string Tag(const Part& p) { return std::string(kSet[p.kind]) + "/" + SrcName(p.src); }

void EndPart(const char* verdict, const std::string& why) {
    Part& p = g_cur;
    bt::SetOverride(-1);
    if (p.src == Src::Forced) bt::SetFlag(p.kind, false);
    if (p.vk) SendVk(p.vk, true);
    p.vk = 0;
    logger::Info("BarsTest: PART {} {}: {}", Tag(p), verdict, why);
    if (!std::strcmp(verdict, "PASS")) ++g_pass;
    else if (!std::strcmp(verdict, "FAIL")) {
        ++g_fail;
        if (g_failWhy.empty()) g_failWhy = Tag(p) + ": " + why;
    } else ++g_skip;
    p.ph = Ph::WaitOut;
    p.t = 0;
}

void Sample(const Part& p, const bt::State& s, const char* phase) {
    const bt::Bars& b = s.bars[p.kind];
    logger::Info("BarsTest: {} {} t={:.2f} on={} amount={:.2f} height={:.1f} (expected {:.1f} at amount {:.2f}) "
                 "drawn +{} kept +{} view {}x{}",
                 Tag(p), phase, p.t, b.on ? 1 : 0, b.amount, b.height,
                 blackbarslogic::BarHeight(static_cast<float>(s.w), static_cast<float>(s.h), b.amount, b.size),
                 b.amount, b.drawn - p.drawn0, b.hidden - p.hidden0, s.w, s.h);
}

// Asks for the read-back at the next Present (once per phase); true once it came.
bool ReadDone(Part& p) {
    if (p.rows <= 0 || g_readFailed) return true;
    if (!p.readAsked) {
        p.readAsked = true;
        p.readSeq0 = g_readSeq.load();
        g_readRows = p.rows;
        return false;
    }
    return g_readSeq.load() != p.readSeq0 || p.t > 2.0;  // no Present for 2 s: go on without it
}

// The source still holds the bars on (a scene ended or the lock-on dropped before the part was done).
bool SourceOn(const Part& p, const bt::State& s) { return p.src == Src::Forced || s.bars[p.kind].on; }

void Advance(double dt) {
    Part& p = g_cur;
    p.t += dt;
    p.sampleT += dt;
    bt::State s;
    bool have = bt::Get(s);
    if (p.ph == Ph::Start) {
        if (!have) return EndPart("SKIP", "no camera bar draw seen (not in gameplay?)");
        if (!s.hooked) return EndPart("FAIL", "the bar draw hooks are not installed");
        bt::SetOverride(0);
        if (p.src == Src::Forced) {
            if (!bt::SetFlag(p.kind, true)) return EndPart("FAIL", "could not set the camera's flag");
        } else if (p.src == Src::LockOn) {
            p.vk = fixes::keybinds::GameplayInput(kCmdFocus);
            if (!p.vk) return EndPart("SKIP", "no keyboard key or mouse button bound to Focus");
            SendVk(p.vk, false);
            logger::Info("BarsTest: {} holding the Focus key (VK {:#x})", Tag(p), p.vk);
        }
        p.ph = Ph::WaitIn;
        p.t = 0;
        return;
    }
    if (p.ph == Ph::WaitOut) {  // after the part: until the bars are out again (or the source holds them on)
        if (!have || s.bars[p.kind].amount <= 0.f || p.t > 6.0 || (p.src != Src::Forced && s.bars[p.kind].on))
            g_running = false;
        return;
    }
    if (!have) return EndPart("SKIP", "the camera went away (loading?)");
    const bt::Bars& b = s.bars[p.kind];
    switch (p.ph) {
        case Ph::WaitIn:
            if (b.amount >= 0.999f) {
                p.expected = blackbarslogic::BarHeight(static_cast<float>(s.w), static_cast<float>(s.h), 1.f, b.size);
                p.rows = static_cast<int>(std::floor(p.expected / std::max(1, s.h) * kH));
                logger::Info("BarsTest: {} bars fully in after {:.2f} s (size {:.2f}), expected bar height {:.1f} px "
                             "of {} ({} read-back rows)",
                             Tag(p), p.t, b.size, p.expected, s.h, p.rows);
                p.ph = Ph::Game;
                p.t = p.sampleT = 0;
                p.drawn0 = b.drawn;
                p.hidden0 = b.hidden;
                p.maxHeight = 0;
                p.readAsked = false;
                return;
            }
            if (p.t > (p.src == Src::LockOn ? 4.0 : 6.0)) {
                if (p.src == Src::LockOn && !b.on)
                    return EndPart("SKIP", "no lock-on came (no enemy in reach? put Death near enemies with goto=)");
                return EndPart(b.on ? "FAIL" : "SKIP", b.on ? "the bars never slid in fully" : "the bars went off");
            }
            return;
        case Ph::Game:
            p.maxHeight = std::max(p.maxHeight, b.height);
            if (p.sampleT >= 0.25) {
                p.sampleT = 0;
                Sample(p, s, "game");
            }
            if (!SourceOn(p, s)) return EndPart("SKIP", "the source ended during the game phase");
            if (p.t < 0.5 || !ReadDone(p)) return;
            {
                uint32_t drawn = b.drawn - p.drawn0, hidden = b.hidden - p.hidden0;
                float top = p.rows > 0 && !g_readFailed ? g_topLuma.load() : -1, mid = g_midLuma.load();
                p.gameTop = top;
                logger::Info("BarsTest: {} game phase: {} draws drawn, {} kept; kept height {:.1f} (expected {:.1f}); "
                             "top band luma {:.1f}, middle {:.1f}",
                             Tag(p), drawn, hidden, p.maxHeight, p.expected, top, mid);
                if (p.expected > 0.5f && drawn == 0) return EndPart("FAIL", "the game drew no bars with the setting off");
                if (hidden) return EndPart("FAIL", "bars were kept from the game during the game phase");
                if (std::fabs(p.maxHeight - p.expected) > 1.0f)
                    return EndPart("FAIL", "the game's bar height differs from blackbarslogic::BarHeight");
                if (top > 12.f) logger::Info("BarsTest: WARN {} top band not black with the game's bars", Tag(p));
            }
            logger::Info("BarsTest: SHOT bars_{}_{}_game", kSet[p.kind], SrcName(p.src));
            p.ph = Ph::GameHold;
            p.t = 0;
            return;
        case Ph::GameHold:
            if (!SourceOn(p, s)) return EndPart("SKIP", "the source ended during the game phase");
            if (p.t < g_hold) return;
            bt::SetOverride(1);
            p.ph = Ph::Hidden;
            p.t = p.sampleT = 0;
            p.drawn0 = b.drawn;
            p.hidden0 = b.hidden;
            p.maxHeight = 0;
            p.readAsked = false;
            return;
        case Ph::Hidden:
            if (p.t >= 0.3) p.maxHeight = std::max(p.maxHeight, b.height);
            if (p.sampleT >= 0.25) {
                p.sampleT = 0;
                Sample(p, s, "hidden");
            }
            if (!SourceOn(p, s)) return EndPart("SKIP", "the source ended during the hidden phase");
            if (p.t < 0.8 || !ReadDone(p)) return;
            {
                uint32_t drawn = b.drawn - p.drawn0, hidden = b.hidden - p.hidden0;
                float top = p.rows > 0 && !g_readFailed ? g_topLuma.load() : -1, mid = g_midLuma.load();
                logger::Info("BarsTest: {} hidden phase: {} draws drawn, {} kept; kept height {:.1f}; top band luma "
                             "{:.1f} (with the game's bars {:.1f}), middle {:.1f}",
                             Tag(p), drawn, hidden, p.maxHeight, top, p.gameTop, mid);
                if (drawn) return EndPart("FAIL", "the game still drew bars with the setting on");
                if (p.expected > 0.5f && !hidden) return EndPart("FAIL", "no bar draw was kept from the game");
                if (p.maxHeight != 0.f) return EndPart("FAIL", "the kept bar height is not 0");
                if (top >= 0 && top < 3.f && mid > 20.f)
                    logger::Info("BarsTest: WARN {} top band still dark without the bars (a dark sky / ceiling, or "
                                 "nothing rendered there: look at the SHOT)",
                                 Tag(p));
            }
            logger::Info("BarsTest: SHOT bars_{}_{}_hidden", kSet[p.kind], SrcName(p.src));
            p.ph = Ph::HiddenHold;
            p.t = 0;
            return;
        case Ph::HiddenHold:
            if (p.t < g_hold) return;
            if (p.expected <= 0.5f)
                return EndPart("PASS", "no bars on this screen shape (ultrawide): the game draws none, nothing to hide");
            return EndPart("PASS", "game drew the bars at the expected height; hidden: none drawn, height 0");
        default:
            return;
    }
}

void Result() {
    bt::SetOverride(-1);
    const char* v = g_fail ? "FAIL" : g_pass ? "PASS" : "SKIP";
    logger::Info("BarsTest: RESULT {} {} part(s) passed, {} failed, {} skipped{}{}", v, g_pass, g_fail, g_skip,
                 g_failWhy.empty() ? "" : "; first failure: ", g_failWhy);
    g_step = Step::Done;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (fixes::framelimiter::Loading() || fixes::gamestate::InMenu()) return;
    switch (g_step) {
        case Step::Delay:
            if (!fixes::gamestate::InGameplay()) return;
            g_played += dt;
            if (g_played < g_delay) return;
            logger::Info("BarsTest: start; settings in DS2Fix.ini: NoLockOnBars={} NoCutsceneBars={} (not written)",
                         config::GetBool(L"Camera", L"NoLockOnBars", true) ? 1 : 0,
                         config::GetBool(L"Camera", L"NoCutsceneBars", true) ? 1 : 0);
            if (g_force) {
                g_queue.push_back({0, Src::Forced});
                g_queue.push_back({1, Src::Forced});
            }
            if (g_lockon) g_queue.push_back({1, Src::LockOn});
            g_step = Step::Parts;
            return;
        case Step::Parts:
            if (g_running) return Advance(dt);
            if (!g_queue.empty()) {
                g_cur = g_queue.front();
                g_queue.erase(g_queue.begin());
                g_running = true;
                return Advance(0);
            }
            for (auto& c : g_dev)
                if (!fixes::devtools::Queue(c)) logger::Info("BarsTest: dev toolkit refused \"{}\"", c);
            if (!g_dev.empty()) logger::Info("BarsTest: {} dev toolkit line(s) queued", g_dev.size());
            if (g_watch < 0) g_watch = g_dev.empty() ? 0 : 90;
            if (g_watch > 0) logger::Info("BarsTest: watching {:.0f} s for cutscene bars", g_watch);
            g_step = Step::Watch;
            g_watchT = 0;
            g_cineWasOn = true;  // a flag already on doesn't count: only one switched on from now
            return;
        case Step::Watch: {
            if (g_running) return Advance(dt);
            g_watchT += dt;
            bt::State s;
            bool on = bt::Get(s) && s.bars[0].on;
            if (on && !g_cineWasOn) {
                logger::Info("BarsTest: cutscene bars switched on by the game after {:.1f} s", g_watchT);
                g_cur = {0, Src::Scene};
                g_running = true;
                g_cineWasOn = on;
                return Advance(0);
            }
            g_cineWasOn = on;
            if (g_watchT >= g_watch && fixes::devtools::Pending() == 0 && fixes::devtools::Busy().empty()) Result();
            return;
        }
        default:
            return;
    }
}

double Num(const std::string& v, double lo, double hi, double def) {
    char* end = nullptr;
    double d = std::strtod(v.c_str(), &end);
    return end != v.c_str() && d >= lo && d <= hi ? d : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_barstest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::string text;
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        char buf[4096];
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        text.assign(buf, n);
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    // One option or dev toolkit line per line (or per space-separated word for the options).
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find_first_of("\r\n", pos);
        std::string line = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? text.size() : e + 1;
        size_t a = line.find_first_not_of(" \t"), b = line.find_last_not_of(" \t");
        if (a == std::string::npos) continue;
        line = line.substr(a, b - a + 1);
        size_t eq = line.find('=');
        std::string key = eq == std::string::npos ? line : line.substr(0, eq);
        std::string val = eq == std::string::npos ? "" : line.substr(eq + 1);
        if (key == "delay") continue;  // read below
        if (key == "hold") g_hold = Num(val, 0.5, 30, g_hold);
        else if (key == "watch") g_watch = Num(val, 0, 3600, g_watch);
        else if (key == "force") g_force = val != "0";
        else if (key == "lockon") g_lockon = val != "0";
        else g_dev.push_back(line);
    }
    if (!probedelay::Read("BarsTest", text, g_delay)) return;
    fixes::framelimiter::AddTickListener(&OnTick);
    d3d9hook::AddListener(&OnPresent, &ReleaseSurfaces);
    logger::Info("BarsTest: probe on (delay {:.0f} s, hold {:.1f} s, forced {}, lock-on {}, {} dev toolkit line(s))",
                 g_delay, g_hold, g_force ? "yes" : "no", g_lockon ? "yes" : "no", g_dev.size());
}
}  // namespace barstest
