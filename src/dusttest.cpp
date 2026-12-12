// Dust / Despair probe (see dusttest.h).
//
// Dust is the script class dust/dust (a Crow). Still for ~30 s (its wander behavior's checkPlayerIdle counts seconds of
// isOwnerIdling) he switches to DustPlayerIdleBehavior, flies to Death and perches on him (landOnOwnerStart: an entry
// in the world's attachment map, child Dust); its checkPlayerMove (every 0.1 s) sends him back to his default behavior
// once isOwnerIdling is false (OwnerTakeOff: the take-off animation, detachCrow 0.33 s later, then a fly to his next
// target). The probe finds him in that map once he perches and keeps a reference to him for the rest of the run.

#include "dusttest.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/appearance.h"
#include "fixes/devtools.h"
#include "fixes/dust.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "fixes/keymove.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "scriptvm.h"
#include "timing.h"

namespace dusttest {
namespace {
namespace gs = fixes::gearscroll;

constexpr int kCmdMount = 0x1D;
constexpr int kGetPosSlot = 0x70;  // WorldObject vtable: getPosition(this, Vector3* out)
using GetPos_t = float*(__fastcall*)(void*, float*);
using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;

double g_delay = 0, g_idleMax = 90, g_move = 5, g_after = 8;
int g_rounds = 3;
bool g_padAtStart = false;

enum class Step { WaitGameplay, Mount, WaitMounted, WaitLand, Settle, Move, After, Done };
Step g_step = Step::WaitGameplay;
double g_t = 0;
timing::Sustain g_steady;
int g_mountKey = 0;
bool g_down = false;
int g_round = 0;  // 1-based while running
const char* g_how = "";
bool g_usePad = false;

void* g_dust = nullptr;  // a reference is held (refcount +8)
void* g_pairs[512][2];

// Per round
double g_lastLog = 0, g_lastScan = 0, g_lastIdleLog = 0, g_moveT0 = 0;
bool g_wasAttached = false;
double g_letGo = -1;              // seconds after the move began when Dust stopped hanging on Death
double g_stuckFor = 0, g_stuckMax = 0;
float g_maxDist = 0, g_endDist = 0;
float g_prevDust[3] = {}, g_prevDeath[3] = {};
bool g_havePrev = false;
double g_prevT = 0;
int g_shot = 0;
std::string g_fails;
int g_roundsDone = 0;

void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool GetPos(void* obj, float* out) {
    if (!obj) return false;
    __try {
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + kGetPosSlot);
        fn(obj, out);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float Dist(const float* a, const float* b) {
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void Pad(float ly) {
    XINPUT_GAMEPAD g{};
    g.sThumbLY = static_cast<SHORT>(32767 * ly);
    input::SetFakePad(&g);
}

void Forward(bool on) {
    if (g_usePad) Pad(on ? 1.0f : 0.0f);
    else SendVk('W', !on);
}

// Dust's object and what he hangs on now (nullptr: nothing). Finds him (script class dust/...) the first time he is in
// the attachment map. Game thread.
void* ScanDust(void* player, bool& found) {
    found = false;
    int n = fixes::appearance::AttachmentPairs(player, g_pairs, 512);
    if (n < 0) return nullptr;
    for (int i = 0; i < n; ++i) {
        void* child = g_pairs[i][0];
        if (g_dust ? child != g_dust : fixes::itemhelp::ItemClassName(child).rfind("dust/", 0) != 0) continue;
        if (!g_dust) {
            g_dust = child;
            _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(child) + 8));
            logger::Info("DustTest: Dust found in the attachment map: {} at {}", fixes::itemhelp::ItemClassName(child),
                         child);
        }
        found = true;
        return g_pairs[i][1];
    }
    return nullptr;
}

std::string Label(void* obj, void* player) {
    if (!obj) return "nothing";
    if (obj == player) return "Death";
    std::string c = fixes::itemhelp::ItemClassName(obj);
    return c.empty() ? "?" : c;
}

void Go(Step s, double now) {
    g_step = s;
    g_t = now;
    g_down = false;
}

void Finish(const char* verdict, const std::string& why) {
    logger::Info("DustTest: RESULT {} {}", verdict, why);
    if (g_usePad) Pad(0);
    g_step = Step::Done;
}

void StartRound(double now) {
    ++g_round;
    g_usePad = g_round == 3 && g_padAtStart;
    bool smooth = !(g_round == 2);
    fixes::keymove::SetSmoothForTest(smooth);
    g_how = g_usePad ? "the virtual pad's left stick" : smooth ? "W, DS2Fix keyboard smoothing on" : "W, smoothing off";
    logger::Info("DustTest: round {} ({}): standing still until Dust perches on Death (up to {:.0f} s)", g_round, g_how,
                 g_idleMax);
    g_lastIdleLog = now;
    Go(Step::WaitLand, now);
}

void Sample(double now, void* player, bool force) {
    float pd[3], pc[3];
    bool okD = GetPos(player, pd);
    bool okC = GetPos(g_dust, pc);
    bool attached = false;
    void* parent = ScanDust(player, attached);
    double t = now - g_moveT0;
    if (!okD || !okC) return;
    float d = Dist(pd, pc);
    if (g_step == Step::Move) {
        g_maxDist = std::max(g_maxDist, d);
        if (g_wasAttached && !attached && g_letGo < 0) g_letGo = t;
        // stuck: Dust moved under 30 units/s while Death moved over 150 units/s and Dust is not on him
        if (g_havePrev && now > g_prevT) {
            double dt = now - g_prevT;
            double vDust = Dist(pc, g_prevDust) / dt, vDeath = Dist(pd, g_prevDeath) / dt;
            bool stuck = vDeath > 150 && vDust < 30 && d > 60;
            g_stuckFor = stuck ? g_stuckFor + dt : 0;
            g_stuckMax = std::max(g_stuckMax, g_stuckFor);
        }
    }
    g_endDist = d;
    bool every = t < 1.5 && g_step == Step::Move;
    if (force || every || now - g_lastLog >= 0.1) {
        g_lastLog = now;
        logger::Info("DustTest: r{} {} t {:+.2f} Death {:.0f},{:.0f},{:.0f} Dust {:.0f},{:.0f},{:.0f} dist {:.0f} on {}"
                     "{} riding {}",
                     g_round, g_step == Step::Move ? "move" : "after", t, pd[0], pd[1], pd[2], pc[0], pc[1], pc[2], d,
                     Label(parent, player), attached ? "" : " (free)", gs::Riding() ? 1 : 0);
    }
    std::memcpy(g_prevDust, pc, sizeof pc);
    std::memcpy(g_prevDeath, pd, sizeof pd);
    g_havePrev = true;
    g_prevT = now;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    void* player = Player();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && player && !fixes::devtools::ProbeRunning(), now, 30,
                                 3.0 + g_delay))
                return;
            g_mountKey = fixes::keybinds::BoundKey(kCmdMount);
            logger::Info("DustTest: in gameplay; mount key {:#x}, riding {}, virtual pad {}", g_mountKey,
                         gs::Riding() ? 1 : 0, g_padAtStart ? "plugged in at start" : "no");
            if (gs::Riding()) StartRound(now);
            else if (!g_mountKey) Finish("SKIP", "no key bound to Mount");
            else Go(Step::Mount, now);
            return;
        case Step::Mount:
            if (!g_down) {
                SendVk(g_mountKey, false);
                g_down = true;
                g_t = now;
            } else if (now - g_t >= 0.1) {
                SendVk(g_mountKey, true);
                Go(Step::WaitMounted, now);
            }
            return;
        case Step::WaitMounted:
            if (gs::Riding()) {
                if (now - g_t < 3.0) return;  // the mount animation
                logger::Info("DustTest: riding Despair");
                StartRound(now);
            } else if (now - g_t > 12.0) {
                Finish("SKIP", "Despair did not come");
            }
            return;
        case Step::WaitLand: {
            if (now - g_lastScan < 0.25) return;
            g_lastScan = now;
            bool attached = false;
            void* parent = ScanDust(player, attached);
            if (now - g_lastIdleLog >= 5.0) {
                g_lastIdleLog = now;
                float pd[3], pc[3];
                bool okD = GetPos(player, pd), okC = GetPos(g_dust, pc);
                logger::Info("DustTest: r{} waiting {:.0f} s, Dust {}{}", g_round, now - g_t,
                             !g_dust ? "not found yet" : attached ? "hangs on " : "free",
                             !g_dust || attached ? (attached ? Label(parent, player) : std::string())
                                                 : (okD && okC ? ", " + std::to_string(int(Dist(pd, pc))) + " away" : ""));
            }
            if (attached && (parent == player || gs::Riding())) {
                logger::Info("DustTest: r{} Dust perched after {:.1f} s still, on {}", g_round, now - g_t,
                             Label(parent, player));
                Go(Step::Settle, now);
            } else if (now - g_t > g_idleMax) {
                if (g_roundsDone == 0) return Finish("SKIP", "Dust never perched on Death");
                g_fails += " r" + std::to_string(g_round) + ": no landing within the wait;";
                return Finish(g_fails.empty() ? "PASS" : "FAIL", "rounds " + std::to_string(g_roundsDone) + ";" + g_fails);
            }
            return;
        }
        case Step::Settle:
            if (now - g_t < 2.0) return;
            g_wasAttached = true;
            g_letGo = -1;
            g_stuckFor = g_stuckMax = 0;
            g_maxDist = 0;
            g_havePrev = false;
            g_shot = 0;
            g_moveT0 = now;
            Sample(now, player, true);
            Forward(true);
            Go(Step::Move, now);
            return;
        case Step::Move: {
            double t = now - g_t;
            if (g_usePad) Pad(1.0f);  // keep the stick held
            Sample(now, player, false);
            static constexpr double kShots[] = {0.5, 1.5, 3.0};
            if (g_shot < 3 && t >= kShots[g_shot]) logger::Info("DustTest: SHOT dust_{}_{}", g_round, g_shot++);
            if (t >= g_move) {
                Forward(false);
                Go(Step::After, now);
            }
            return;
        }
        case Step::After: {
            Sample(now, player, false);
            if (now - g_t < g_after) return;
            bool carried = g_letGo < 0 && g_maxDist < 150;  // stayed perched, carried along
            bool ok = carried || (g_letGo >= 0 && g_letGo <= 1.0 && g_stuckMax <= 1.5);
            logger::Info("DustTest: r{} summary ({}): let go of Death {}, stuck in place up to {:.1f} s while Death moved, "
                         "farthest {:.0f}, {:.0f} away {:.0f} s after stopping -> {}",
                         g_round, g_how, g_letGo < 0 ? std::string("never") : "at +" + std::to_string(g_letGo).substr(0, 4) + " s",
                         g_stuckMax, g_maxDist, g_endDist, g_after, carried ? "stayed perched, carried along" : ok ? "followed" : "LEFT BEHIND");
            if (!ok) g_fails += " r" + std::to_string(g_round) + " (" + g_how + ") left behind;";
            ++g_roundsDone;
            if (g_round >= g_rounds) {
                fixes::keymove::SetSmoothForTest(true);
                return Finish(g_fails.empty() ? "PASS" : "FAIL",
                              "rounds " + std::to_string(g_roundsDone) + (g_fails.empty() ? ", Dust followed in all" : ";" + g_fails));
            }
            StartRound(now);
            return;
        }
        case Step::Done:
            return;
    }
}

// ---- call mode (call=1): presses the Dust call (GAMEPLAY_WATCHER) on foot and on Despair, the Dust fix on and off,
// and logs Dust's state every 0.5 s (found through Death's script member Crow, else the attachment map).
constexpr int kCmdWatcher = 0x0F;
bool g_callMode = false;
int g_cstep = 0;
double g_ct = 0, g_clog = 0, g_cpress = -1;
bool g_cfirst = true;

void* CallDust(void* player) {
    bool has = false, isNull = true;
    void* crow = scriptvm::MemberObject(player, "Crow", &has, &isNull);
    if (g_cfirst) {
        g_cfirst = false;
        logger::Info("DustTest: Death's member Crow: {} ({}){}", has ? "yes" : "no", crow ? scriptvm::ClassName(crow) : "",
                     isNull ? " null" : "");
    }
    if (crow) {
        if (!g_dust) {
            g_dust = crow;  // keep the reference
            logger::Info("DustTest: Dust {} at {} (from Death's Crow)", scriptvm::ClassName(crow), crow);
        } else {
            if (crow != g_dust) logger::Info("DustTest: Death's Crow is another object now: {}", crow);
            scriptvm::Release(crow);
        }
    }
    bool attached = false;
    ScanDust(player, attached);
    return g_dust;
}

void CallLog(void* player, const char* tag) {
    float pd[3]{}, pc[3]{};
    bool okD = GetPos(player, pd);
    void* d = CallDust(player);
    if (!d) {
        logger::Info("DustTest: {} Dust not found; riding {}", tag, gs::Riding() ? 1 : 0);
        return;
    }
    bool okC = GetPos(d, pc);
    std::string state;
    int rc = scriptvm::Call0(d, "getScriptState", &state);
    bool hb = false, bn = true, ht = false, tn = true, hd = false, dn = true;
    void* beh = scriptvm::MemberObject(d, "Behavior", &hb, &bn);
    void* def = scriptvm::MemberObject(d, "DefaultBehavior", &hd, &dn);
    if (beh) scriptvm::Release(scriptvm::MemberObject(beh, "Target", &ht, &tn));
    std::string summon;
    void* se = scriptvm::MemberValue(d, "SummonEnabled");
    bool hs = false, sn = true;
    void* hide = scriptvm::MemberObject(d, "InMainCinematic", &hs, &sn);
    scriptvm::Release(hide);
    bool attached = false;
    void* parent = ScanDust(player, attached);
    logger::Info("DustTest: {} state {} behavior {} target {} default {} dist {} {}; riding {} fix {}{}", tag,
                 rc == 0 ? state : "?" + std::to_string(rc), beh ? scriptvm::ClassName(beh) : "null",
                 !ht ? "-" : tn ? "null" : "set", def ? scriptvm::ClassName(def) : "null",
                 okD && okC ? std::to_string(int(Dist(pd, pc))) : std::string("?"),
                 attached ? "on " + Label(parent, player) : std::string("free"), gs::Riding() ? 1 : 0,
                 fixes::dust::Enabled() ? "on" : "off", se ? "" : " (no SummonEnabled)");
    scriptvm::Release(se);
    scriptvm::Release(beh);
    scriptvm::Release(def);
}

void PressCall(double now, const char* why) {
    int key = fixes::keybinds::BoundKey(kCmdWatcher);
    logger::Info("DustTest: CALL {} (key {:#x})", why, key);
    if (key) SendVk(key, false);
    else logger::Info("DustTest: no key bound to the Dust call");
    g_cpress = now;
}

// Steps: 0 wait gameplay; 1 on foot, fix on: watch, call; 2 mount; 3 on Despair, fix on: call; 4 travel to the
// second area (call2=<region>); 5 there, fix on: call; 6 there, fix off: call; 8 done. The call key is held 0.6 s.
std::string g_area2 = "Z5_WS_Rm01";
void CallTick() {
    double now = timing::Seconds();
    void* player = Player();
    if (g_cpress >= 0 && now - g_cpress >= 0.6) {
        int key = fixes::keybinds::BoundKey(kCmdWatcher);
        if (key) SendVk(key, true);
        g_cpress = -1;
    }
    if (g_cstep == 0) {
        if (!g_steady.Update(fixes::gamestate::InGameplay() && player && !fixes::devtools::ProbeRunning(), now, 30,
                             3.0 + g_delay))
            return;
        logger::Info("DustTest: call mode in gameplay; call key {:#x}, mount key {:#x}, riding {}",
                     fixes::keybinds::BoundKey(kCmdWatcher), fixes::keybinds::BoundKey(kCmdMount), gs::Riding() ? 1 : 0);
        g_cstep = 1;
        g_ct = now;
        g_mountKey = fixes::keybinds::BoundKey(kCmdMount);
        return;
    }
    if (g_cstep >= 8) return;
    static const char* kTags[] = {"", "foot-on", "mount", "horse-on", "travel", "area2-on", "area2-off", "", "end"};
    if (now - g_clog >= 0.5) {
        g_clog = now;
        if (fixes::gamestate::InGameplay()) CallLog(player, kTags[g_cstep]);
    }
    double t = now - g_ct;
    auto next = [&](int s) {
        g_cstep = s;
        g_ct = now;
        g_down = false;
    };
    switch (g_cstep) {
        case 1:
            if (!g_down && t >= 10) { PressCall(now, "on foot, fix on"); g_down = true; }
            if (t >= 22) next(2);
            return;
        case 2:
            if (!g_down && g_mountKey) { SendVk(g_mountKey, false); g_down = true; }
            if (g_down && t >= 0.1 && t < 0.2) SendVk(g_mountKey, true);
            if (t >= 6) {
                logger::Info("DustTest: riding {}", gs::Riding() ? 1 : 0);
                next(3);
            }
            return;
        case 3:
            if (!g_down && t >= 4) { PressCall(now, "on Despair, fix on"); g_down = true; }
            if (t >= 18) {
                logger::Info("DustTest: travel to {}", g_area2);
                fixes::devtools::Queue("goto=" + g_area2);
                next(4);
            }
            return;
        case 4:  // the travel, then gameplay for 8 s
            if (!fixes::gamestate::InGameplay() || fixes::devtools::Pending() || !fixes::devtools::Busy().empty()) g_ct = now;
            if (t >= 8) next(5);
            return;
        case 5:
            if (!g_down && t >= 1) { PressCall(now, "second area, fix on"); g_down = true; }
            if (t >= 16) next(6);
            return;
        case 6:
            if (!g_down && t >= 1) { fixes::dust::SetEnabled(false); PressCall(now, "second area, fix off"); g_down = true; }
            if (t >= 16) {
                fixes::dust::SetEnabled(true);
                logger::Info("DustTest: RESULT DONE call mode");
                next(8);
            }
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_dusttest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    auto num = [&](const char* key, double& v, double lo, double hi) {
        if (const char* s = std::strstr(buf, key)) {
            double d = std::atof(s + std::strlen(key));
            if (d >= lo && d <= hi) v = d;
        }
    };
    num("delay=", g_delay, 0, 1200);
    num("idle=", g_idleMax, 10, 300);
    num("move=", g_move, 1, 30);
    num("after=", g_after, 1, 60);
    double r = g_rounds;
    num("rounds=", r, 1, 4);
    g_rounds = static_cast<int>(r);
    g_padAtStart = GetFileAttributesW((gameDir + L"DS2Fix_padtest").c_str()) != INVALID_FILE_ATTRIBUTES;
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    double call = 0;
    num("call=", call, 0, 1);
    g_callMode = call > 0;
    fixes::framelimiter::AddTickListener(g_callMode ? &CallTick : &OnTick);
    logger::Info("DustTest: probe on, {} rounds, landing wait up to {:.0f} s, move {:.0f} s, after {:.0f} s", g_rounds,
                 g_idleMax, g_move, g_after);
}
}  // namespace dusttest
