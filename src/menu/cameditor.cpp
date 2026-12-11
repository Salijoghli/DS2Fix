// Live camera editor (see cameditor.h).
//
// Opening: Open() (the rows' action, any thread; the editor has no key, an old [Camera] EditorKey is ignored) sets a
// request; Update (Present
// thread, called by the overlay every frame) takes it: it closes the F2 menu, then gets the game back to gameplay.
// Direct closing (camedopenlogic.h; F2 Dev > Testing switch, on by default): the Mod Settings page and then the pause
// menu get the Back their own Esc / Cancel release runs, called in the movies on the game thread (menu/modpage.cpp,
// menu/native.cpp: gfx::SendKeyUp), and the pause menu that comes back after the page is never drawn (hidden while
// closing). The player saw it for about a second when Esc presses did this (Back on the page, then the pause menu
// with its intro, then Esc). No key reaches the game. Fallback, and the switch off: while the game is paused or a menu
// window is in front, Esc is pressed as the player would (tools/modmenutest.ps1 does the same): each press held 0.1 s
// (the game reads keys once a frame, a down and up sent together were lost), the next one once the menu reacted
// (esctap.h), at most 5 in 12 s. Once the game has been in gameplay for 0.25 s the panel opens; otherwise the request
// is dropped (logged). Requests while one is under way are ignored (repeated clicks on the row restarted it).
//
// While open:
//   - the game gets no input (input::SetBlocked, re-asserted every frame); the editor reads the keys with
//     GetAsyncKeyState (input::KeyDown), the mouse from the blocked raw input (input::TakeMouse) and the pad itself;
//   - the values apply live: fov::SetScaleLive and camera::SetLive set what the hooks use from the next frame on, so
//     the camera changes as in normal play (distance through the camera state, height / side through the rendered
//     matrix, shake when shaking). DS2Fix.ini is not touched;
//   - the HUD is hidden (hud::SetEditorOverride; H shows it, to judge HUD overlap);
//   - the world runs, Death standing still without input, unless F freezes it (fixes::framelimiter::SetFreeze: one pause count
//     of DS2Fix's own, as the pause menu holds one). Whether the camera's distance update still runs while frozen is
//     measured (camera::Probe().platformUpdates): if it stopped, the panel says distance applies after unfreezing;
//   - right mouse drag (or the right stick) turns the rendered view around Death (camera::SetOrbit), to look at the
//     framing from other sides; C centres it again. A preview only, never saved.
// Closing: Enter saves (settings::Write for each value that differs from the ini, which writes it and applies it as
// the menus do), Esc cancels (the opened values are put back exactly). A loading screen, a cutscene or dialogue camera
// or leaving gameplay (unless frozen) cancels. Input stays blocked until Esc / Enter / pad A / B are up, and the
// release of Esc / Enter is hidden from the game (it would act on a lone release: Back on the pause menu).

#include "menu/cameditor.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>

#include <imgui.h>

#include "camedopenlogic.h"
#include "config.h"
#include "esctap.h"
#include "fixes/camera.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "menu/modpage.h"
#include "settings.h"
#include "timing.h"

namespace menu::cameditor {
namespace {
namespace cam = fixes::camera;

struct RowDef {
    const wchar_t* section;
    const wchar_t* key;
    const char* name;
};
constexpr RowDef kRowDefs[kRows] = {
    {L"FOV", L"Scale", "Field of view"},       {L"Camera", L"Distance", "Distance"},
    {L"Camera", L"Height", "Height"},          {L"Camera", L"Side", "Side offset"},
    {L"Camera", L"Shake", "Shake"},
};
constexpr int kFov = 0, kDistance = 1, kShake = 4;
constexpr float kCoarse = 5.0f;          // Shift / RB: steps of 5
constexpr int kMaxEsc = 5;
constexpr double kOpenTimeout = 12.0;
constexpr double kGameplaySettle = 0.25;  // s of gameplay before the panel opens
constexpr double kLeaveGrace = 0.5;       // s out of gameplay (not frozen) before the editor cancels

const settings::Setting* SettingOf(int row) {
    static const settings::Setting* s[kRows] = {};
    static std::once_flag once;
    std::call_once(once, [] {
        for (int i = 0; i < kRows; ++i)
            for (auto& x : settings::All())
                if (std::wcscmp(x.section, kRowDefs[i].section) == 0 && std::wcscmp(x.key, kRowDefs[i].key) == 0) s[i] = &x;
    });
    return row >= 0 && row < kRows ? s[row] : nullptr;
}

enum class St { Idle, Closing, Active, Releasing };

// Everything below is guarded by g_mx (Present thread, the check's game-thread calls).
std::mutex g_mx;
St g_st = St::Idle;
float g_v[kRows] = {}, g_opened[kRows] = {};
int g_sel = 0;
bool g_hideHud = true, g_freeze = false;
int g_corner = 0;  // panel corner: 0 top left, 1 top right, 2 bottom right, 3 bottom left
float g_yaw = 0, g_pitch = 0;
unsigned g_drawn = 0;
double g_t0 = 0, g_leftSince = 0;
esctap::Closer g_escClose;  // closing the menus
unsigned g_lastSig = 0;
timing::Sustain g_settle;
unsigned g_lastUpdates = 0;
double g_updatesAt = 0;  // when camera::Probe().platformUpdates last moved
bool g_padConnected = false;
double g_padRetry = 0;

std::atomic<bool> g_request{false};
std::atomic<St> g_pub{St::Idle};  // g_st for other threads
std::atomic<bool> g_eatEsc{false}, g_eatEnter{false};

// Direct closing (camedopenlogic.h). g_direct: the Testing switch; the rest is for the opening under way, read by the
// game thread's menu hooks (MenuCloseNow, NoteMenu).
std::atomic<bool> g_direct{true};
bool g_directThis = false;
std::atomic<bool> g_hide{false}, g_back{false};
std::atomic<double> g_menuSeenAt{-1};
std::atomic<int> g_pageBacks{0}, g_listBacks{0};

void EndMenuClose() {
    g_hide = false;
    g_back = false;
}

// ---- keys
struct Edge {
    bool was = false;
    bool Update(bool down) {
        bool e = down && !was;
        was = down;
        return e;
    }
};
// Press, then repeat after 0.35 s every 60 ms while held.
struct Repeat {
    bool was = false;
    double next = 0;
    bool Update(bool down, double now) {
        if (!down) {
            was = false;
            return false;
        }
        if (!was) {
            was = true;
            next = now + 0.35;
            return true;
        }
        if (now < next) return false;
        next = now + 0.06;
        return true;
    }
};
Repeat g_up, g_down, g_left, g_right;
Edge g_enter, g_esc, g_r, g_h, g_f, g_c, g_tab, g_padA, g_padB, g_padX, g_padY, g_padLB, g_padBack;

bool Shift() { return input::KeyDown(VK_SHIFT); }

// ---- values
float Step(int row) { return settings::Step(*SettingOf(row)); }

void ReadLive(float* v) {
    cam::Live l = cam::GetLive();
    v[0] = fixes::fov::Scale();
    v[1] = l.distance;
    v[2] = l.height;
    v[3] = l.side;
    v[4] = l.shake;
}

void ApplyLive(const float* v) {
    fixes::fov::SetScaleLive(v[0]);
    cam::SetLive({v[1], v[2], v[3], v[4]});
}

std::string Text(int row, float f) {
    settings::Value v;
    v.f = f;
    return settings::Format(*SettingOf(row), v);
}

std::string Describe(const float* v) {
    std::string s;
    for (int i = 0; i < kRows; ++i) s += std::string(i ? ", " : "") + kRowDefs[i].name + " " + Text(i, v[i]);
    return s;
}

void SetValue(int row, float f) {
    auto& s = *SettingOf(row);
    f = std::round(f * 10000.0f) / 10000.0f;  // no float noise (0.1 + 3 * 0.1) in the ini
    g_v[row] = std::clamp(f, s.min, s.max);
    ApplyLive(g_v);
}

// One step (the menus' slider step: 0.02 for the FOV and distance, 2 for height / side, 1 % for shake), or
// five; values off the step grid (typed into the ini) land on it with the first step.
void Adjust(int row, int dir, bool coarse) {
    float step = Step(row) * (coarse ? kCoarse : 1.0f);
    float f = g_v[row] + dir * step;
    float base = Step(row);
    f = std::round(f / base) * base;
    SetValue(row, f);
}

void ResetRow(int row) { SetValue(row, SettingOf(row)->def); }

// ---- open / close
void SyncKeys() {  // keys held when the panel opens (Space / Enter from a menu) don't act until released and pressed
    for (Edge* e : {&g_enter, &g_esc, &g_r, &g_h, &g_f, &g_c, &g_tab}) e->was = true;
    for (Edge* e : {&g_padA, &g_padB, &g_padX, &g_padY, &g_padLB, &g_padBack}) e->was = true;
    for (Repeat* r : {&g_up, &g_down, &g_left, &g_right}) {
        r->was = true;
        r->next = 1e300;
    }
}

void SetState(St s) {
    g_st = s;
    g_pub = s;
}

void Enter(double now) {
    ReadLive(g_opened);
    std::memcpy(g_v, g_opened, sizeof g_v);
    g_sel = 0;
    g_yaw = g_pitch = 0;
    g_drawn = 0;
    g_freeze = false;
    g_leftSince = 0;
    g_lastUpdates = cam::Probe().platformUpdates;
    g_updatesAt = now;
    SyncKeys();
    input::SetBlocked(true);
    input::TakeMouse();  // movement from before
    fixes::hud::SetEditorOverride(g_hideHud ? 1 : 0);
    fixes::framelimiter::SetFreeze(false);
    cam::SetProbe(true);
    cam::SetOrbit(true, 0, 0);
    SetState(St::Active);
    EndMenuClose();
    logger::Info("CameraEditor: opened ({}{} Esc tap(s), {} Mod Settings page Back(s), {} pause list Back(s) to get back to "
                 "gameplay): {}; HUD {}, world running",
                 g_directThis ? "direct closing, " : "Esc presses, ", g_escClose.count, g_pageBacks.load(),
                 g_listBacks.load(), Describe(g_v), g_hideHud ? "hidden" : "shown");
}

// Save: each value whose text differs from the ini's goes through settings::Write (ini + the module's Reload), as the
// menus write it; then both modules read the ini again, so what runs is exactly what the ini says.
void Close(bool save, const char* why) {
    if (g_st != St::Active) return;
    if (save) {
        std::string written;
        for (int i = 0; i < kRows; ++i) {
            auto& s = *SettingOf(i);
            settings::Value nv;
            nv.f = g_v[i];
            if (settings::Format(s, nv) == settings::Format(s, settings::Read(s))) continue;
            settings::Write(s, nv);
            written += std::string(written.empty() ? "" : ", ") + settings::Narrow(s.section) + "." +
                       settings::Narrow(s.key) + " = " + settings::Narrow(config::GetString(s.section, s.key));
        }
        fixes::fov::Reload();
        fixes::camera::Reload();
        logger::Info("CameraEditor: saved ({}): {}", written.empty() ? "no value changed, DS2Fix.ini not written"
                                                                    : "DS2Fix.ini " + written,
                     Describe(g_v));
    } else {
        ApplyLive(g_opened);
        std::memcpy(g_v, g_opened, sizeof g_v);
        logger::Info("CameraEditor: cancelled{}{}{}, DS2Fix.ini not written, values back to the opened ones: {}",
                     why ? " (" : "", why ? why : "", why ? ")" : "", Describe(g_opened));
    }
    cam::SetOrbit(false);
    cam::SetProbe(false);
    fixes::framelimiter::SetFreeze(false);
    fixes::hud::SetEditorOverride(-1);
    g_freeze = false;
    SetState(St::Releasing);
}

bool PadDown(const XINPUT_STATE& p, WORD b) { return g_padConnected && (p.Gamepad.wButtons & b); }

// A key and its pad button: both edge trackers run every frame.
bool Either(Edge& key, bool keyDown, Edge& button, bool buttonDown) {
    bool a = key.Update(keyDown), b = button.Update(buttonDown);
    return a || b;
}

// The panel's keys, mouse and pad (Present thread, while open).
void HandleInput(double now) {
    XINPUT_STATE pad{};
    if (g_padConnected || now >= g_padRetry) {  // XInput is slow on empty slots: retry a missing pad once a second
        g_padConnected = input::ReadPad(0, &pad) == ERROR_SUCCESS;
        if (!g_padConnected) g_padRetry = now + 1.0;
    }
    bool coarse = Shift() || PadDown(pad, XINPUT_GAMEPAD_RIGHT_SHOULDER);
    if (g_up.Update(input::KeyDown(VK_UP) || input::KeyDown('W') || PadDown(pad, XINPUT_GAMEPAD_DPAD_UP), now))
        g_sel = (g_sel + kRows - 1) % kRows;
    if (g_down.Update(input::KeyDown(VK_DOWN) || input::KeyDown('S') || PadDown(pad, XINPUT_GAMEPAD_DPAD_DOWN), now))
        g_sel = (g_sel + 1) % kRows;
    if (g_left.Update(input::KeyDown(VK_LEFT) || input::KeyDown('A') || PadDown(pad, XINPUT_GAMEPAD_DPAD_LEFT), now))
        Adjust(g_sel, -1, coarse);
    if (g_right.Update(input::KeyDown(VK_RIGHT) || input::KeyDown('D') || PadDown(pad, XINPUT_GAMEPAD_DPAD_RIGHT), now))
        Adjust(g_sel, +1, coarse);
    auto mouse = input::TakeMouse();
    for (long w = mouse.wheel; w >= 120; w -= 120) Adjust(g_sel, +1, coarse);  // wheel away from you: more
    for (long w = mouse.wheel; w <= -120; w += 120) Adjust(g_sel, -1, coarse);
    if (Either(g_r, input::KeyDown('R'), g_padX, PadDown(pad, XINPUT_GAMEPAD_X))) {
        if (Shift()) {
            for (int i = 0; i < kRows; ++i) ResetRow(i);
            logger::Info("CameraEditor: every value reset to the default");
        } else {
            ResetRow(g_sel);
        }
    }
    if (Either(g_h, input::KeyDown('H'), g_padY, PadDown(pad, XINPUT_GAMEPAD_Y))) {
        g_hideHud = !g_hideHud;
        fixes::hud::SetEditorOverride(g_hideHud ? 1 : 0);
    }
    if (Either(g_f, input::KeyDown('F'), g_padBack, PadDown(pad, XINPUT_GAMEPAD_BACK))) {
        g_freeze = !g_freeze;
        fixes::framelimiter::SetFreeze(g_freeze);
        g_updatesAt = now;
    }
    if (g_tab.Update(input::KeyDown(VK_TAB))) g_corner = (g_corner + 1) % 4;
    // Orbit: right mouse drag (0.25 deg per count) or the right stick (90 deg/s at full tilt).
    if (mouse.buttons[1]) {
        g_yaw -= mouse.dx * 0.25f;
        g_pitch += mouse.dy * 0.25f;
    }
    if (g_padConnected) {
        auto stick = [](SHORT v) {
            float f = v / 32767.0f;
            return std::fabs(f) < 0.25f ? 0.0f : f;
        };
        static double last = now;
        float dt = static_cast<float>(std::clamp(now - last, 0.0, 0.1));
        last = now;
        g_yaw -= stick(pad.Gamepad.sThumbRX) * 90.0f * dt;
        g_pitch -= stick(pad.Gamepad.sThumbRY) * 90.0f * dt;
    }
    if (Either(g_c, input::KeyDown('C'), g_padLB, PadDown(pad, XINPUT_GAMEPAD_LEFT_SHOULDER))) g_yaw = g_pitch = 0;
    g_yaw = std::remainder(g_yaw, 360.0f);
    g_pitch = std::clamp(g_pitch, -60.0f, 70.0f);
    cam::SetOrbit(true, g_yaw, g_pitch);
    if (Either(g_enter, input::KeyDown(VK_RETURN), g_padA, PadDown(pad, XINPUT_GAMEPAD_A))) {
        g_eatEnter = input::KeyDown(VK_RETURN);
        Close(true, nullptr);
    } else if (Either(g_esc, input::KeyDown(VK_ESCAPE), g_padB, PadDown(pad, XINPUT_GAMEPAD_B))) {
        g_eatEsc = input::KeyDown(VK_ESCAPE);
        Close(false, nullptr);
    }
}

// Pad A down (closing: its release would reach the pause list). An empty slot is asked once a second (XInput is slow).
bool PadA(double now) {
    XINPUT_STATE p{};
    if (!g_padConnected && now < g_padRetry) return false;
    g_padConnected = input::ReadPad(0, &p) == ERROR_SUCCESS;
    if (!g_padConnected) g_padRetry = now + 1.0;
    return g_padConnected && (p.Gamepad.wButtons & XINPUT_GAMEPAD_A);
}

bool PadAorB() {
    XINPUT_STATE p{};
    return g_padConnected && input::ReadPad(0, &p) == ERROR_SUCCESS &&
           (p.Gamepad.wButtons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B));
}

// Raw keyboard filter: the release of the Esc / Enter that closed the panel (and any while it is open) is hidden.
void KeyFilter(RAWKEYBOARD& k) {
    if (!(k.Flags & RI_KEY_BREAK)) return;
    bool open = g_pub.load() == St::Active;
    if ((k.VKey == VK_ESCAPE && (open || g_eatEsc.exchange(false))) ||
        (k.VKey == VK_RETURN && (open || g_eatEnter.exchange(false)))) {
        k.VKey = 0xFF;
        k.MakeCode = 0;
    }
}

// What the closing can see of the menus (any thread): the Mod Settings page, paused, gameplay.
unsigned MenuSig() {
    return (menu::modpage::Shown() ? 1u : 0u) | (fixes::framelimiter::Paused() ? 2u : 0u) |
           (fixes::gamestate::InGameplay() ? 4u : 0u);
}

void UpdateLocked(double now) {
    if (g_st != St::Idle && g_request.exchange(false))
        logger::Info("CameraEditor: requested again while {}, ignored",
                     g_st == St::Closing ? "closing the menus" : g_st == St::Active ? "open" : "closing");
    switch (g_st) {
        case St::Idle: {
            if (!g_request.exchange(false)) return;
            if (!Available()) {
                EndMenuClose();
                logger::Write("CameraEditor: not opened (no game loaded, or a cutscene / loading screen)");
                return;
            }
            bool wasMenu = menu::IsOpen();
            if (wasMenu) menu::Close();
            g_t0 = now;
            g_escClose.Reset(now, 0.3);  // first press 0.3 s after the request (the F2 menu's own close first)
            g_lastSig = MenuSig();
            g_settle.Reset();
            g_directThis = g_direct.load();
            g_menuSeenAt = -1;
            g_pageBacks = 0;
            g_listBacks = 0;
            g_back = false;
            g_hide = g_directThis;  // from now on: the pause list that comes back is never drawn
            SetState(St::Closing);
            logger::Info("CameraEditor: requested ({}{}), returning to gameplay ({})", wasMenu ? "F2 menu closed, " : "",
                         fixes::gamestate::InGameplay() ? "in gameplay" : "game paused or a menu in front",
                         g_directThis ? "direct: the menus' own Back, the pause menu hidden" : "Esc presses");
            return;
        }
        case St::Closing: {
            bool gameplay = fixes::gamestate::InGameplay() && cam::GameplayCameraActive();
            if (!g_escClose.held && g_settle.Update(gameplay, now, 3, kGameplaySettle)) {
                logger::Info("CameraEditor: back in gameplay after {:.1f} s", now - g_t0);
                return Enter(now);
            }
            if (now - g_t0 > kOpenTimeout) {
                g_escClose.Release();
                EndMenuClose();
                SetState(St::Idle);
                logger::Info("CameraEditor: NOT opened, the game did not get back to gameplay within {:.0f} s ({} Esc "
                             "taps; paused {}, loading {})",
                             kOpenTimeout, g_escClose.count, fixes::framelimiter::Paused() ? 1 : 0, fixes::framelimiter::Loading() ? 1 : 0);
                return;
            }
            // Esc only while the game is paused (pause menu, Mod Settings page) or a menu window is in front: in
            // gameplay it would open the pause menu.
            bool paused = !gameplay && fixes::framelimiter::Paused() && !fixes::framelimiter::Loading() && !menu::IsOpen();
            camedopen::In in;
            in.direct = g_directThis;
            in.sinceRequest = now - g_t0;
            in.acceptHeld = input::KeyDown(VK_RETURN) || input::KeyDown(VK_SPACE) || input::KeyDown(VK_LBUTTON) || PadA(now);
            in.f2Open = menu::IsOpen();
            in.blocked = input::Blocked();
            double seen = g_menuSeenAt.load();
            in.sinceMenuSeen = seen < 0 ? 1e9 : now - seen;
            const camedopen::Out plan = camedopen::Decide(in);
            g_back = plan.back && !gameplay;
            unsigned sig = MenuSig();
            if (sig != g_lastSig) {
                g_lastSig = sig;
                logger::Info("CameraEditor: now Mod Settings page {}, paused {}, gameplay {} ({:.1f} s)", sig & 1,
                             (sig >> 1) & 1, (sig >> 2) & 1, now - g_t0);
            }
            switch (g_escClose.Update(now, sig, plan.esc && paused && input::IsGameActive() && !input::Blocked(), kMaxEsc)) {
                case esctap::Closer::Step::Pressed:
                    logger::Info("CameraEditor: Esc {} down to close the menus (Mod Settings page {}, paused {}, "
                                 "gameplay {})",
                                 g_escClose.count, sig & 1, (sig >> 1) & 1, (sig >> 2) & 1);
                    break;
                case esctap::Closer::Step::Released:
                    logger::Info("CameraEditor: Esc {} up", g_escClose.count);
                    break;
                default:
                    break;
            }
            return;
        }
        case St::Active: {
            if (!input::Blocked()) input::SetBlocked(true);  // someone else gave the block back (key capture end, ...)
            if (fixes::framelimiter::Loading()) return Close(false, "loading screen");
            if (cam::ScriptedCameraActive()) return Close(false, "a cutscene or dialogue camera started");
            if (!g_freeze && !fixes::framelimiter::Frozen() && !fixes::gamestate::InGameplay()) {
                if (g_leftSince == 0) g_leftSince = now;
                if (now - g_leftSince > kLeaveGrace)
                    return Close(false, "left gameplay");
            } else {
                g_leftSince = 0;
            }
            unsigned updates = cam::Probe().platformUpdates;
            if (updates != g_lastUpdates) {
                g_lastUpdates = updates;
                g_updatesAt = now;
            }
            HandleInput(now);
            return;
        }
        case St::Releasing:
            if (input::KeyDown(VK_ESCAPE) || input::KeyDown(VK_RETURN) || PadAorB()) return;
            input::SetBlocked(menu::IsOpen());
            SetState(St::Idle);
            logger::Info("CameraEditor: closed, input back to the game");
            return;
    }
}

// ---- panel
ImVec2 PanelPos(const ImVec2& display, const ImVec2& size, float margin) {
    bool right = g_corner == 1 || g_corner == 2, bottom = g_corner >= 2;
    return {right ? display.x - size.x - margin : margin, bottom ? display.y - size.y - margin : margin};
}

void DrawLocked() {
    auto& io = ImGui::GetIO();
    float scale = std::max(1.0f, io.DisplaySize.y / 1080.0f);
    float margin = 24.0f * scale;
    static ImVec2 lastSize(0, 0);
    ImGui::SetNextWindowPos(PanelPos(io.DisplaySize, lastSize, margin), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.82f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove;
    if (!ImGui::Begin("Camera editor##ds2fix", nullptr, flags)) {
        ImGui::End();
        return;
    }
    ++g_drawn;
    ImGui::TextUnformatted("Camera editor");
    ImGui::SameLine();
    ImGui::TextDisabled(g_freeze ? "  world frozen" : "  world running");
    ImGui::Separator();
    const float labelW = ImGui::CalcTextSize("Field of view  ").x;
    const float barW = 220.0f * scale * 1.25f;
    const bool frozenStill = g_freeze && timing::Seconds() - g_updatesAt > 0.5;  // the camera's own update stopped
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < kRows; ++i) {
        auto& s = *SettingOf(i);
        bool sel = i == g_sel;
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = ImGui::GetTextLineHeight();
        if (sel)
            dl->AddRectFilled(ImVec2(p.x - 4 * scale, p.y - 2 * scale), ImVec2(p.x + labelW + barW + 8 * scale, p.y + h + 2 * scale),
                              ImGui::GetColorU32(ImGuiCol_Header));
        ImGui::TextColored(sel ? ImVec4(1, 0.85f, 0.45f, 1) : ImVec4(0.9f, 0.9f, 0.9f, 1), "%s%s", kRowDefs[i].name,
                           g_v[i] != g_opened[i] ? " *" : "");
        ImGui::SameLine(labelW);
        float frac = (g_v[i] - s.min) / (s.max - s.min);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, sel ? ImVec4(0.85f, 0.62f, 0.25f, 1) : ImVec4(0.45f, 0.45f, 0.5f, 1));
        ImGui::ProgressBar(std::clamp(frac, 0.0f, 1.0f), ImVec2(barW, h), Text(i, g_v[i]).c_str());
        ImGui::PopStyleColor();
        // The default's place on the bar.
        ImVec2 bmin = ImGui::GetItemRectMin(), bmax = ImGui::GetItemRectMax();
        float dx = bmin.x + (bmax.x - bmin.x) * ((s.def - s.min) / (s.max - s.min));
        dl->AddLine(ImVec2(dx, bmin.y), ImVec2(dx, bmax.y), IM_COL32(255, 255, 255, 140), 1.5f * scale);
        const char* note = nullptr;
        if (i == kShake) note = "shows on hits and landings";
        if (i == kDistance && frozenStill) note = "applies when the world runs (F)";
        if (note && sel) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + labelW);
            ImGui::TextDisabled("%s", note);
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("Up/Down select    Left/Right, wheel change (Shift x5)");
    ImGui::TextDisabled("R reset value    Shift+R reset all");
    ImGui::TextDisabled("Right drag look around    C centre    Tab move panel");
    ImGui::TextDisabled("H HUD (%s)    F %s the world", g_hideHud ? "hidden" : "shown", g_freeze ? "run" : "freeze");
    if (g_padConnected) ImGui::TextDisabled("Pad: D-pad, RB x5, X reset, Y HUD, LB centre, A save, B cancel");
    ImGui::TextColored(ImVec4(1, 0.85f, 0.45f, 1), "Enter save    Esc cancel");
    lastSize = ImGui::GetWindowSize();
    ImGui::End();
}
}  // namespace

void InstallEarly() { input::AddKeyFilter(&KeyFilter); }

void Open() {
    // Direct closing hides the pause list from this frame on (the F2 menu's row over the pause menu: taken at the next
    // Present, the list was drawn once more after the F2 menu closed; run 2 on 2026-12-11). Update undoes it if the
    // request is ignored or dropped.
    if (g_direct.load() && g_pub.load() == St::Idle && Available()) g_hide = true;
    g_request = true;
}

bool Available() { return cam::GameplayCameraActive() && !fixes::framelimiter::Loading(); }

bool Active() { return g_pub.load() == St::Active; }

bool Busy() { return g_pub.load() != St::Idle; }

bool DirectClose() { return g_direct.load(); }
void SetDirectClose(bool on) {
    g_direct = on;
    logger::Info("CameraEditor: {} (F2 Dev > Testing)", on ? "direct closing: the menus' own Back, the pause menu hidden"
                                                             : "closing the menus with Esc presses (as before)");
}

MenuClose MenuCloseNow() {
    if (!g_hide.load()) return MenuClose::None;
    return g_back.load() ? MenuClose::HideAndBack : MenuClose::Hide;
}

void NoteMenu(int kind, bool backSent) {
    g_menuSeenAt = timing::Seconds();
    if (backSent) ++(kind == 0 ? g_pageBacks : g_listBacks);
}

bool Update() {
    std::lock_guard lock(g_mx);
    UpdateLocked(timing::Seconds());
    return g_st == St::Active;
}

void Draw() {
    std::lock_guard lock(g_mx);
    if (g_st == St::Active) DrawLocked();
}

Status GetStatus() {
    std::lock_guard lock(g_mx);
    Status s;
    s.active = g_st == St::Active;
    std::memcpy(s.values, g_v, sizeof g_v);
    std::memcpy(s.opened, g_opened, sizeof g_opened);
    s.hudHidden = g_st == St::Active && g_hideHud;
    s.frozen = g_st == St::Active && g_freeze;
    s.drawn = g_drawn;
    s.orbitYaw = g_yaw;
    s.orbitPitch = g_pitch;
    s.escTaps = g_escClose.count;
    s.pageBacks = g_pageBacks.load();
    s.listBacks = g_listBacks.load();
    return s;
}

const char* RowName(int row) { return row >= 0 && row < kRows ? kRowDefs[row].name : ""; }
float RowMin(int row) { return SettingOf(row)->min; }
float RowMax(int row) { return SettingOf(row)->max; }
float RowDefault(int row) { return SettingOf(row)->def; }

void TestAdjust(int row, int dir, bool coarse) {
    std::lock_guard lock(g_mx);
    if (g_st == St::Active && row >= 0 && row < kRows) Adjust(row, dir, coarse);
}

void TestSet(int row, float value) {
    std::lock_guard lock(g_mx);
    if (g_st == St::Active && row >= 0 && row < kRows) SetValue(row, value);
}

void TestOrbit(float yawDeg, float pitchDeg) {
    std::lock_guard lock(g_mx);
    if (g_st != St::Active) return;
    g_yaw = yawDeg;
    g_pitch = std::clamp(pitchDeg, -60.0f, 70.0f);
    cam::SetOrbit(true, g_yaw, g_pitch);
}

void TestFreeze(bool on) {
    std::lock_guard lock(g_mx);
    if (g_st != St::Active) return;
    g_freeze = on;
    fixes::framelimiter::SetFreeze(on);
    g_updatesAt = timing::Seconds();
}

void TestClose(bool save) {
    std::lock_guard lock(g_mx);
    Close(save, nullptr);
}
}  // namespace menu::cameditor
