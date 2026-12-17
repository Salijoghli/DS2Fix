// Right click leaves a conversation (see dialogexittest.h).
#include "dialogexittest.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "fixes/devtools.h"
#include "fixes/dialogexit.h"
#include "fixes/dialogskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "input.h"
#include "log.h"
#include "probedelay.h"
#include "timing.h"

namespace dialogexittest {
namespace {
// NPCs to talk to (spawn points from media/worlds.bin; the goto spot ~65 units in front, inside the interact reach).
// Vulgrim: with new stock his talk opens the shop at once ("new items" line, no topic choice: regression run
// 2026-12-15); the shop is closed and he is talked to a second time (so far he then faced away: context type 0).
// Tri-Stone's Thane / Muria / Alya walk around: in the 2026-12-15 runs one of Muria / Thane was at the spot each time,
// not always the same one. Thane first: his greeting shows the topics while he still speaks. Tried in order; a window
// other than the topic choice, or nothing, goes on to the next round / NPC.
struct Npc {
    const char* name;
    const char* go;  // goto= argument
    float pos[3];    // the NPC's spawn point
};
constexpr Npc kNpcs[] = {
    {"Vulgrim", "Z1_OS_RN_5B/-15490,-19700,12680", {-15424.5f, -19716.5f, 12682.9f}},
    {"Thane", "Z1_Twn_Rm02/3130,-14944,14085", {3199.0f, -14944.0f, 14081.0f}},
    {"Muria", "Z1_Twn_Rm02/687,-19085,14469", {622.0f, -19085.0f, 14469.0f}},
    {"Alya", "Z1_Twn_Rm02/5839,-18945,14469", {5904.0f, -18945.0f, 14469.0f}},
};
constexpr int kRounds = 2;  // talks per NPC (a shop that opened first is closed in between)
constexpr int kNpcCount = static_cast<int>(sizeof kNpcs / sizeof kNpcs[0]);
constexpr double kNear = 150, kTalkEvery = 3, kSteady = 0.5, kOptionsWait = 1.5, kGoneWait = 5, kTravelWait = 60;
constexpr double kLineWait = 30;
constexpr int kMaxTalks = 3;
// kGoneWait: a Back the game takes ends the conversation in 0.04-0.3 s. While the NPC's last line still runs the topics
// are up early and the game ignores every Back (docs/development.md), so the click waits for the line's end
// (kLineWait at most) and kOptionsWait after it.

enum class Step { Delay, Travel, Talk, Options, Click, Gone, Close, Done };
Step g_step = Step::Delay;
double g_delay = 3, g_timeout = 900, g_first = -1, g_start = -1, g_stepAt = 0, g_talkAt = -100, g_upSince = -1;
double g_lineAt = 0;   // when the line still running was first seen
bool g_go = true, g_escDown = false;
bool g_spoke = false;  // the topics came up early, over a line
int g_talks = 0, g_npc = -1, g_escapes = 0, g_round = 0;
unsigned g_backs0 = 0;
std::string g_tried;
std::string g_verdict, g_why;  // the result, logged once the menus are closed

void Go(Step s, double now);
// The result; any menu still open (a shop, the trainer, a conversation) is closed with Esc first, so the next part of
// the session finds gameplay.
void Result(const char* r, const std::string& why, double now) {
    g_verdict = r;
    g_why = why;
    // Before the clean-up below: its own Esc / E presses end a conversation too and must not read as a late end.
    logger::Info("DialogExitTest: verdict {} ({}); closing what is still open", r, why);
    g_escapes = 0;
    Go(Step::Close, now);
}
bool SendMouseRight(bool up) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN;
    return input::Send(in);
}
bool SendKey(WORD scan, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    return input::Send(in);
}
constexpr WORD kEsc = 0x01, kE = 0x12;  // E: the interact key, the game's UI cancel in a conversation
WORD g_closeKey = kEsc;

// Death's distance from the NPC's spot, -1 when not in the first world (or no player).
double Distance(const Npc& n) {
    std::string world;
    float p[3];
    if (!fixes::devtools::Where(world, p) || _stricmp(world.c_str(), "World") != 0) return -1;
    return std::sqrt(std::pow(p[0] - n.pos[0], 2) + std::pow(p[1] - n.pos[1], 2) + std::pow(p[2] - n.pos[2], 2));
}
const char* Window() {
    const char* w = fixes::gamestate::ActiveWindowName();
    return w ? w : "";
}
// A window over the game that isn't the HUD (shop, trainer, pause menu, ...).
bool MenuUp() { return fixes::gamestate::InMenu(); }

void Go(Step s, double now) {
    g_step = s;
    g_stepAt = now;
}

// The next NPC (travel queued), false when none is left.
bool NextNpc(double now) {
    if (++g_npc >= kNpcCount || !g_go) return false;
    const Npc& n = kNpcs[g_npc];
    bool ok = fixes::devtools::Queue(std::string("goto=") + n.go);
    logger::Info("DialogExitTest: travel to {} ({}) {}", n.name, n.go, ok ? "queued" : "NOT queued");
    if (!ok) return false;
    g_talks = 0;
    g_round = 1;
    g_talkAt = -100;
    g_upSince = -1;
    Go(Step::Travel, now);
    return true;
}
void NoTalk(const std::string& what, double now) {
    g_tried += (g_tried.empty() ? "" : "; ") + what;
    logger::Info("DialogExitTest: {}", what);
    if (MenuUp()) {  // close it first, then the next NPC
        g_verdict.clear();
        g_escapes = 0;
        return Go(Step::Close, now);
    }
    if (!NextNpc(now)) Result("SKIP", "no topic choice from any NPC: " + g_tried, now);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_start < 0) g_start = now;
    bool play = !fixes::framelimiter::Loading() && fixes::gamestate::InGameplay();
    double t = now - g_stepAt;
    namespace de = fixes::dialogexit;
    switch (g_step) {
        case Step::Delay:
            if (now - g_start > g_delay + g_timeout) return Result("SKIP", "no gameplay in time", now);
            if (g_first < 0) {  // delay= counts wall time from the first gameplay frame (as shoptest / renametest)
                if (!play) return;
                g_first = now;
            }
            if (!play || now - g_first < g_delay) return;
            if (!g_go) return Go(Step::Talk, now);
            if (!NextNpc(now)) return Result("SKIP", "the dev toolkit took no travel (DS2Fix_devtest at launch?)", now);
            return;
        case Step::Travel: {
            double d = Distance(kNpcs[g_npc]);
            if (play && d >= 0 && d < kNear && fixes::devtools::Pending() == 0 && fixes::devtools::Busy().empty()) {
                logger::Info("DialogExitTest: Death {:.0f} units from {}'s spot", d, kNpcs[g_npc].name);
                return Go(Step::Talk, now);
            }
            if (t > kTravelWait)
                return NoTalk(std::format("{}: Death not next to the spot after {:.0f} s (distance {:.0f})",
                                          kNpcs[g_npc].name, kTravelWait, d), now);
            return;
        }
        case Step::Talk: {
            const char* who = g_go ? kNpcs[g_npc].name : "the NPC";
            bool up = de::ConversationUp() && !MenuUp();
            if (up && g_upSince < 0) g_upSince = now;
            if (!up) g_upSince = -1;
            if (up && now - g_upSince >= kSteady) {
                logger::Info("DialogExitTest: {}: topic choice up after {} interact(s)", who, g_talks);
                g_spoke = false;
                return Go(Step::Options, now);
            }
            const char* w = Window();
            bool transition = std::strstr(w, "transitionscreen") != nullptr;  // on the way into a conversation or shop
            if (MenuUp() && !transition && t > 1.0 && now - g_talkAt > 1.0)
                return NoTalk(std::format("{}: {} instead of a topic choice", who, Window()), now);
            if (!play || now - g_talkAt < kTalkEvery || up) return;
            if (g_talks >= kMaxTalks)
                return NoTalk(std::format("{}: no conversation after {} interacts (context type {})", who, g_talks,
                                          fixes::gun::test::ContextType()), now);
            g_talkAt = now;
            ++g_talks;
            logger::Info("DialogExitTest: {}: interact {} ({}, context type {})", who, g_talks,
                         fixes::gun::test::Interact() ? "used" : "did nothing", fixes::gun::test::ContextType());
            return;
        }
        case Step::Options:
            if (fixes::dialogskip::EarlyWheel()) {
                if (!g_spoke) {
                    g_spoke = true;
                    g_lineAt = now;
                    logger::Info("DialogExitTest: the NPC still speaks (early topics): the click waits for the line's end");
                }
                g_stepAt = now;
                if (now - g_lineAt > kLineWait)
                    Result("FAIL", std::format("the NPC's line didn't end in {:.0f} s", kLineWait), now);
                return;
            }
            if (t < kOptionsWait) return;
            if (!de::ConversationUp() || MenuUp())
                return NoTalk(std::format("{}: the topic choice went away by itself ({})", kNpcs[std::max(g_npc, 0)].name,
                                          Window()), now);
            logger::Info("DialogExitTest: SHOT dialogexit_options");
            g_backs0 = de::Backs();
            if (!SendMouseRight(false)) return Result("SKIP", "input could not be sent", now);
            return Go(Step::Click, now);
        case Step::Click:
            if (t < 0.1) return;
            SendMouseRight(true);
            return Go(Step::Gone, now);
        case Step::Gone: {
            bool backs = de::Backs() > g_backs0;
            if (backs && !de::ConversationUp() && play && t > 0.3) {
                logger::Info("DialogExitTest: SHOT dialogexit_after");
                return Result("PASS", std::format("{}: the right click became the conversation's Back; gameplay again "
                                                  "{:.1f} s after the click{}", kNpcs[std::max(g_npc, 0)].name, t,
                                                  g_spoke ? " (made once his line was over)" : ""), now);
            }
            if (t < kGoneWait) return;
            return Result("FAIL", std::format("{} {:.0f} s after the right click (DS2Fix Back calls {}, window {})",
                                              de::ConversationUp() ? "conversation still up" : "no gameplay", kGoneWait,
                                              de::Backs() - g_backs0, Window()), now);
        }
        case Step::Close: {  // Esc (a shop / menu) or E (a conversation), up to 6 presses, then the result or next NPC
            bool open = MenuUp() || de::ConversationUp();
            if (g_escDown) {
                if (t < 0.15) return;
                SendKey(g_closeKey, true);
                g_escDown = false;
                g_stepAt = now;
                return;
            }
            if (open && t > 1.2 && g_escapes < 6) {
                g_closeKey = MenuUp() ? kEsc : kE;
                SendKey(g_closeKey, false);
                g_escDown = true;
                ++g_escapes;
                g_stepAt = now;
                return;
            }
            if (open && g_escapes < 6) return;
            if (open) logger::Info("DialogExitTest: still in {} after 6 Esc / E presses", Window());
            if (g_verdict.empty()) {  // closed the wrong window: the same NPC once more, then the next
                if (g_go && g_round < kRounds && g_npc >= 0 && g_npc < kNpcCount) {
                    ++g_round;
                    g_talks = 0;
                    g_talkAt = now - kTalkEvery + 1.0;  // talk again a second after the window closed
                    g_upSince = -1;
                    logger::Info("DialogExitTest: {}: talking again (round {})", kNpcs[g_npc].name, g_round);
                    return Go(Step::Talk, now);
                }
                if (!NextNpc(now)) {
                    g_verdict = "SKIP";
                    g_why = "no topic choice from any NPC: " + g_tried;
                } else {
                    return;
                }
            }
            logger::Info("DialogExitTest: RESULT {} {}", g_verdict, g_why);
            g_step = Step::Done;
            return;
        }
        case Step::Done:
            return;
    }
}

double Option(const char* buf, const char* key, double lo, double hi, double def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double n = std::atof(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_dialogexittest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (!probedelay::Read("DialogExitTest", buf, g_delay)) return;
    g_timeout = Option(buf, "timeout=", 30, 3600, 900);
    g_go = Option(buf, "go=", 0, 1, 1) > 0;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("DialogExitTest: probe on: delay {:.0f} s after the first gameplay, {}", g_delay,
                 g_go ? "travels to Tri-Stone's NPCs" : "Death next to an NPC already (go=0)");
}
}  // namespace dialogexittest
