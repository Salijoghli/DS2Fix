// The boss rematch's list (see bosslist.h). Opening, blocking and closing work as in cameditor.cpp: the menus get their
// own Back (menuclose.h) or Esc presses, the list opens after 0.25 s of gameplay, and the game gets no input until the key
// that closed it is up. The world stands still while the list is up.
#include "menu/bosslist.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

#include <imgui.h>

#include "esctap.h"
#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/rematch.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "menu/menuclose.h"
#include "menu/modpage.h"
#include "rematchlogic.h"
#include "timing.h"

namespace menu::bosslist {
namespace {
enum class St { Idle, Closing, Active, Releasing };
constexpr double kOpenTimeout = 12, kSettle = 0.25;

std::atomic<St> g_st{St::Idle};
std::atomic<bool> g_request{false}, g_eat{false};
// Present thread.
std::vector<fixes::rematch::Row> g_rows;  // while a rematch runs: one row, the way back
int g_sel = 0, g_last = 0;  // the row; the one of the last fight
bool g_running = false, g_pad = false;
unsigned g_held = ~0u;  // keys down in the last frame
double g_t0 = 0, g_repeat = 0, g_padRetry = 0;
esctap::Closer g_esc;
timing::Sustain g_settle;
menuclose::Closer g_close(3, "the boss list");

enum Key : unsigned { kUp = 1, kDown = 2, kOk = 4, kBack = 8 };
unsigned Keys(double now) {
    XINPUT_STATE p{};
    if (g_pad || now >= g_padRetry) {
        g_pad = input::ReadPad(0, &p) == ERROR_SUCCESS;
        if (!g_pad) g_padRetry = now + 1;
    }
    auto pad = [&](WORD b) { return g_pad && (p.Gamepad.wButtons & b); };
    unsigned k = 0;
    if (input::KeyDown(VK_UP) || input::KeyDown('W') || pad(XINPUT_GAMEPAD_DPAD_UP) || (g_pad && p.Gamepad.sThumbLY > 16000)) k |= kUp;
    if (input::KeyDown(VK_DOWN) || input::KeyDown('S') || pad(XINPUT_GAMEPAD_DPAD_DOWN) || (g_pad && p.Gamepad.sThumbLY < -16000)) k |= kDown;
    if (input::KeyDown(VK_RETURN) || input::KeyDown(VK_SPACE) || pad(XINPUT_GAMEPAD_A)) k |= kOk;
    if (input::KeyDown(VK_ESCAPE) || pad(XINPUT_GAMEPAD_B)) k |= kBack;
    return k;
}

void Shut() {
    g_eat = input::KeyDown(VK_ESCAPE) || input::KeyDown(VK_RETURN);
    fixes::framelimiter::SetFreeze(false);
    g_st = St::Releasing;
}

void Enter() {
    g_close.End();
    g_running = fixes::rematch::Active();
    g_rows = g_running ? std::vector<fixes::rematch::Row>{{"", "Give up: back to your last save", -1}} : fixes::rematch::Rows();
    g_sel = g_running ? 0 : std::clamp(g_last, 0, static_cast<int>(g_rows.size()) - 1);
    g_held = ~0u;  // what is down now doesn't act until it was up
    input::SetBlocked(true);
    input::TakeMouse();
    fixes::framelimiter::SetFreeze(true);
    g_st = St::Active;
    logger::Info("BossList: open ({} rows)", g_rows.size());
}

void HandleKeys(double now) {
    const unsigned k = Keys(now);
    unsigned hit = k & ~g_held;
    if (hit & (kUp | kDown)) g_repeat = now + 0.35;
    else if ((k & (kUp | kDown)) && g_held != ~0u && now >= g_repeat) hit |= k & (kUp | kDown), g_repeat = now + 0.08;
    g_held = g_held == ~0u && k ? ~0u : k;
    int n = static_cast<int>(g_rows.size());
    long wheel = input::TakeMouse().wheel;
    if ((hit & kUp) || wheel >= 120) g_sel = (g_sel + n - 1) % n;
    if ((hit & kDown) || wheel <= -120) g_sel = (g_sel + 1) % n;
    if (hit & kOk) {
        logger::Info("BossList: {}", g_running ? "give up" : g_rows[g_sel].key.c_str());
        if (g_running) fixes::rematch::GiveUp();
        else fixes::rematch::Start(g_rows[g_sel].key), g_last = g_sel;
        Shut();
    } else if (hit & kBack) {
        Shut();
    }
}

void KeyFilter(RAWKEYBOARD& k) {  // the release of the key that closed the list is not for the game
    if (!(k.Flags & RI_KEY_BREAK) || (k.VKey != VK_ESCAPE && k.VKey != VK_RETURN && k.VKey != VK_SPACE)) return;
    if (g_st == St::Active || g_eat.exchange(false)) {
        k.VKey = 0xFF;
        k.MakeCode = 0;
    }
}
}  // namespace

void InstallEarly() { input::AddKeyFilter(&KeyFilter); }
bool Available() { return fixes::camera::GameplayCameraActive() && !fixes::framelimiter::Loading(); }
bool Active() { return g_st == St::Active; }
bool Busy() { return g_st != St::Idle; }

void Open() {
    if (g_st == St::Idle && Available()) g_close.Arm();
    g_request = true;
}

bool Update() {
    const double now = timing::Seconds();
    switch (g_st.load()) {
        case St::Idle:
            if (!g_request.exchange(false)) return false;
            if (!Available()) {
                g_close.End();
                return false;
            }
            if (menu::IsOpen()) menu::Close();
            g_t0 = now;
            g_esc.Reset(now, 0.3);
            g_settle.Reset();
            g_close.Begin(now);
            g_st = St::Closing;
            return false;
        case St::Closing: {
            const bool gameplay = fixes::gamestate::InGameplay() && fixes::camera::GameplayCameraActive();
            if (!g_esc.held && g_settle.Update(gameplay, now, 3, kSettle)) {
                Enter();
                return true;
            }
            if (now - g_t0 > kOpenTimeout) {
                g_esc.Release();
                g_close.End();
                g_st = St::Idle;
                logger::Write("BossList: not opened, the game did not get back to gameplay");
                return false;
            }
            const bool paused = !gameplay && fixes::framelimiter::Paused() && !fixes::framelimiter::Loading() && !menu::IsOpen();
            const ::menuclose::Out plan = g_close.Step(now, gameplay);
            const unsigned sig = (menu::modpage::Shown() ? 1u : 0u) | (fixes::framelimiter::Paused() ? 2u : 0u) | (gameplay ? 4u : 0u);
            g_esc.Update(now, sig, plan.esc && paused && input::IsGameActive() && !input::Blocked(), 5);
            return false;
        }
        case St::Active:
            if (!input::Blocked()) input::SetBlocked(true);
            if (fixes::framelimiter::Loading() || fixes::camera::ScriptedCameraActive()) Shut();
            else HandleKeys(now);
            return g_st == St::Active;
        case St::Releasing:
            if (Keys(now)) return false;
            input::SetBlocked(menu::IsOpen());
            g_st = St::Idle;
            return false;
    }
    return false;
}

void Draw() {
    if (g_st != St::Active) return;
    auto& io = ImGui::GetIO();
    const float s = io.DisplaySize.y / 1080.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(36 * s, 26 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.88f));
    ImFont* font = menu::SerifFont();
    if (font) ImGui::PushFont(font);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("Boss rematch##ds2fix", nullptr, flags)) {
        // Text `px` pixels high on a 1080 lines screen, whatever font there is.
        const float base = (font ? menu::kSerifPx : 13.0f) * io.FontGlobalScale;
        auto size = [&](float px) { ImGui::SetWindowFontScale(px * s / base); };
        const ImVec4 kText(0.8f, 0.8f, 0.8f, 1), kDim(0.55f, 0.55f, 0.55f, 1), kSel(1, 1, 1, 1);
        const float w = 640 * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        size(40);
        ImGui::TextColored(kText, "Boss rematch");
        size(26);
        const float h = ImGui::GetTextLineHeight();
        auto right = [&](const ImVec2& p, const char* t, const ImVec4& c) {
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + w - ImGui::CalcTextSize(t).x, p.y), ImGui::GetColorU32(c), t);
        };
        if (!g_running) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            right(ImVec2(p.x, p.y - h - 6 * s), "Best time", kDim);
        }
        ImGui::Dummy(ImVec2(w, 8 * s));
        for (int i = 0; i < static_cast<int>(g_rows.size()); ++i) {
            const bool sel = i == g_sel;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (sel)
                dl->AddRectFilled(ImVec2(p.x - 12 * s, p.y - 4 * s), ImVec2(p.x + w + 12 * s, p.y + h + 4 * s), IM_COL32(38, 48, 170, 190));
            ImGui::TextColored(sel ? kSel : kText, "%s", g_rows[i].name.c_str());
            if (!g_running) right(p, rematchlogic::Clock(g_rows[i].best).c_str(), sel ? kSel : kText);
            ImGui::Dummy(ImVec2(w, 3 * s));
        }
        size(21);
        ImGui::Dummy(ImVec2(w, 6 * s));
        if (!g_running) {
            ImGui::TextColored(kDim, "Nothing of a rematch is saved. Afterwards your last save is loaded:");
            ImGui::TextColored(kDim, "what you did since then is lost, so save before you start.");
            ImGui::Dummy(ImVec2(w, 6 * s));
        }
        size(24);
        ImGui::TextColored(kText, g_pad ? "A  %s          B  Close" : "Enter  %s          Esc  Close", g_running ? "Give up" : "Fight");
    }
    ImGui::End();
    if (font) ImGui::PopFont();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
}  // namespace menu::bosslist
