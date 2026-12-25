// Accessibility input options (Mod Settings > Accessibility > Controls; [Controls] and [Controller]). All off by default; the
// decisions are in accessinputlogic.h (unit tested).
//
// What the game already has (so no option here):
//   Aim         a toggle in the game itself: aim mode starts and ends on a press of the aim key / button (the game
//               reads only the "pressed" byte of aim, player +0xA9E, never the held one), on foot and on Despair.
//   Lock-on     the keyboard has its own toggle key (Key Bindings: Focus Toggle, F by default) next to the held one
//               (Focus, Left Shift); the controller only has the held one (LT).
//   Evade, the Despair dash: presses, not holds (the mounted dash reads the evade press).
//
// Lock-on toggle (controller), [Controls] LockOnToggle. The player controller's update has its active input map
// build this frame's controller state (patches::kPlayerInputBuilt; the pad map's build is patches::kPadStateBuild) and
// then works out each button's press from its "down" byte. Right after the build, while the map is the pad map, the
// focus (lock-on) down byte (state +0x99) goes through latch::Step: each press of LT flips lock-on, a release does
// nothing. Only in gameplay, not riding Despair; elsewhere the button is passed as it is and the toggle drops (so a
// menu, cutscene or the horse ends it).
//
// Hold instead of mashing / no mashing, [Controls] ButtonMashing = Press, Hold or Automatic. Grabs, finishers and struggles that ask for button mashing run the
// interactive move state's mash update (patches::kMashUpdate) every frame: decay, then +MashIncrement for a press of
// its button (read from the player's "pressed" byte of interact / jump / primary attack / gear). While that button is
// held, DS2Fix sets the pressed byte for the length of one mash update call every mash::kPeriod (10 per second; real
// presses count as before and restart the wait), so the game's own increment (and its struggle path) runs. Automatic does
// the same without a button held: every such prompt succeeds by itself.
//
// Controller remapping, [Controller] (Mod Settings' Controller tab); Remap is the master switch. The buttons: one per game
// action, in the game's own pad map (fixes/padbinds.cpp, the Controller tab's action rows). Here: Swap sticks, before the
// game reads the pad (input::AddPadStateFilter, the XInput hook), only outside the menus (gameplay, cutscenes,
// dialogue: !gamestate::InMenu); a button held while that switches is ignored until released.
//
// Auto-run, [Controls] AutoRunKey (keyboard; the controller button target went with the per-button remap): toggles a forward move on the
// device it was started from (the other device's idle input must never look like movement to the game). Keyboard:
// the player's move stick (keymove::SetStickFilter) goes full forward, left / right still steer, Back cancels.
// Controller: the left stick (after a swap) goes full forward, pulling it back cancels. Leaving gameplay (menus,
// cutscenes, loading) ends it.
//
// Camera keys, [Controls] CameraLeftKey / CameraRightKey / CameraKeySpeed: turn the camera with keys, by sending the
// game relative mouse movement while they are held (gameplay only), for playing without the mouse.
//
// Aim assist, [Controls] AimAssist (0-100%). While aiming Redemption, Deathgrip, Voidwalker or a pickup gun, the game
// puts the lock-on reticle on the enemy the aim reticle is over (enemyinfo::LockedTarget; locked on before aiming, it
// is that target). The aim camera's yaw / pitch are eased toward that enemy (aimassist::Step: a cone of 6-12 degrees,
// a pull of 2-10 per second; pitch moves only when the view is off its body), before the game's look step, so the
// player's own aim still adds on top. Checked every frame that the camera matrix was built from the state's yaw /
// pitch (else skipped: the first frame of an aim, another camera).

#include "fixes/accessinput.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <xinput.h>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "accessinputlogic.h"
#include "config.h"
#include "fixes/devtools.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keymove.h"
#include "fixes/padbinds.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "testinput.h"
#include "timing.h"

namespace fixes::accessinput {
namespace {
namespace ai = ::accessinput;
namespace pr = ::accessinput::padremap;
constexpr const wchar_t* kControls = L"Controls";
constexpr const wchar_t* kController = L"Controller";

constexpr int kLocalState = -0x70;  // the controller state being built: [rbp-0x70]
constexpr int kFocusDown = 0x99;    // controller state: focus (lock-on) down
constexpr int kBuildSlot = 0x68;    // input map vtable: build the controller state

// Settings (any thread).
std::atomic<bool> g_lockToggle{false};
std::atomic<ai::mash::Mode> g_mashMode{ai::mash::Mode::Press};
std::atomic<float> g_aimAssist{0};  // 0..1
std::atomic<int> g_autoRunKey{0}, g_camLeft{0}, g_camRight{0};
std::atomic<float> g_camSpeed{1};
pr::Map g_map;                       // written by Reload (menu / game thread), read by the XInput hook
std::atomic<bool> g_remapOn{false};  // g_map isn't the identity
std::atomic<bool> g_remapRows{false};  // [Controller] Remap (the master switch of the rows)
SRWLOCK g_mapLock = SRWLOCK_INIT;

std::atomic<bool> g_autoRun{false};
std::atomic<bool> g_autoRunPad{false};  // started from a controller button: the pad's stick runs, else the keyboard's

uintptr_t g_padBuild = 0;
using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;
SafetyHookMid g_builtHook;
SafetyHookInline g_mashHook;

// A test session (a probe flag file at launch) runs the features not checked in game yet too, so a game test can
// check them (accessinput.h k*Available); its "(test)" log lines give the numbers.
bool Avail(bool gate) { return gate || testinput::Active(); }
bool Testing() { return testinput::Active(); }

template <class T>
T ReadSafe(uintptr_t p, T fallback) {
    __try {
        return *reinterpret_cast<const T*>(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}

// Writes `v` to the byte at `p`, the old value to *old. False if not writable.
bool SwapByte(uintptr_t p, uint8_t v, uint8_t* old) {
    __try {
        auto* b = reinterpret_cast<volatile uint8_t*>(p);
        if (old) *old = *b;
        *b = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string Narrow(const std::wstring& w) {
    std::string n;
    for (wchar_t c : w) n += c < 128 ? static_cast<char>(c) : '?';
    return n;
}

std::string KeyText(int vk) { return vk ? Narrow(config::KeyLabel(vk)) : std::string("none"); }

void* Player() {
    if (!g_getPlayer) return nullptr;
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// pad: started from a controller button (only that device's move stick is held forward, so the other device's idle
// input never looks like movement to the game).
void SetAutoRun(bool on, const char* why, bool pad = false) {
    if (on) g_autoRunPad.store(pad, std::memory_order_relaxed);
    if (g_autoRun.exchange(on) == on) return;
    logger::Info("AccessInput: auto-run {} ({})", on ? "on" : "off", why);
    std::string world;
    float p[3];
    if (Testing() && devtools::Where(world, p))
        logger::Info("AccessInput: (test) Death at {:.0f}, {:.0f}, {:.0f}", p[0], p[1], p[2]);
}

// ---- Lock-on toggle (controller)
ai::latch::State g_focusLatch;  // game thread
unsigned g_focusToggles = 0;

bool IsPadMap(uintptr_t map) {
    if (!map || !g_padBuild) return false;
    uintptr_t vt = ReadSafe<uintptr_t>(map, 0);
    return vt && ReadSafe<uintptr_t>(vt + kBuildSlot, 0) == g_padBuild;
}

void OnInputBuilt(safetyhook::Context& ctx) {
    auto* state = reinterpret_cast<uint8_t*>(ctx.rbp + kLocalState);
    bool allowed = g_lockToggle.load(std::memory_order_relaxed) && IsPadMap(ctx.rbx) && gamestate::InGameplay() &&
                   !gearscroll::Riding();
    bool raw = state[kFocusDown] != 0;
    bool before = g_focusLatch.on;
    bool out = ai::latch::Step(g_focusLatch, raw, allowed);
    if (allowed && out != before && g_focusToggles++ < 20)
        logger::Info("AccessInput: lock-on {} (controller toggle)", out ? "on" : "off");
    state[kFocusDown] = out ? 1 : 0;
}

// ---- Hold instead of mashing
ai::mash::State g_mash;  // game thread
unsigned g_mashCounted = 0;
double g_mashLastT = -10, g_mashSeenAt = -10;

void __fastcall MashDetour(uint8_t* st, float dt) {
    const ai::mash::Mode mode = g_mashMode.load(std::memory_order_relaxed);
    if (mode == ai::mash::Mode::Press || !st) return g_mashHook.call<void>(st, dt);
    uintptr_t desc = ReadSafe<uintptr_t>(reinterpret_cast<uintptr_t>(st) + 0x10, 0);
    uintptr_t player = ReadSafe<uintptr_t>(reinterpret_cast<uintptr_t>(st) + 0x18, 0);
    if (!desc || !player || player != reinterpret_cast<uintptr_t>(Player())) return g_mashHook.call<void>(st, dt);
    int button = ReadSafe<uint8_t>(desc + 0x1E0, 4);
    unsigned cand = ai::mash::Candidates(button);
    int heldOff = -1;
    bool pressed = false;
    for (int i = 0; i < 4; ++i) {
        if (!(cand & (1u << i))) continue;
        uintptr_t press = player + ai::mash::kPressOffsets[i];
        if (ReadSafe<uint8_t>(press, 0)) pressed = true;
        if (heldOff < 0 && ReadSafe<uint8_t>(press + 1, 0)) heldOff = ai::mash::kPressOffsets[i];
    }
    const bool byItself = heldOff < 0;
    heldOff = ai::mash::PressOffset(mode, cand, heldOff);
    double now = timing::Seconds();
    // Automatic never sees a release: a pause in the calls is a new prompt, which waits one period again.
    if (now - g_mashSeenAt > 0.5) g_mash = {}, g_mashCounted = 0;
    g_mashSeenAt = now;
    if (!ai::mash::Step(g_mash, heldOff >= 0, pressed, now)) {
        if (heldOff < 0 && g_mashCounted) {
            logger::Info("AccessInput: mash button let go: {} held presses counted", g_mashCounted);
            g_mashCounted = 0;
        }
        return g_mashHook.call<void>(st, dt);
    }
    uint8_t old = 0;
    if (!SwapByte(player + heldOff, 1, &old)) return g_mashHook.call<void>(st, dt);
    if (g_mashCounted++ == 0 || now - g_mashLastT > 5)
        logger::Info("AccessInput: mash button {} {}: a press counted every {:.2f} s", button,
                     byItself ? "automatic" : "held", ai::mash::kPeriod);
    g_mashLastT = now;
    g_mashHook.call<void>(st, dt);
    SwapByte(player + heldOff, old, nullptr);
}

// ---- Controller remapping and auto-run (XInput hook, the game's thread that polls the pad)
pr::State g_padState;

void OnPad(DWORD user, XINPUT_GAMEPAD& g) {
    if (user != 0) return;
    const bool remap = g_remapOn.load(std::memory_order_relaxed);
    const bool autoRun = g_autoRun.load(std::memory_order_relaxed);
    if (!remap && !autoRun && !g_padState.suppress && !g_padState.active) return;
    const bool menus = gamestate::InMenu();
    pr::Pad in;
    in.buttons = g.wButtons;
    in.lt = g.bLeftTrigger;
    in.rt = g.bRightTrigger;
    in.lx = g.sThumbLX;
    in.ly = g.sThumbLY;
    in.rx = g.sThumbRX;
    in.ry = g.sThumbRY;
    bool autoRunPress = false;
    pr::Pad out;
    AcquireSRWLockShared(&g_mapLock);
    out = pr::Apply(g_padState, g_map, in, remap && !menus, autoRunPress);
    ReleaseSRWLockShared(&g_mapLock);
    if (autoRunPress && gamestate::InGameplay()) SetAutoRun(!g_autoRun.load(), "controller button", true);
    if (g_autoRun.load(std::memory_order_relaxed) && g_autoRunPad.load(std::memory_order_relaxed) &&
        gamestate::InGameplay() && !ai::autorun::PadStick(out.lx, out.ly))
        SetAutoRun(false, "stick pulled back");
    if (Testing() && (in.lx != out.lx || in.rx != out.rx || in.ly != out.ly || in.ry != out.ry)) {
        static ULONGLONG last = 0;
        ULONGLONG t = GetTickCount64();
        if (t - last > 2000) {
            last = t;
            logger::Info("AccessInput: (test) pad sticks in L {},{} R {},{} -> out L {},{} R {},{}", in.lx, in.ly, in.rx,
                         in.ry, out.lx, out.ly, out.rx, out.ry);
        }
    }
    g.wButtons = out.buttons;
    g.bLeftTrigger = out.lt;
    g.bRightTrigger = out.rt;
    g.sThumbLX = out.lx;
    g.sThumbLY = out.ly;
    g.sThumbRX = out.rx;
    g.sThumbRY = out.ry;
}

// ---- Auto-run (keyboard move stick)
void OnKeyStick(float& x, float& y) {
    if (!g_autoRun.load(std::memory_order_relaxed) || g_autoRunPad.load(std::memory_order_relaxed)) return;
    if (!ai::autorun::KeyStick(x, y)) SetAutoRun(false, "Back pressed");
}

// ---- Per frame (game thread): auto-run key, camera keys
bool g_autoKeyDown = false;
float g_camCarry = 0;
double g_lastTick = -1;
bool g_camLogged = false;

void OnTick() {
    double now = timing::Seconds();
    float dt = g_lastTick < 0 ? 0.0f : static_cast<float>(now - g_lastTick);
    g_lastTick = now;
    const bool play = gamestate::InGameplay();
    if (Testing()) {
        static int lastLocked = -1;
        int locked = enemyinfo::LockedTarget() ? 1 : 0;
        if (locked != lastLocked) {
            lastLocked = locked;
            logger::Info("AccessInput: (test) lock-on target {}", locked ? "set" : "none");
        }
    }
    if (!play && g_autoRun.load(std::memory_order_relaxed)) SetAutoRun(false, "left gameplay");

    if (int vk = g_autoRunKey.load(std::memory_order_relaxed)) {
        bool down = input::KeyDown(vk);
        if (down && !g_autoKeyDown && play && input::HotkeysAllowed() && !input::Blocked())
            SetAutoRun(!g_autoRun.load(), "auto-run key");
        g_autoKeyDown = down;
    }

    int l = g_camLeft.load(std::memory_order_relaxed), r = g_camRight.load(std::memory_order_relaxed);
    int dir = 0;
    if (play && (l || r) && input::HotkeysAllowed() && !input::Blocked())
        dir = (r && input::KeyDown(r) ? 1 : 0) - (l && input::KeyDown(l) ? 1 : 0);
    int n = ai::camkeys::Counts(g_camCarry, dir, g_camSpeed.load(std::memory_order_relaxed), dt);
    if (n) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dx = n;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        bool sent = input::Send(in);
        if (!g_camLogged) {
            g_camLogged = true;
            logger::Info("AccessInput: camera keys turn the camera ({} mouse counts this frame{})", n,
                         sent ? "" : ", not sent");
        }
    }
}

// ---- Aim assist
unsigned g_assistFrames = 0, g_assistMismatchRun = 0;  // frames pulled; aim frames in a row that didn't match
void* g_assistTarget = nullptr;

bool TargetFeet(void* obj, float* out) {
    alignas(16) float p[4] = {};
    __try {
        using GetPos_t = float*(__fastcall*)(void*, float*);
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + 0x70);  // WorldObject getPosition
        fn(obj, p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    out[0] = p[0];
    out[1] = p[1];
    out[2] = p[2];
    return true;
}

void LoadMap() {
    pr::Map m;
    // The buttons are remapped in the game's own pad map (fixes/padbinds.cpp); here only the stick swap is left.
    g_remapRows = kRemapAvailable && config::GetBool(kController, L"Remap", false);
    m.swapSticks = g_remapRows && config::GetBool(kController, L"SwapSticks", false);
    AcquireSRWLockExclusive(&g_mapLock);
    g_map = m;
    ReleaseSRWLockExclusive(&g_mapLock);
    g_remapOn.store(!m.Identity(), std::memory_order_relaxed);
}

void LogSettings() {
    std::string remap;
    if (g_remapOn.load()) {
        if (g_map.swapSticks) remap = "on";
    }
    const ai::mash::Mode mode = g_mashMode.load();
    logger::Info("AccessInput: lock-on toggle (controller) {}, button mashing {}, aim assist {:.0f}%, auto-run "
                 "key {}, camera keys {} / {} (speed x{:.1f}), controller stick swap {}",
                 g_lockToggle.load() ? "on" : "off", mode == ai::mash::Mode::Hold ? "hold" : mode == ai::mash::Mode::Automatic ? "automatic" : "as the game", g_aimAssist.load() * 100.0f,
                 KeyText(g_autoRunKey.load()), KeyText(g_camLeft.load()), KeyText(g_camRight.load()), g_camSpeed.load(),
                 remap.empty() ? std::string("off") : remap);
}
}  // namespace

bool RemapOn() { return g_remapRows.load(std::memory_order_relaxed); }

void AimAssist(float* yawPitch, const float* prevOut, float dt, float minPitch, float maxPitch) {
    float strength = g_aimAssist.load(std::memory_order_relaxed);
    if (!(strength > 0.0f) || !yawPitch || !prevOut || !gamestate::InGameplay()) return;
    void* target = enemyinfo::LockedTarget();
    if (!target || target == Player()) return;
    float feet[3];
    if (!TargetFeet(target, feet)) return;
    float& yaw = yawPitch[0];
    float& pitch = yawPitch[1];
    // The matrix must be the one this state built from its yaw / pitch (not the first frame of an aim).
    const float* back = prevOut + 8;
    float mYaw = ai::aimassist::YawOfBack(back);
    float mPitch = std::atan2(prevOut[6], prevOut[10]) / ai::aimassist::kRad;
    if (std::fabs(ai::aimassist::Wrap180(mYaw - yaw)) > 1.0f || std::fabs(mPitch - pitch) > 1.0f) {
        // The first frame of an aim never matches (the matrix is the previous camera's); a whole aim not matching
        // means the assist can't work here: said once.
        static bool logged = false;
        if (++g_assistMismatchRun == 30 && !logged) {
            logged = true;
            logger::Info("AccessInput: aim assist: the aim camera's matrix doesn't match its yaw / pitch ({:.1f} / "
                         "{:.1f} vs {:.1f} / {:.1f}); those frames are skipped",
                         mYaw, mPitch, yaw, pitch);
        }
        return;
    }
    g_assistMismatchRun = 0;
    const float cam[3] = {prevOut[12], prevOut[13], prevOut[14]};
    float y = yaw, p = pitch;
    auto r = ai::aimassist::Step(cam, y, p, feet, strength, dt);
    if (Testing()) {
        static double last = -1;
        double t = timing::Seconds();
        if (t - last > 0.25) {
            last = t;
            logger::Info("AccessInput: (test) aim assist {:.0f}%: {} ({:.2f} / {:.2f} degrees off)", strength * 100.0f,
                         r.pull ? "pull" : "no pull", r.dYaw, r.dPitch);
        }
    }
    if (!r.pull) return;
    yaw = y;
    pitch = std::clamp(p, minPitch, maxPitch);
    if (target != g_assistTarget) {
        g_assistTarget = target;
        if (g_assistFrames < 200)
            logger::Info("AccessInput: aim assist pulls toward the aimed enemy ({:.1f} / {:.1f} degrees off)", r.dYaw,
                         r.dPitch);
    }
    ++g_assistFrames;
}

void Reload() {
    // Features disabled for now (accessinput.h k*Available) read as off: their ini values are ignored.
    g_lockToggle = Avail(kLockOnToggleAvailable) && config::GetBool(kControls, L"LockOnToggle", false);
    g_mashMode = Avail(kHoldToMashAvailable) ? ai::mash::ModeOf(config::GetString(kControls, L"ButtonMashing"))
                                             : ai::mash::Mode::Press;
    g_aimAssist = Avail(kAimAssistAvailable)
                      ? std::clamp(config::GetFloat(kControls, L"AimAssist", 0.0f), 0.0f, 100.0f) / 100.0f
                      : 0.0f;
    g_autoRunKey = Avail(kAutoRunAvailable) ? config::GetKey(kControls, L"AutoRunKey", 0) : 0;
    g_camLeft = Avail(kCameraKeysAvailable) ? config::GetKey(kControls, L"CameraLeftKey", 0) : 0;
    g_camRight = Avail(kCameraKeysAvailable) ? config::GetKey(kControls, L"CameraRightKey", 0) : 0;
    g_camSpeed = std::clamp(config::GetFloat(kControls, L"CameraKeySpeed", 1.0f), 0.2f, 3.0f);
    LoadMap();
    if (!g_autoRunKey.load() && !g_remapOn.load()) SetAutoRun(false, "setting changed");
    LogSettings();
    padbinds::Reload();  // the master switch is theirs too
}

void Install() {
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_padBuild = memory::Resolve(patches::kPadStateBuild);
    // Features not checked in game yet (accessinput.h k*Available) get no hook and no per-frame work (outside a test
    // session).
    const bool lockOk = Avail(kLockOnToggleAvailable), mashOk = Avail(kHoldToMashAvailable),
               aimOk = Avail(kAimAssistAvailable), autoOk = Avail(kAutoRunAvailable), camOk = Avail(kCameraKeysAvailable);
    if (Testing() && (lockOk != kLockOnToggleAvailable || mashOk != kHoldToMashAvailable || aimOk != kAimAssistAvailable ||
                      autoOk != kAutoRunAvailable || camOk != kCameraKeysAvailable))
        logger::Info("AccessInput: (test) test session: the features not checked in game yet are installed");
    auto off = [](const char* name, const char* key) {
        logger::Info("AccessInput: {}: not installed: being designed, disabled for now ([Controls] {} in DS2Fix.ini is "
                     "ignored)", name, key);
    };
    if (!lockOk) off("lock-on toggle", "LockOnToggle");
    else if (uintptr_t a = memory::Resolve(patches::kPlayerInputBuilt))
        g_builtHook = safetyhook::create_mid(reinterpret_cast<void*>(a), &OnInputBuilt);
    if (!mashOk) off("button mashing", "ButtonMashing");
    else if (uintptr_t a = memory::Resolve(patches::kMashUpdate))
        hooks::Inline(g_mashHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&MashDetour));
    if (!aimOk) off("aim assist", "AimAssist");
    if (!kRemapAvailable)
        logger::Info("AccessInput: controller remapping: not installed: being designed, disabled for now ([Controller] in "
                     "DS2Fix.ini is ignored)");
    // The pad filter does the remapping and stops a controller's auto-run: only when one of them is available.
    if (kRemapAvailable || autoOk) input::AddPadStateFilter(&OnPad);
    if (!autoOk) off("auto-run", "AutoRunKey and the AutoRun controller target");
    else keymove::SetStickFilter(&OnKeyStick);
    if (!camOk) off("camera keys", "CameraLeftKey / CameraRightKey / CameraKeySpeed");
    if (autoOk || camOk || Testing()) framelimiter::AddTickListener(&OnTick);
    logger::Info("AccessInput: hooks: controller state {}{}, button mash {}",
                 !lockOk ? "off" : g_builtHook ? "ok" : "MISSING",
                 !lockOk || g_padBuild ? "" : " (pad map not found: no lock-on toggle)",
                 !mashOk ? "off" : g_mashHook ? "ok" : "MISSING");
    Reload();
}
}  // namespace fixes::accessinput
