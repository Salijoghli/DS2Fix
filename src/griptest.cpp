// Deathgrip probe (see griptest.h).

#include "griptest.h"

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <string>

#include "fixes/cheats.h"
#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/gun.h"
#include "fixes/itemhelp.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "timing.h"

namespace griptest {
namespace {
namespace gt = fixes::gun::test;
namespace gs = fixes::gearscroll;

constexpr int kRecordStart = 0x490, kRecordEnd = 0x528;  // Deathgrip gear target record (type +0x4A0, valid +0x520)
constexpr int kPtrOffsets[] = {0x490, 0x498, 0x4B0, 0x4B8, 0x4C0, 0x4D0, 0x4E0, 0x510};

enum class Step { WaitGameplay, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_timeout = 600, g_start = 0;

// Last logged values.
int g_type = -2, g_context = -2, g_slot = -3, g_aimState = -2;
bool g_valid = false, g_instant = false;
void* g_aimItem = nullptr;
unsigned g_aimSteps = 0;
double g_aimSeen = -10;
bool g_aiming = false;
std::map<int, std::string> g_typesSeen;  // target type -> classes seen with it
std::map<int, int> g_contextsSeen;       // context type -> times
std::map<std::string, std::string> g_aimSeen2;  // aimed item class -> reticle states seen

// `pull=<n>`: up to n middle clicks, each as soon as the record holds a target (type != 0) with Deathgrip or Soul
// Splitter selected, at least 4 s apart; the move states for 3 s after each click are logged, and whether Death
// zipped ("GhostHook - ..." state) or split (DS2Fix's Soul Splitter click count went up).
int g_pulls = 0, g_pullsDone = 0, g_zips = 0, g_splits = 0, g_noPull = 0;
double g_pullAt = -10, g_upAt = -1, g_watchUntil = -1;
bool g_sawHook = false;
unsigned g_splitsBefore = 0;
std::string g_pullStates, g_pullResults;
char g_lastState[96] = {};

void SendMiddle(bool up) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN;
    input::Send(in);
}

// Called every gameplay tick while the probe runs.
void PullTick(double now, int type, bool valid) {
    if (g_upAt > 0 && now >= g_upAt) {
        SendMiddle(true);
        g_upAt = -1;
    }
    void* chr = fixes::cheats::dev::Player();
    if (g_watchUntil > 0) {
        char st[96] = {};
        if (chr) fixes::cutsceneskip::MoveStateNameOf(chr, st, sizeof st);
        if (std::strcmp(st, g_lastState) != 0) {
            std::snprintf(g_lastState, sizeof g_lastState, "%s", st);
            logger::Info("GripTest: pull {}: move state {}", g_pullsDone, st);
            if (std::strncmp(st, "GhostHook", 9) == 0) g_sawHook = true;
            if (g_pullStates.size() < 300) g_pullStates += std::string(" ") + st;
        }
        if (now >= g_watchUntil) {
            g_watchUntil = -1;
            bool split = gs::SplitterClicks() != g_splitsBefore;
            const char* what = g_sawHook ? "DEATHGRIP" : split ? "SPLIT" : "NOTHING";
            if (g_sawHook) ++g_zips;
            else if (split) ++g_splits;
            else ++g_noPull;
            logger::Info("GripTest: pull {} result {} (states:{})", g_pullsDone, what, g_pullStates);
            static int shots = 0;
            if (shots < 12) logger::Info("GripTest: SHOT pull_{}", ++shots);
            g_pullResults += std::format(" {}:{}", g_pullsDone, what);
        }
        return;
    }
    if (g_pullsDone >= g_pulls || now - g_pullAt < 4.0 || type == 0) return;
    int slot = gs::ActiveRadialSlot();
    bool instant = gs::InstantSelected();
    if (!instant && slot != 1) return;
    ++g_pullsDone;
    g_pullAt = now;
    g_upAt = now + 0.15;
    g_watchUntil = now + 3.0;
    g_sawHook = false;
    g_splitsBefore = gs::SplitterClicks();
    g_pullStates.clear();
    g_lastState[0] = 0;
    logger::Info("GripTest: pull {}: middle click with {} selected, record type {} valid {}, click pass {}", g_pullsDone,
                 instant ? "Soul Splitter (Deathgrip under it)" : "Deathgrip", type, valid ? 1 : 0, gs::ClickPass());
    SendMiddle(false);
}

bool ReadBytes(const void* p, void* out, size_t n) {
    __try {
        std::memcpy(out, p, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LooksLikePointer(uint64_t v) { return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && (v & 7) == 0; }

std::string ClassOf(uint64_t p) {
    // Record slots are a guess: two ints side by side also pass LooksLikePointer (run28: +0x498 held a counter
    // pair and every read faulted, caught but logged as first-chance exceptions).
    if (!LooksLikePointer(p) || !memory::LooksLikeObject(reinterpret_cast<const void*>(p))) return "";
    return fixes::itemhelp::ItemClassName(reinterpret_cast<void*>(p));
}

void LogTarget(void* gear, int type, bool valid) {
    uint8_t rec[kRecordEnd - kRecordStart] = {};
    std::string hex;
    if (ReadBytes(static_cast<const char*>(gear) + kRecordStart, rec, sizeof rec)) {
        char b[4];
        for (size_t i = 0; i < sizeof rec; ++i) {
            if (i && i % 8 == 0) hex += ' ';
            std::snprintf(b, sizeof b, "%02x", rec[i]);
            hex += b;
        }
    }
    std::string classes;
    for (int off : kPtrOffsets) {
        uint64_t v = 0;
        std::memcpy(&v, rec + (off - kRecordStart), 8);
        std::string cls = ClassOf(v);
        if (!cls.empty()) classes += std::format(" +{:#x} {}", off, cls);
    }
    logger::Info("GripTest: Deathgrip target type {} valid {} (gear {}){}", type, valid ? 1 : 0, gear,
                 classes.empty() ? std::string(" (no objects in the record)") : classes);
    logger::Info("GripTest:   record +0x490: {}", hex);
    static int shots = 0;
    if (shots < 12) logger::Info("GripTest: SHOT target_{}", ++shots);
    std::string& seen = g_typesSeen[type * 2 + (valid ? 1 : 0)];
    if (!classes.empty() && seen.find(classes) == std::string::npos && seen.size() < 600) seen += classes + ";";
}

std::string Summary() {
    std::string s = "targets:";
    if (g_typesSeen.empty()) s += " none";
    for (auto& [k, v] : g_typesSeen) s += std::format(" [type {} valid {}{}{}]", k / 2, k % 2, v.empty() ? "" : ":", v);
    s += "; contexts:";
    if (g_contextsSeen.empty()) s += " none";
    for (auto& [k, v] : g_contextsSeen) s += std::format(" {}x{}", k, v);
    s += "; aimed:";
    if (g_aimSeen2.empty()) s += " nothing";
    for (auto& [k, v] : g_aimSeen2) s += std::format(" [{} states{}]", k, v);
    if (g_pulls) s += std::format("; pulls {}: Deathgrip {}, split {}, nothing {} ({})", g_pullsDone, g_zips, g_splits,
                                  g_noPull, g_pullResults);
    return s;
}

void Finish(const char* verdict, const std::string& why) {
    logger::Info("GripTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void OnTick() {
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && gs::Owner(), now, 30, 2.0 + g_delay)) return;
            g_start = now;
            g_step = Step::Run;
            logger::Info("GripTest: running for {:.0f} s; walk up to the creature, aim at it with Deathgrip, pull it",
                         g_timeout);
            return;
        case Step::Run: {
            if (now - g_start > g_timeout) return Finish("LOGGED", Summary());
            if (!fixes::gamestate::InGameplay()) return;
            void* gear = nullptr;
            int type = -1;
            bool valid = false;
            bool haveRecord = gs::DeathgripTarget(&gear, &type, &valid);
            if (g_pulls) PullTick(now, haveRecord ? type : 0, valid);
            if (haveRecord) {
                if (type != g_type || valid != g_valid) {
                    g_type = type;
                    g_valid = valid;
                    LogTarget(gear, type, valid);
                }
            } else if (g_type != -1) {
                g_type = -1;
                logger::Info("GripTest: no Deathgrip gear found");
            }
            int context = gt::ContextType();
            if (context != g_context) {
                g_context = context;
                ++g_contextsSeen[context];
                logger::Info("GripTest: context type {} (interact prompt; 0 = none)", context);
            }
            int slot = gs::ActiveRadialSlot();
            bool instant = gs::InstantSelected();
            if (slot != g_slot || instant != g_instant) {
                g_slot = slot;
                g_instant = instant;
                logger::Info("GripTest: active gear slot {} (0 Redemption, 1 Deathgrip, 2 Interdiction, 3 Voidwalker), "
                             "Soul Splitter selected by DS2Fix {}",
                             slot, instant ? 1 : 0);
            }
            gt::AimInfo aim = gt::Aim();
            if (aim.steps != g_aimSteps) {
                g_aimSteps = aim.steps;
                g_aimSeen = now;
                if (!g_aiming || aim.item != g_aimItem || aim.state != g_aimState) {
                    g_aiming = true;
                    g_aimItem = aim.item;
                    g_aimState = aim.state;
                    std::string cls = fixes::itemhelp::ItemClassName(aim.item);
                    if (cls.empty()) cls = "?";
                    logger::Info("GripTest: aiming {}: reticle state {} (before {}), game reticle scale {:.2f}", cls,
                                 aim.state, aim.lastState, aim.scale);
                    static int shots = 0;
                    if (shots < 12) logger::Info("GripTest: SHOT aim_{}", ++shots);
                    std::string& states = g_aimSeen2[cls];
                    std::string tag = std::format(" {}", aim.state);
                    if (states.find(tag) == std::string::npos && states.size() < 100) states += tag;
                }
            } else if (g_aiming && now - g_aimSeen > 0.5) {
                g_aiming = false;
                logger::Info("GripTest: aim ended");
            }
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_griptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[160]{};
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
    if (const char* s = std::strstr(buf, "timeout=")) {
        double d = std::atof(s + 8);
        if (d >= 10 && d <= 7200) g_timeout = d;
    }
    if (const char* s = std::strstr(buf, "pull=")) g_pulls = std::clamp(std::atoi(s + 5), 0, 50);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("GripTest: probe on (delay {:.0f} s, timeout {:.0f} s, pulls {})", g_delay, g_timeout, g_pulls);
}
}  // namespace griptest
