#include "chestbandstest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/chestbands.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace chestbandstest {
namespace {
double g_delay = 3;
double g_played = 0, g_last = 0, g_stepAt = 0;
int g_step = 0;  // 0 delay, 1 wait applied, 2 off sent, 3 on again, 9 done

void Result(const char* r, const std::string& why) {
    logger::Info("ChestBandsTest: RESULT {} {}", r, why);
    if (!fixes::chestbands::Enabled()) fixes::chestbands::SetEnabled(true);
    g_step = 9;
}

// "" = fine, else what is wrong.
std::string CheckOn(const std::vector<fixes::chestbands::TableState>& ts) {
    for (const auto& t : ts) {
        if (!t.found) return t.name + " not loaded";
        if (!t.applied) return t.name + " not changed (" + (t.error.empty() ? "no error" : t.error) + ")";
        if (t.now.size() < 31 || t.vanilla.size() < 31) return t.name + " unreadable";
        if (t.now[20] == "-") return t.name + " rolls nothing at 20";
        if (t.now[20] != t.vanilla[20]) return t.name + " level 20 changed: " + t.now[20];
        for (int l = 21; l <= 30; ++l)
            if (t.now[l] != t.now[20]) return t.name + " level " + std::to_string(l) + " rolls " + t.now[l];
        for (int l = 0; l <= 16; ++l)
            if (t.now[l] != t.vanilla[l]) return t.name + " level " + std::to_string(l) + " changed";
        if (t.now[31] != t.vanilla[31]) return t.name + " level 31 changed";
    }
    return "";
}

std::string CheckOff(const std::vector<fixes::chestbands::TableState>& ts) {
    for (const auto& t : ts) {
        if (t.applied) return t.name + " still changed";
        if (t.now != t.vanilla) return t.name + " not back to the shipped bands";
        if (t.now[21] == t.now[20]) return t.name + " shipped 21 rolls as 20 (no bug to fix?)";
    }
    return "";
}

// The text without the entries' identities ("#<n>"), for the log.
std::string Plain(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '#') {
            while (i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9') ++i;
            continue;
        }
        r += s[i];
    }
    return r;
}

void LogTables(const char* when) {
    for (const auto& t : fixes::chestbands::Inspect())
        if (t.now.size() >= 31)
            logger::Info("ChestBandsTest: {} {}: 20 {} | 21 {} | 25 {} | 26 {} | 29 {} | 30 {}", when, t.name, Plain(t.now[20]),
                         Plain(t.now[21]), Plain(t.now[25]), Plain(t.now[26]), Plain(t.now[29]), Plain(t.now[30]));
}

void OnTick() {
    if (g_step == 9) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (fixes::framelimiter::Loading() || !fixes::gamestate::InGameplay()) return;
    if (g_step == 0) {
        if (dt > 1.0) return;
        g_played += dt;
        if (g_played < g_delay) return;
        logger::Write("ChestBandsTest: checking the loaded chest tables (switch on)");
        g_step = 1;
        g_stepAt = now;
        return;
    }
    if (now - g_stepAt < 0.5) return;
    auto ts = fixes::chestbands::Inspect();
    if (g_step == 1) {
        if (fixes::chestbands::Applied() < 3 && now - g_stepAt < 10) return;
        std::string bad = CheckOn(ts);
        LogTables("on");
        if (!bad.empty()) return Result("FAIL", "switch on: " + bad);
        logger::Write("ChestBandsTest: on: levels 21-30 roll the 17-20 band in all three tables; switching off");
        fixes::chestbands::SetEnabled(false);
        g_step = 2;
        g_stepAt = now;
        return;
    }
    if (g_step == 2) {
        if (fixes::chestbands::Applied() > 0 && now - g_stepAt < 10) return;
        std::string bad = CheckOff(ts);
        LogTables("off");
        if (!bad.empty()) return Result("FAIL", "switch off: " + bad);
        logger::Write("ChestBandsTest: off: the shipped bands are back; switching on again");
        fixes::chestbands::SetEnabled(true);
        g_step = 3;
        g_stepAt = now;
        return;
    }
    if (g_step == 3) {
        if (fixes::chestbands::Applied() < 3 && now - g_stepAt < 10) return;
        std::string bad = CheckOn(ts);
        if (!bad.empty()) return Result("FAIL", "switch on again: " + bad);
        Result("PASS", "Small / Medium / Large roll their 17-20 band at 21-30; off puts the shipped bands back");
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_chestbandstest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* p = std::strstr(buf, "delay=")) {
        double d = std::atof(p + 6);
        if (d >= 0 && d <= 600) g_delay = d;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ChestBandsTest: probe on (delay {:.0f} s)", g_delay);
}
}  // namespace chestbandstest
