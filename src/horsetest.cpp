// Horse / Redemption test probe (see horsetest.h).
//
// Riding: gearscroll's mounted flag (the gear owner's flag the game's setActiveGear checks). Active gear: its radial
// slot (0 = Redemption). Shots: the gun's script updates the HUD after each shot (gear_gun updateHudAmmo ->
// hud updateGearGunAmmo -> hudcanvas GunPips_SetAmmo(ammo)); every drop of that value is a shot. Input is sent with
// input::Send like a real mouse / keyboard, on the game thread at the start of a frame, so the game sees it through
// its normal raw input path (and DS2Fix's own filters see it too, as they must for the wheel check).

#include "horsetest.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace horsetest {
namespace {
namespace gs = fixes::gearscroll;

// GameplayCommandId values (table at 0x1402685F8).
constexpr int kCmdJump = 0x04, kCmdGearUp = 0x15, kCmdAimMode = 0x17, kCmdMount = 0x1D, kCmdFire = 0x20;
constexpr double kClickHold = 0.08, kClickGap = 0.7, kWheelWait = 0.6;

using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;
int g_shots = 4;

// Ammo from the HUD (game thread).
int g_ammo = -1;
int g_drops = 0;
int g_ammoCalls = 0;

bool OnInvoke(void*, const char* path, const gfx::Value* args, unsigned n) {
    if (!path || !std::strstr(path, "GunPips_SetAmmo") || n < 1) return false;
    double v = 0;
    if (!args[0].Num(v)) return false;
    int a = static_cast<int>(v);
    if (g_ammo >= 0 && a < g_ammo) g_drops += g_ammo - a;
    ++g_ammoCalls;
    if (a != g_ammo) logger::Info("HorseTest: ammo {} ({})", a, path);
    g_ammo = a;
    return false;
}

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

void SendWheel(int notches) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(notches * WHEEL_DELTA);
    input::Send(in);
}

const char* SlotName(int slot) {
    switch (slot) {
        case 0: return "Redemption";
        case 1: return "Deathgrip";
        case 2: return "Interdiction/Soul Splitter";
        case 3: return "Voidwalker";
        case -1: return "none/other";
        default: return "unknown (no gear owner)";
    }
}

// ---- the check (game thread, start of each frame)
enum class Step {
    WaitGameplay, Mount, WaitMounted, Settle, Wheel, WaitAmmo, Fire, ShortFire, AimOn, AimSettle, AimFire, AimOff,
    AimCheck, Dismount, WaitDismount, JumpCheck, Done
};
Step g_step = Step::WaitGameplay;
double g_t = 0;  // time the current step (or its current action) started
timing::Sustain g_steady;
double g_delay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)
int g_mountKey = 0;
int g_i = 0;  // index within the step
bool g_down = false;
uint64_t g_downFrame = 0;
int g_wheelFails = 0, g_normalShots = 0, g_shortShots = 0, g_dropsAt = 0;
uint64_t g_fireFrame0 = 0;
double g_fireT0 = 0;
bool g_wasRiding = false;
bool g_ownerChecked = false;
// "aim=1": two more rounds while aiming (the aim key held as the game's toggle wants), the first with the horse's own
// aim camera (F2 Dev > Testing "Horse: the game's aim camera" on), the second with DS2Fix's horse aim (off: the riding
// view's distance and FOV, the game's over-the-shoulder offset).
bool g_aimRounds = false;
int g_aimKey = 0;
int g_aimRound = 0;  // 0 = the game's aim camera, 1 = DS2Fix's
int g_aimShots[2] = {-1, -1};
unsigned g_aimSteps0 = 0;
bool g_horseAimWas = false;
bool g_aimSeen = false;
// Getting off: the aim key's tap is checked (aim camera steps stop), the mount key is held 0.2 s, then the riding
// flag must stay off for 1.5 s and a jump must lift Death. The mount key is pressed only while the flag says riding
// (on foot it calls Despair); up to 3 tries. The result says what held; still riding = FAIL. Run35's "dismounted"
// came from the flag alone.
int g_aimOffTries = 0, g_dismountTries = 0;
unsigned g_aimSteps1 = 0;
double g_offSince = -1;
float g_jumpZ0 = 0, g_jumpZMax = 0;
bool g_jumpOk = false, g_jumpTried = false;

void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void Go(Step s, double now) {
    g_step = s;
    g_t = now;
    g_i = 0;
    g_down = false;
}

void Finish(const char* verdict, const char* why) {
    logger::Info("HorseTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void CheckGear(const char* after) {
    int slot = gs::ActiveRadialSlot();
    bool instant = gs::InstantSelected();
    bool ok = slot == 0 && !instant;
    if (!ok) ++g_wheelFails;
    logger::Info("HorseTest: after {}: active gear {}{}, riding {} -> {}", after, SlotName(slot),
                 instant ? ", DS2Fix has Soul Splitter selected (middle click would not fire)" : "", gs::Riding() ? 1 : 0,
                 ok ? "ok" : "WRONG");
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    bool riding = gs::Riding();
    if (riding != g_wasRiding) {
        g_wasRiding = riding;
        logger::Info("HorseTest: riding {} (active gear {})", riding ? 1 : 0, SlotName(gs::ActiveRadialSlot()));
    }
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && gs::Owner(), now, 30, 2.0 + g_delay)) return;
            if (!g_ownerChecked) {
                g_ownerChecked = true;
                logger::Info("HorseTest: gear owner {} the player", gs::Owner() == Player() ? "is" : "is NOT");
            }
            g_mountKey = fixes::keybinds::BoundKey(kCmdMount);
            g_aimKey = fixes::keybinds::BoundKey(kCmdAimMode);
            logger::Info("HorseTest: keys (VK): mount {:#x}, gear {:#x}, aim {:#x}, fire {:#x}; middle click fires; {} shots",
                         g_mountKey, fixes::keybinds::BoundKey(kCmdGearUp), fixes::keybinds::BoundKey(kCmdAimMode),
                         fixes::keybinds::BoundKey(kCmdFire), g_shots);
            if (riding) {
                Go(Step::Settle, now);
            } else if (!g_mountKey) {
                Finish("SKIP", "no key bound to Mount");
            } else {
                Go(Step::Mount, now);
            }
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
            if (riding) Go(Step::Settle, now);
            else if (now - g_t > 10.0) Finish("SKIP", "Despair did not come (summon not allowed here?)");
            return;
        case Step::Settle:  // mount animation; Despair's script switches the gear to Redemption on a timer
            if (now - g_t < 3.0) return;
            if (!riding) return Finish("SKIP", "not riding any more");
            logger::Info("HorseTest: mounted, active gear {}, ammo {}", SlotName(gs::ActiveRadialSlot()), g_ammo);
            Go(Step::Wheel, now);
            return;
        case Step::Wheel: {
            static constexpr int kNotches[] = {1, -1, -1, 1};
            if (g_i > 0 && now - g_t < kWheelWait) return;
            if (g_i > 0) {
                char what[32];
                std::snprintf(what, sizeof what, "wheel %+d", kNotches[g_i - 1]);
                CheckGear(what);
            }
            if (g_i == 4) {
                Go(Step::WaitAmmo, now);
                return;
            }
            SendWheel(kNotches[g_i++]);
            g_t = now;
            return;
        }
        case Step::WaitAmmo:  // fire with a full enough magazine (the gun regains ammo over time)
            if (g_ammo >= 2 * g_shots || (g_ammo < 0 && now - g_t > 1.0) || now - g_t > 20.0) {
                logger::Info("HorseTest: firing, ammo {}", g_ammo);
                g_dropsAt = g_drops;
                g_fireFrame0 = fixes::framelimiter::Frame();
                g_fireT0 = now;
                Go(Step::Fire, now);
            }
            return;
        case Step::Fire:
        case Step::ShortFire: {
            bool shortClicks = g_step == Step::ShortFire;
            if (!g_down) {
                if (g_i > 0 && now - g_t < kClickGap) return;
                if (g_i == g_shots) {
                    int shots = g_drops - g_dropsAt;
                    double fps = (fixes::framelimiter::Frame() - g_fireFrame0) / (now - g_fireT0);
                    logger::Info("HorseTest: {} clicks: {} of {} shots counted, {:.0f} fps, ammo now {}",
                                 shortClicks ? "one-frame" : "normal", shots, g_shots, fps, g_ammo);
                    (shortClicks ? g_shortShots : g_normalShots) = shots;
                    g_dropsAt = g_drops;
                    g_fireFrame0 = fixes::framelimiter::Frame();
                    g_fireT0 = now;
                    Go(shortClicks ? (g_aimRounds ? Step::AimOn : Step::Dismount) : Step::ShortFire, now);
                    return;
                }
                SendVk(VK_MBUTTON, false);
                g_down = true;
                g_downFrame = fixes::framelimiter::Frame();
                g_t = now;
            } else if (shortClicks ? fixes::framelimiter::Frame() > g_downFrame : now - g_t >= kClickHold) {
                SendVk(VK_MBUTTON, true);
                g_down = false;
                ++g_i;
                g_t = now;
            }
            return;
        }
        case Step::AimOn:  // hold the aim key 0.4 s (held, then let go: the game stays in aim mode)
            if (!g_aimKey) {
                logger::Info("HorseTest: no key bound to Aim: aim rounds skipped");
                Go(Step::Dismount, now);
                return;
            }
            if (!g_down) {
                g_horseAimWas = fixes::camera::HorseGameAimOn();
                g_aimSteps0 = fixes::camera::Aim().steps;
                SendVk(g_aimKey, false);
                g_down = true;
                g_t = now;
            } else if (now - g_t >= 0.4) {
                SendVk(g_aimKey, true);
                g_aimRound = 0;
                fixes::camera::SetHorseGameAim(true);
                Go(Step::AimSettle, now);
            }
            return;
        case Step::AimSettle: {  // the aim camera running (its blend step counts up), then 1.5 s to settle
            g_aimSeen = fixes::camera::Aim().steps != g_aimSteps0;
            if (!g_aimSeen && now - g_t < 3.0) return;
            if (now - g_t < 1.5) return;
            auto a = fixes::camera::Aim();
            auto p = fixes::camera::AimPitch();
            const char* mode = g_aimRound == 0 ? "game" : "ds2fix";
            logger::Info("HorseTest: aim round {} ({} aim camera): aim camera {}, side {:.0f}, up {:.0f}, distance {:.0f}, "
                         "FOV {:.1f}; view pitch {:.1f}, aim ray pitch {:.1f}, aim higher {}; ammo {}",
                         g_aimRound + 1, g_aimRound == 0 ? "the game's" : "DS2Fix's",
                         g_aimSeen ? "running" : "NOT seen (no aim mode?)", a.side, a.up, a.zoom, a.fov, p.viewPitch,
                         p.rayPitch, p.on ? "on" : "off", g_ammo);
            logger::Info("HorseTest: SHOT horse_aim_{}", mode);
            g_dropsAt = g_drops;
            Go(Step::AimFire, now);
            return;
        }
        case Step::AimFire:
            if (!g_down) {
                if (g_i > 0 && now - g_t < kClickGap) return;
                if (g_i == g_shots) {
                    g_aimShots[g_aimRound] = g_drops - g_dropsAt;
                    logger::Info("HorseTest: aim round {} ({} aim camera): {} of {} shots counted, ammo now {}",
                                 g_aimRound + 1, g_aimRound == 0 ? "the game's" : "DS2Fix's", g_aimShots[g_aimRound],
                                 g_shots, g_ammo);
                    if (g_aimRound == 0) {
                        g_aimRound = 1;
                        fixes::camera::SetHorseGameAim(false);
                        Go(Step::AimSettle, now);
                    } else {
                        Go(Step::AimOff, now);
                    }
                    return;
                }
                if (g_i == 1) logger::Info("HorseTest: SHOT horse_aim_{}_fired", g_aimRound == 0 ? "game" : "ds2fix");
                SendVk(VK_MBUTTON, false);
                g_down = true;
                g_t = now;
            } else if (now - g_t >= kClickHold) {
                SendVk(VK_MBUTTON, true);
                g_down = false;
                ++g_i;
                g_t = now;
            }
            return;
        case Step::AimOff:  // a short tap of the aim key ends aim mode; the switch goes back as it was
            if (!g_down) {
                fixes::camera::SetHorseGameAim(g_horseAimWas);
                SendVk(g_aimKey, false);
                g_down = true;
                g_t = now;
            } else if (now - g_t >= 0.15) {
                SendVk(g_aimKey, true);
                ++g_aimOffTries;
                Go(Step::AimCheck, now);
            }
            return;
        case Step::AimCheck:  // aim mode over: the aim camera's blend steps stop counting (sampled 1.0 .. 1.5 s after)
            if (now - g_t < 1.0) return;
            if (g_i == 0) {
                g_aimSteps1 = fixes::camera::Aim().steps;
                g_i = 1;
                return;
            }
            if (now - g_t < 1.5) return;
            if (fixes::camera::Aim().steps != g_aimSteps1) {
                logger::Info("HorseTest: still aiming after the aim key's tap ({}): tapping it again", g_aimOffTries);
                if (g_aimOffTries < 3) {
                    Go(Step::AimOff, now);
                    return;
                }
            }
            Go(Step::Dismount, now);
            return;
        case Step::Dismount:
            if (!g_down && now - g_t < 1.0) return;
            if (!g_down) {
                if (!riding) {  // never press the mount key on foot: it would call Despair and put Death on him
                    Go(Step::WaitDismount, now);
                    return;
                }
                SendVk(g_mountKey, false);
                g_down = true;
                g_t = now;
            } else if (now - g_t >= 0.2) {
                SendVk(g_mountKey, true);
                ++g_dismountTries;
                logger::Info("HorseTest: dismount: mount key {:#x} pressed (try {})", g_mountKey, g_dismountTries);
                g_offSince = -1;
                Go(Step::WaitDismount, now);
            }
            return;
        case Step::WaitDismount:  // the flag off for 1.5 s in a row
            if (riding) {
                g_offSince = -1;
                if (now - g_t < 6.0) return;
                if (g_dismountTries < 3) {
                    Go(Step::Dismount, now);
                    return;
                }
                Go(Step::JumpCheck, now);
                g_i = 99;  // no jump: report
                return;
            }
            if (g_offSince < 0) g_offSince = now;
            if (now - g_offSince < 1.5) return;
            Go(Step::JumpCheck, now);
            return;
        case Step::JumpCheck: {  // on foot, a jump lifts Death (Where's position, every HUD update)
            std::string world;
            float pos[3] = {};
            bool where = fixes::devtools::Where(world, pos);
            int jumpKey = fixes::keybinds::BoundKey(kCmdJump);
            if (g_i == 0) {
                if (!jumpKey || !where || IsMouseVk(jumpKey)) {
                    g_i = 99;
                    return;
                }
                g_jumpZ0 = g_jumpZMax = pos[2];
                g_jumpTried = true;
                SendVk(jumpKey, false);
                g_i = 1;
                g_t = now;
                return;
            }
            if (g_i == 1) {
                if (where) g_jumpZMax = (std::max)(g_jumpZMax, pos[2]);
                if (now - g_t >= 0.15) {
                    SendVk(jumpKey, true);
                    g_i = 2;
                }
                return;
            }
            if (g_i == 2) {
                if (where) g_jumpZMax = (std::max)(g_jumpZMax, pos[2]);
                if (riding) {  // the press put him back on: off again
                    logger::Info("HorseTest: riding again after the jump key");
                    if (g_dismountTries < 3) {
                        Go(Step::Dismount, now);
                        return;
                    }
                    g_i = 99;
                    return;
                }
                if (now - g_t < 1.2) return;
                g_jumpOk = g_jumpZMax - g_jumpZ0 > 30.f;
                logger::Info("HorseTest: jump after getting off: Death rose {:.0f} ({})", g_jumpZMax - g_jumpZ0,
                             g_jumpOk ? "on foot" : "no jump: still held by the horse?");
                g_i = 99;
                return;
            }
            if (now - g_t < 1.5) return;  // landed
            char why[640];
            char aim[192] = "";
            if (g_aimRounds)
                std::snprintf(aim, sizeof aim,
                              ", aiming: %d/%d shots with the game's aim camera, %d/%d with DS2Fix's (look at the "
                              "horse_aim_* shots: where the reticle and the shots go)",
                              g_aimShots[0], g_shots, g_aimShots[1], g_shots);
            std::snprintf(why, sizeof why,
                          "wheel checks %d/4 ok, normal clicks %d/%d shots, one-frame clicks %d/%d shots%s%s, ammo calls %d",
                          4 - g_wheelFails, g_normalShots, g_shots, g_shortShots, g_shots, aim,
                          riding ? ", STILL RIDING (get off by hand: the mount key)"
                          : !g_jumpTried ? ", off the horse (riding flag off; jump not checked)"
                          : g_jumpOk     ? ", off the horse (riding flag off, a jump works)"
                                         : ", riding flag off but a jump did nothing (still held by the horse?)",
                          g_ammoCalls);
            bool aimOk = !g_aimRounds || g_aimShots[0] == g_shots;
            Finish(g_wheelFails == 0 && g_normalShots == g_shots && aimOk && !riding ? "PASS" : "FAIL", why);
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_horsetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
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
    if (const char* s = std::strstr(buf, "shots=")) {
        int n = std::atoi(s + 6);
        if (n >= 1 && n <= 5) g_shots = n;
    }
    g_aimRounds = std::strstr(buf, "aim=1") != nullptr;
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    bool hud = gfx::Install();
    if (hud) gfx::AddInvokeFilter(OnInvoke);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("HorseTest: probe on, {} shots per round{}{}", g_shots, g_aimRounds ? ", aim rounds (aim=1)" : "",
                 hud ? "" : " (HUD hook missing: shots not counted)");
}
}  // namespace horsetest
