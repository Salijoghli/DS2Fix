// Load time probe (see loadtest.h). Runs on its own thread; keys go through input::Send like a real keyboard.

#include "loadtest.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/loadtimes.h"
#include "input.h"
#include "loadtimeslogic.h"
#include "log.h"
#include "menu/native.h"
#include "timing.h"

namespace loadtest {
namespace {
namespace lt = fixes::loadtimes;
namespace ll = loadtimeslogic;

double g_delay = 0;
int g_runs = 2;
std::vector<std::string> g_variants = {"off", "on"};
bool g_unbuffered = false;

bool Wait(bool (*cond)(), double seconds) {
    double end = timing::Seconds() + seconds;
    while (timing::Seconds() < end) {
        if (cond()) return true;
        Sleep(50);
    }
    return cond();
}

// Gameplay without a break for `seconds` (up to `limit`).
bool SteadyGameplay(double seconds, double limit) {
    double end = timing::Seconds() + limit, since = -1;
    while (timing::Seconds() < end) {
        if (fixes::gamestate::InGameplay()) {
            if (since < 0) since = timing::Seconds();
            if (timing::Seconds() - since >= seconds) return true;
        } else {
            since = -1;
        }
        Sleep(50);
    }
    return false;
}

bool SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    return input::Send(in);
}

// A key press of 80 ms (the game reads the keys once per frame). Waits up to 60 s for the game window to be in front.
bool Tap(int vk) {
    if (!Wait([] { return input::IsGameActive(); }, 60)) return false;
    if (!SendVk(vk, false)) return false;
    Sleep(80);
    SendVk(vk, true);
    return true;
}

struct Run {
    std::string variant;
    ll::Record rec;
};

// One Restart from checkpoint; false (with `why`) if it didn't start or finish.
bool Restart(const std::string& variant, ll::Record& out, std::string& why) {
    lt::SetTestWaitStreaming(variant != "off");
    if (!SteadyGameplay(2.0, 120)) {
        why = "no steady gameplay within 120 s";
        return false;
    }
    size_t before = lt::RecordCount();
    menu::native::ArmTestRestart();
    bool paused = false;
    for (int i = 0; i < 2 && !paused; ++i) {
        if (!Tap(VK_ESCAPE)) {
            why = "the game window is not active (keys can't be sent; no test session)";
            return false;
        }
        paused = Wait([] { return fixes::framelimiter::Paused(); }, 5);
    }
    if (!paused) {
        why = "the pause menu didn't open (Esc)";
        return false;
    }
    Sleep(1000);  // the menu's opening animation
    Tap(VK_SPACE);  // Restart from checkpoint (preselected)
    Sleep(1000);    // the confirmation
    Tap(VK_SPACE);  // Yes (preselected)
    double start = timing::Seconds();
    while (timing::Seconds() - start < 180) {
        if (lt::RecordCount() > before) {
            auto recs = lt::Records();
            for (auto it = recs.rbegin(); it != recs.rend(); ++it)
                if (it->kind == "Restart from checkpoint") {
                    out = *it;
                    if (out.cutOff) {
                        why = "the load was cut off (over 300 s)";
                        return false;
                    }
                    return true;
                }
            before = lt::RecordCount();  // another load (not ours): keep waiting
        }
        if (timing::Seconds() - start > 8 && !fixes::framelimiter::Loading() && !lt::Active() &&
            fixes::framelimiter::Paused()) {
            why = "still paused 8 s after Yes: the restart didn't start";
            Tap(VK_ESCAPE);  // close the menu again
            return false;
        }
        Sleep(100);
    }
    why = "no Restart from checkpoint load finished within 180 s";
    return false;
}

void LogRun(const char* what, const ll::Record& r) {
    logger::Info("LoadTest: {} [{}] {:.2f} s, {} frames, main thread streaming {:.2f} s (in the limiter's wait {:.2f} "
                 "s), blocking {:.2f} s, limiter waited {:.2f} s, disk busy {:.2f} s, {} | {}",
                 what, r.variant, r.wall, r.frames, r.d.slice + r.d.waitStreaming, r.d.waitStreaming, r.d.blocking,
                 r.d.limiterWait, std::min(r.d.ioBusy, r.wall), ll::Megabytes(r.d.bytes), ll::Bound(r));
}

DWORD WINAPI Main(LPVOID) {
    Sleep(static_cast<DWORD>(g_delay * 1000));
    Wait([] { return fixes::framelimiter::Frame() > 0; }, 600);
    logger::Info("LoadTest: waiting for 3 s of gameplay (archive reads {})",
                 lt::BufferedReads() ? "buffered" : "unbuffered, as the game asks");
    if (!SteadyGameplay(3.0, 900)) {
        logger::Info("LoadTest: RESULT FAIL (no gameplay within 15 min)");
        return 0;
    }
    std::string variants;
    for (auto& v : g_variants) variants += (variants.empty() ? "" : ",") + v;
    logger::Info("LoadTest: start: 1 warm-up restart, then {} rounds of {}", g_runs, variants);

    std::string why;
    ll::Record rec;
    if (!Restart("on", rec, why)) {
        logger::Info("LoadTest: warm-up restart failed: {}", why);
        logger::Info("LoadTest: RESULT FAIL ({})", why);
        lt::SetTestWaitStreaming(true);
        return 0;
    }
    LogRun("warm-up", rec);

    std::map<std::string, std::vector<ll::Record>> results;
    int failed = 0;
    std::string failText;
    for (int round = 1; round <= g_runs; ++round)
        for (auto& v : g_variants) {
            if (!Restart(v, rec, why)) {
                ++failed;
                failText += (failText.empty() ? "" : "; ") + v + ": " + why;
                logger::Info("LoadTest: round {} [{}] FAILED: {}", round, v, why);
                if (failed >= 3) goto done;
                continue;
            }
            LogRun(std::format("round {}", round).c_str(), rec);
            results[v].push_back(rec);
        }
done:
    lt::SetTestWaitStreaming(true);

    double base = 0;
    if (auto it = results.find("off"); it != results.end()) {
        std::vector<double> w;
        for (auto& r : it->second) w.push_back(r.wall);
        base = ll::Average(w);
    }
    std::string summary;
    for (auto& v : g_variants) {
        auto it = results.find(v);
        if (it == results.end()) continue;
        std::vector<double> wall, stream, limiter, disk, mb;
        for (auto& r : it->second) {
            wall.push_back(r.wall);
            stream.push_back(r.d.slice + r.d.waitStreaming);
            limiter.push_back(r.d.limiterWait - r.d.waitStreaming);
            disk.push_back(std::min(r.d.ioBusy, r.wall));
            mb.push_back(static_cast<double>(r.d.bytes) / (1024.0 * 1024.0));
        }
        double avg = ll::Average(wall);
        logger::Info("LoadTest: [{}] average {:.2f} s over {} restarts ({:+d}% vs off) | main thread streaming {:.2f} "
                     "s, limiter idle {:.2f} s, disk busy {:.2f} s, {:.1f} MB read",
                     v, avg, wall.size(), ll::Change(base, avg), ll::Average(stream), ll::Average(limiter),
                     ll::Average(disk), ll::Average(mb));
        summary += std::format("{}{} {:.2f} s ({:+d}%)", summary.empty() ? "" : ", ", v, avg, ll::Change(base, avg));
    }
    logger::Info("LoadTest: RESULT {} | {} | archive reads {}{}", failed ? "FAIL" : "PASS",
                 summary.empty() ? "no runs" : summary, lt::BufferedReads() ? "buffered" : "unbuffered",
                 failed ? " | " + failText : std::string());
    return 0;
}

void Parse(const std::string& text) {
    std::istringstream in(text);
    std::string tok;
    while (in >> tok) {
        if (tok.rfind("delay=", 0) == 0) g_delay = std::atof(tok.c_str() + 6);
        else if (tok.rfind("runs=", 0) == 0) g_runs = std::max(1, std::atoi(tok.c_str() + 5));
        else if (tok.rfind("variants=", 0) == 0) {
            g_variants.clear();
            std::string list = tok.substr(9);
            size_t at = 0;
            while (at <= list.size()) {
                size_t comma = list.find(',', at);
                std::string v = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                if (v == "off" || v == "on") g_variants.push_back(v);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
            if (g_variants.empty()) g_variants = {"off", "on"};
        } else if (tok == "unbuffered") {
            g_unbuffered = true;
        }
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_loadtest";
    HANDLE f = CreateFileW(flag.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char buf[512]{};
    DWORD got = 0;
    ReadFile(f, buf, sizeof buf - 1, &got, nullptr);
    CloseHandle(f);
    DeleteFileW(flag.c_str());
    Parse(buf);
    logger::Info("LoadTest: flag file found (delay {:g} s, runs {}, {} variants{})", g_delay, g_runs, g_variants.size(),
                 g_unbuffered ? ", unbuffered archive reads" : "");
    if (HANDLE t = CreateThread(nullptr, 0, Main, nullptr, 0, nullptr)) CloseHandle(t);
}
}  // namespace loadtest
