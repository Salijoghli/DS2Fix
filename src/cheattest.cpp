// Cheats test probe (see cheattest.h).
//
// Runs on the game thread at the start of each frame (framelimiter tick listener). Input is sent with input::Send like
// a real keyboard / mouse, so the game sees it through its normal raw input path. Riding is gearscroll's mounted flag
// (the gear owner's flag the game's setActiveGear checks). The numbers come from the cheats' own hooks
// (fixes::cheats::test), which see every pip the game takes, with the cheat on or off.

#include "cheattest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace cheattest {
namespace {
namespace gs = fixes::gearscroll;
namespace ct = fixes::cheats::test;

// GameplayCommandId values (table at 0x1402685F8).
constexpr int kCmdBlock = 0x06, kCmdFocus = 0x07, kCmdMount = 0x1D;

bool g_runHorse = true, g_runGun = true, g_runTurnIn = true;
int g_dashKey = 0;  // flag file "dashkey=0x..", else found by trying the candidates below
// Dash candidates, tried in order in the control dash until one makes Despair dash: the riding context's binding of
// GAMEPLAY_BLOCK (evade; the game's MOUNT move list names it) and of GAMEPLAY_FOCUS, then BLOCK's on-foot binding.
// The riding context is the one Mount has its own entry for (2 with the game's bindings); in the default keyboard
// bindings Block has no entry there, and its on-foot key (Left Alt) did not dash in game.
struct DashCandidate {
    int vk;
    const char* what;
};
DashCandidate g_dashTry[3];
int g_dashTries = 0, g_dashIndex = 0;
int g_rideContext = 2;

// ---- input
bool IsMouseVk(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2; }

void SendVk(int vk, bool up) {
    INPUT in{};
    if (IsMouseVk(vk)) {
        in.type = INPUT_MOUSE;
        switch (vk) {
            case VK_LBUTTON: in.mi.dwFlags = up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN; break;
            case VK_RBUTTON: in.mi.dwFlags = up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN; break;
            case VK_MBUTTON: in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN; break;
            default:
                in.mi.dwFlags = up ? MOUSEEVENTF_XUP : MOUSEEVENTF_XDOWN;
                in.mi.mouseData = vk == VK_XBUTTON1 ? XBUTTON1 : XBUTTON2;
        }
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}

// One key press at a time: down now, up after `hold` seconds (released by OnTick).
int g_pressVk = 0;
double g_pressUp = 0;

void Press(int vk, double hold, double now) {
    SendVk(vk, false);
    g_pressVk = vk;
    g_pressUp = now + hold;
}

bool Pressing() { return g_pressVk != 0; }

// ---- the check
enum class Step {
    WaitGameplay, TurnIn, Ride,
    Mount, WaitMounted, Settle,
    HorseControl, HorseRefill, HorseDashes, HorseHold, HorseCheck,
    GunStart, GunControl, GunShots, GunCheck,
    Dismount, WaitDismount, Done
};
Step g_step = Step::WaitGameplay;
double g_t = 0;  // time the current step (or its current action) started
int g_i = 0;     // index within the step
timing::Sustain g_steady;
double g_delay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)
int g_mountKey = 0;
bool g_mounted = false;  // the test summoned Despair (dismiss him at the end)
// Summoning: the Mount key is pressed again while Despair hasn't come (the summon can be refused for a moment, e.g.
// on a cooldown after another test dismissed him, mid-animation, or right after a fight), up to kSummonTries times
// kSummonGap apart, giving up kSummonWait after the first press. If Despair is still standing nearby the same key
// mounts him.
constexpr int kSummonTries = 6;
constexpr double kSummonGap = 5.0, kSummonWait = 30.0;
int g_summonTries = 0;
double g_summonStart = 0;

// Horse part.
ct::HorseDash g_h0{};  // hook counters at the start of the current phase
int g_controlBefore = -1, g_controlAfter = -1, g_controlTaken = 0;
int g_cheatStart = -1;

// Gun part.
ct::GunShots g_g0{};
int g_gunControlBefore = -1, g_gunControlAfter = -1, g_gunCheatStart = -1;

void Go(Step s, double now) {
    g_step = s;
    g_t = now;
    g_i = 0;
}

void Result(const char* part, const char* verdict, const char* why) {
    logger::Info("CheatTest: {} RESULT {} {}", part, verdict, why);
}

// Turn-in awareness of the Lost Relics / Stonebites buttons: reads what the button would do, gives nothing.
void TurnInPart(bool stonebites) {
    const char* part = stonebites ? "turnin-stonebites" : "turnin-relics";
    ct::TurnIn r = ct::ReadTurnIn(stonebites);
    if (!r.available) return Result(part, "FAIL", "no player / inventory (collect cheats not available?)");
    const auto* p = r.parts;
    logger::Info("CheatTest: {}: {}; per type found/held/turned in/would give/of (objective status, required): "
                 "{}/{}/{}/{}/{} ({}, {}), {}/{}/{}/{}/{} ({}, {}), {}/{}/{}/{}/{} ({}, {}); turn-in objective {}",
                 r.which, r.text, p[0].found, p[0].held, p[0].turnedIn, p[0].give, p[0].total, p[0].status, p[0].required,
                 p[1].found, p[1].held, p[1].turnedIn, p[1].give, p[1].total, p[1].status, p[1].required, p[2].found,
                 p[2].held, p[2].turnedIn, p[2].give, p[2].total, p[2].status, p[2].required, r.lastStatus);
    if (!r.questReadable)
        return Result(part, "SKIP", "quest not started in this save (its objectives aren't there): nothing to compare");
    // The plan rests on the objective counting pieces picked up (held ones included) and on the quest's totals.
    char why[200] = "found >= held and required = total for every type, give = total - max(found, held)";
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        const auto& t = p[i];
        int want = t.status == 2 ? 0 : (t.total - (t.found > t.held ? t.found : t.held));
        if (want < 0) want = 0;
        if (t.required != t.total || t.found < t.held || t.give != want) {
            ok = false;
            std::snprintf(why, sizeof why,
                          "type %d: found %d, held %d, required %d vs total %d, give %d vs %d (found < held would mean "
                          "the objective counts something else than pieces picked up)",
                          i, t.found, t.held, t.required, t.total, t.give, want);
            break;
        }
    }
    Result(part, ok ? "PASS" : "FAIL", why);
}

Step AfterHorse() { return g_runGun ? Step::GunStart : Step::Dismount; }

// Riding couldn't start: every part that needs Despair is skipped.
void SkipRiding(const char* why, double now) {
    if (g_runHorse) Result("horse", "SKIP", why);
    if (g_runGun) Result("gun", "SKIP", why);
    Go(Step::Dismount, now);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_pressVk && now >= g_pressUp) {
        SendVk(g_pressVk, true);
        g_pressVk = 0;
    }
    if (Pressing()) return;
    bool riding = gs::Riding();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && gs::Owner(), now, 30, 2.0 + g_delay)) return;
            g_mountKey = fixes::keybinds::BoundKey(kCmdMount);
            if (unsigned ctx = fixes::keybinds::BoundContexts(kCmdMount) & ~3u) {
                g_rideContext = 2;
                while (!(ctx & (1u << g_rideContext))) ++g_rideContext;
            }
            g_dashTries = 0;
            if (g_dashKey) {
                g_dashTry[g_dashTries++] = {g_dashKey, "dashkey from the flag file"};
            } else {
                auto add = [](int vk, const char* what) {
                    if (!vk) return;
                    for (int i = 0; i < g_dashTries; ++i)
                        if (g_dashTry[i].vk == vk) return;
                    g_dashTry[g_dashTries++] = {vk, what};
                };
                add(fixes::keybinds::ContextInput(kCmdBlock, g_rideContext), "Block, riding context");
                add(fixes::keybinds::ContextInput(kCmdFocus, g_rideContext), "Focus, riding context");
                add(fixes::keybinds::GameplayInput(kCmdBlock), "Block, on foot");
            }
            g_dashIndex = 0;
            g_dashKey = g_dashTries ? g_dashTry[0].vk : 0;
            logger::Info("CheatTest: in gameplay; keys (VK): mount {:#x}; riding context {}; dash candidates: {:#x} ({}), "
                         "{:#x} ({}), {:#x} ({}); riding {}",
                         g_mountKey, g_rideContext, g_dashTries > 0 ? g_dashTry[0].vk : 0,
                         g_dashTries > 0 ? g_dashTry[0].what : "-", g_dashTries > 1 ? g_dashTry[1].vk : 0,
                         g_dashTries > 1 ? g_dashTry[1].what : "-", g_dashTries > 2 ? g_dashTry[2].vk : 0,
                         g_dashTries > 2 ? g_dashTry[2].what : "-", riding ? 1 : 0);
            return Go(g_runTurnIn ? Step::TurnIn : Step::Ride, now);
        case Step::TurnIn:
            TurnInPart(false);
            TurnInPart(true);
            return Go(Step::Ride, now);
        case Step::Ride:
            if (!g_runHorse && !g_runGun) return Go(Step::Dismount, now);
            if (riding) return Go(Step::Settle, now);
            if (!g_mountKey) return SkipRiding("no key bound to Mount", now);
            Press(g_mountKey, 0.1, now);
            g_mounted = true;
            g_summonTries = 1;
            g_summonStart = now;
            logger::Info("CheatTest: summoning Despair (try 1 of {})", kSummonTries);
            return Go(Step::WaitMounted, now);
        case Step::WaitMounted:
            if (riding) {
                logger::Info("CheatTest: riding after {:.1f} s ({} {})", now - g_summonStart, g_summonTries,
                             g_summonTries == 1 ? "try" : "tries");
                return Go(Step::Settle, now);
            }
            if (now - g_summonStart >= kSummonWait) {
                g_mounted = false;
                char why[200];
                std::snprintf(why, sizeof why,
                              "Despair did not come after %d tries in %.0f s (summon not allowed here? needs outdoors, "
                              "no fight)",
                              g_summonTries, kSummonWait);
                return SkipRiding(why, now);
            }
            if (now - g_t >= kSummonGap && g_summonTries < kSummonTries) {
                ++g_summonTries;
                logger::Info("CheatTest: Despair not here after {:.0f} s, summoning again (try {} of {})",
                             now - g_summonStart, g_summonTries, kSummonTries);
                Press(g_mountKey, 0.1, now);
                g_t = now;
            }
            return;
        case Step::Settle:  // mount animation
            if (now - g_t < 3.0) return;
            if (!riding) return SkipRiding("not riding any more", now);
            if (!g_runHorse) return Go(AfterHorse(), now);
            if (!ct::Horse().installed) {
                Result("horse", "FAIL", "horse stamina hooks not installed");
                return Go(AfterHorse(), now);
            }
            if (!g_dashKey) {
                Result("horse", "SKIP", "no key bound to Block or Focus; set dashkey=0x.. in the flag file");
                return Go(AfterHorse(), now);
            }
            ct::ForceHorseStamina(false);
            g_h0 = ct::Horse();
            logger::Info("CheatTest: horse control dash with VK {:#x} ({})", g_dashKey, g_dashTry[g_dashIndex].what);
            Press(g_dashKey, 0.1, now);
            return Go(Step::HorseControl, now);
        case Step::HorseControl: {  // one dash with the cheat off (the ini value still applies)
            if (now - g_t < 1.5) return;
            ct::HorseDash h = ct::Horse();
            g_controlTaken = h.taken - g_h0.taken;
            if (g_controlTaken <= 0 && g_dashIndex + 1 < g_dashTries) {  // not the dash: next candidate
                logger::Info("CheatTest: no dash after VK {:#x} ({}), trying VK {:#x} ({})", g_dashKey,
                             g_dashTry[g_dashIndex].what, g_dashTry[g_dashIndex + 1].vk, g_dashTry[g_dashIndex + 1].what);
                g_dashKey = g_dashTry[++g_dashIndex].vk;
                g_h0 = ct::Horse();
                Press(g_dashKey, 0.1, now);
                return Go(Step::HorseControl, now);
            }
            if (g_controlTaken <= 0) {
                char why[200];
                std::snprintf(why, sizeof why, "no dash seen after pressing %d candidate key(s), last VK %#x (set "
                              "dashkey=0x.. in the flag file)", g_dashTries, g_dashKey);
                Result("horse", "FAIL", why);
                return Go(AfterHorse(), now);
            }
            logger::Info("CheatTest: horse dash key is VK {:#x} ({})", g_dashKey, g_dashTry[g_dashIndex].what);
            g_controlBefore = h.pipsBefore;
            g_controlAfter = ct::HorsePips(h.horse);
            logger::Info("CheatTest: horse control dash (cheat off{}): pips {} -> {}", h.kept > g_h0.kept ? ", but on in the ini" : "",
                         g_controlBefore, g_controlAfter);
            return Go(Step::HorseRefill, now);
        }
        case Step::HorseRefill: {  // let the meter recharge so the cheat phase starts full
            int pips = ct::HorsePips(ct::Horse().horse);
            if (pips < g_controlBefore && now - g_t < 12.0) return;
            g_cheatStart = pips;
            logger::Info("CheatTest: horse meter at {} after {:.1f} s; cheat on, 5 dashes and a 3 s held dash", pips, now - g_t);
            ct::ForceHorseStamina(true);
            g_h0 = ct::Horse();
            return Go(Step::HorseDashes, now);
        }
        case Step::HorseDashes:
            if (g_i > 0 && now - g_t < 1.2) return;
            if (g_i == 5) return Go(Step::HorseHold, now);
            Press(g_dashKey, 0.1, now);
            ++g_i;
            g_t = now;
            return;
        case Step::HorseHold:
            if (g_i == 0) {
                Press(g_dashKey, 3.0, now);
                g_i = 1;
                return;
            }
            return Go(Step::HorseCheck, now);
        case Step::HorseCheck: {
            if (now - g_t < 1.0) return;
            ct::HorseDash h = ct::Horse();
            int taken = h.taken - g_h0.taken, kept = h.kept - g_h0.kept, pips = ct::HorsePips(h.horse);
            ct::ForceHorseStamina(false);
            bool controlOk = g_controlAfter == g_controlBefore - 1;
            bool pass = taken >= 3 && kept == taken && pips >= g_cheatStart && g_cheatStart > 0;
            char why[256];
            std::snprintf(why, sizeof why,
                          "control dash pips %d -> %d (%s); cheat on: %d pips taken by the game, %d kept, meter %d -> %d",
                          g_controlBefore, g_controlAfter, controlOk ? "lost one, as without the cheat" : "UNEXPECTED",
                          taken, kept, g_cheatStart, pips);
            Result("horse", pass ? "PASS" : "FAIL", why);
            return Go(AfterHorse(), now);
        }
        case Step::GunStart:  // on Despair the active gear is Redemption; middle click fires it (as in horsetest)
            if (now - g_t < 1.0) return;
            if (!riding) {
                Result("gun", "SKIP", "not riding (Redemption is fired from Despair in this test)");
                return Go(Step::Dismount, now);
            }
            if (!ct::Gun().installed) {
                Result("gun", "FAIL", "unlimited ammo hooks not installed");
                return Go(Step::Dismount, now);
            }
            ct::ForceUnlimitedAmmo(false);
            g_g0 = ct::Gun();
            Press(VK_MBUTTON, 0.08, now);
            return Go(Step::GunControl, now);
        case Step::GunControl: {  // one shot with the cheat off (the ini value still applies)
            if (now - g_t < 1.2) return;
            ct::GunShots g = ct::Gun();
            if (g.shots <= g_g0.shots) {
                Result("gun", "FAIL", "no shot seen after a middle click (is Redemption the active gear? ammo left?)");
                return Go(Step::Dismount, now);
            }
            g_gunControlBefore = g.ammoBefore;
            g_gunControlAfter = ct::GunAmmo(g.gun);
            logger::Info("CheatTest: gun control shot (cheat off{}): ammo {} -> {}", g.kept > g_g0.kept ? ", but on in the ini" : "",
                         g_gunControlBefore, g_gunControlAfter);
            ct::ForceUnlimitedAmmo(true);
            g_g0 = ct::Gun();
            g_gunCheatStart = ct::GunAmmo(g.gun);
            return Go(Step::GunShots, now);
        }
        case Step::GunShots:  // 0.7 s apart: above the gun's 0.333 s cooldown
            if (g_i > 0 && now - g_t < 0.7) return;
            if (g_i == 5) return Go(Step::GunCheck, now);
            Press(VK_MBUTTON, 0.08, now);
            ++g_i;
            g_t = now;
            return;
        case Step::GunCheck: {
            if (now - g_t < 1.0) return;
            ct::GunShots g = ct::Gun();
            int shots = g.shots - g_g0.shots, kept = g.kept - g_g0.kept, ammo = ct::GunAmmo(g.gun);
            int heat = g.heatAdds - g_g0.heatAdds, heatKept = g.heatKept - g_g0.heatKept;
            ct::ForceUnlimitedAmmo(false);
            bool pass = shots >= 3 && kept == shots && heatKept == heat && ammo >= g_gunCheatStart && ammo > 0;
            char why[300];
            std::snprintf(why, sizeof why,
                          "control shot ammo %d -> %d (%s); cheat on: %d shots, %d kept full, ammo %d -> %d, overheat "
                          "added by %d shots, %d kept at none",
                          g_gunControlBefore, g_gunControlAfter,
                          g_gunControlAfter < g_gunControlBefore ? "went down, as without the cheat" : "UNEXPECTED", shots,
                          kept, g_gunCheatStart, ammo, heat, heatKept);
            Result("gun", pass ? "PASS" : "FAIL", why);
            return Go(Step::Dismount, now);
        }
        case Step::Dismount:
            if (!g_mounted || !riding) {
                g_step = Step::Done;
                logger::Info("CheatTest: done");
                return;
            }
            Press(g_mountKey, 0.1, now);
            return Go(Step::WaitDismount, now);
        case Step::WaitDismount:
            if (riding && now - g_t < 6.0) return;
            logger::Info("CheatTest: done ({})", riding ? "still riding" : "dismounted");
            g_step = Step::Done;
            return;
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_cheattest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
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
    // Part names in the flag file pick the parts; none named = all of them.
    bool any = std::strstr(buf, "horse") || std::strstr(buf, "gun") || std::strstr(buf, "turnin");
    if (any) {
        g_runHorse = std::strstr(buf, "horse") != nullptr;
        g_runGun = std::strstr(buf, "gun") != nullptr;
        g_runTurnIn = std::strstr(buf, "turnin") != nullptr;
    }
    if (const char* s = std::strstr(buf, "dashkey=")) g_dashKey = static_cast<int>(std::strtol(s + 8, nullptr, 0));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("CheatTest: probe on (parts: turnin {}, horse {}, gun {})", g_runTurnIn ? "yes" : "no",
                 g_runHorse ? "yes" : "no", g_runGun ? "yes" : "no");
}
}  // namespace cheattest
