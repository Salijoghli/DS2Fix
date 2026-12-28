// The boss rematch's list (see bosslist.h). Opening, blocking and closing work as in cameditor.cpp: the menus get their
// own Back (menuclose.h) or Esc presses, the list opens after 0.25 s of gameplay, and the game gets no input until the key
// that closed it is up. The world stands still while the list is up.
#include "menu/bosslist.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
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
std::vector<fixes::rematch::Row> g_rows;
int g_sel = 0, g_last = 0;  // the row; the one of the last fight
int g_top = 0;              // the first row shown
constexpr int kShown = 16;  // rows at once
bool g_pad = false;
unsigned g_held = ~0u;  // keys down in the last frame
double g_t0 = 0, g_repeat = 0, g_padRetry = 0;
// The mouse: its place on the screen, shown once it moves and hidden again by a key or the controller. What it can point at was
// laid out by the last Draw: the rows, then "Fight" and "Close".
struct Area {
    float l = 0, t = 0, r = 0, b = 0;
    bool Has(float x, float y) const { return x >= l && x < r && y >= t && y < b; }
};
std::vector<Area> g_rowAreas;
Area g_okArea, g_backArea;
float g_mx = 0, g_my = 0, g_dw = 0, g_dh = 0;
bool g_pointer = false, g_button = true;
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
    g_rows = fixes::rematch::Rows();
    g_sel = std::clamp(g_last, 0, static_cast<int>(g_rows.size()) - 1);
    g_held = ~0u;  // what is down now doesn't act until it was up
    input::SetBlocked(true);
    input::TakeMouse();
    g_pointer = false;
    g_button = true;  // the click on the menu row, until it is let go
    g_rowAreas.clear();
    g_mx = g_dw / 2, g_my = g_dh / 2;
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
    const input::MouseInput m = input::TakeMouse();
    const long wheel = m.wheel;
    if (hit) g_pointer = false;
    if ((m.dx || m.dy) && g_dw > 0) {
        if (g_mx <= 0 && g_my <= 0) g_mx = g_dw / 2, g_my = g_dh / 2;
        const float speed = std::max(1.0f, g_dh / 1080.0f);
        g_mx = std::clamp(g_mx + m.dx * speed, 0.0f, g_dw - 1);
        g_my = std::clamp(g_my + m.dy * speed, 0.0f, g_dh - 1);
        g_pointer = true;
        for (size_t i = 0; i < g_rowAreas.size(); ++i)
            if (g_rowAreas[i].Has(g_mx, g_my)) g_sel = std::min(g_top + static_cast<int>(i), n - 1);
    }
    const bool click = m.buttons[0] && !g_button;
    g_button = m.buttons[0];
    if (click && g_pointer) {
        const int at = g_sel - g_top;
        const bool row = at >= 0 && at < static_cast<int>(g_rowAreas.size()) && g_rowAreas[at].Has(g_mx, g_my);
        if (row || g_okArea.Has(g_mx, g_my)) hit |= kOk;
        else if (g_backArea.Has(g_mx, g_my)) hit |= kBack;
    }
    if ((hit & kUp) || wheel >= 120) g_sel = (g_sel + n - 1) % n;
    if ((hit & kDown) || wheel <= -120) g_sel = (g_sel + 1) % n;
    if (hit & kOk) {
        logger::Info("BossList: {}", g_rows[g_sel].key);
        fixes::rematch::Start(g_rows[g_sel].key);
        g_last = g_sel;
        Shut();
    } else if (hit & kBack) {
        Shut();
    }
}

// ---- the look of the game's menus
// Text at `px` pixels, with the blue glow of the game's highlighted rows.
void GlowText(ImDrawList* dl, const ImVec2& p, float px, const char* t, bool glow, ImU32 color) {
    ImFont* f = ImGui::GetFont();
    if (glow)
        for (int ring = 3; ring >= 1; --ring)
            for (int i = 0; i < 12; ++i) {
                const float a = i * 0.5236f, d = ring * px * 0.055f;
                dl->AddText(f, px, ImVec2(p.x + std::cos(a) * d, p.y + std::sin(a) * d), IM_COL32(52, 48, 255, 34), t);
            }
    dl->AddText(f, px, p, color, t);
}

// A prompt as in the bar at the bottom of the game's menus: the controller's round button or a key, then what it does.
// Returns its width; `area` is what a click can hit.
float Prompt(ImDrawList* dl, const ImVec2& p, float px, bool pad, const char* key, ImU32 color, const char* what, Area& area) {
    ImFont* f = ImGui::GetFont();
    const float h = px * 1.35f, small = pad ? px * 0.86f : px * 0.62f;
    const ImVec2 k = f->CalcTextSizeA(small, FLT_MAX, 0, key), w = f->CalcTextSizeA(px, FLT_MAX, 0, what);
    const float kw = pad ? h : std::max(h, k.x + px * 0.6f);
    const ImVec2 c(p.x + kw / 2, p.y + h / 2);
    if (pad) {
        dl->AddCircleFilled(c, h / 2, IM_COL32(24, 24, 24, 255), 32);
        dl->AddCircleFilled(c, h / 2 - px * 0.07f, color, 32);
        dl->AddCircleFilled(ImVec2(c.x - h * 0.08f, c.y - h * 0.12f), h * 0.26f, IM_COL32(255, 255, 255, 38), 24);
    } else {
        const float round = px * 0.2f;
        dl->AddRectFilled(p, ImVec2(p.x + kw, p.y + h), IM_COL32(20, 24, 28, 255), round);
        dl->AddRectFilledMultiColor(ImVec2(p.x + 2, p.y + 2), ImVec2(p.x + kw - 2, p.y + h - 3), IM_COL32(104, 116, 128, 255),
                                    IM_COL32(104, 116, 128, 255), IM_COL32(56, 66, 76, 255), IM_COL32(56, 66, 76, 255));
        dl->AddRect(p, ImVec2(p.x + kw, p.y + h), IM_COL32(20, 24, 28, 255), round, 0, 2);
    }
    dl->AddText(f, small, ImVec2(c.x - k.x / 2, c.y - k.y / 2), pad ? IM_COL32(16, 16, 16, 255) : IM_COL32(236, 240, 244, 255), key);
    const float total = kw + px * 0.45f + w.x;
    area = {p.x - px * 0.3f, p.y - px * 0.3f, p.x + total + px * 0.3f, p.y + h + px * 0.3f};
    const bool over = g_pointer && area.Has(g_mx, g_my);
    dl->AddText(f, px, ImVec2(p.x + kw + px * 0.45f, c.y - w.y / 2), over ? IM_COL32(255, 217, 115, 255) : IM_COL32(222, 222, 222, 255), what);
    return total;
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
bool Available() {  // not during a rematch: giving it up is in the pause menu (menu/native.cpp)
    return fixes::camera::GameplayCameraActive() && !fixes::framelimiter::Loading() && !fixes::rematch::Active();
}
bool Active() { return g_st == St::Active; }
bool Busy() { return g_st != St::Idle; }

void Open() {
    if (g_st == St::Idle && Available()) g_close.Arm();
    g_request = true;
}

bool Pointer(float& x, float& y) {
    x = g_mx, y = g_my;
    return g_st == St::Active && g_pointer;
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
            if (Keys(now) || input::TakeMouse().buttons[0]) return false;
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
    g_dw = io.DisplaySize.x, g_dh = io.DisplaySize.y;
    g_rowAreas.clear();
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
        const ImVec4 kText(0.8f, 0.8f, 0.8f, 1), kDim(0.55f, 0.55f, 0.55f, 1);
        const float w = 640 * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        size(40);
        ImGui::TextColored(kText, "Boss rematch");
        size(26);
        const float h = ImGui::GetTextLineHeight();
        auto right = [&](const ImVec2& p, const char* t, const ImVec4& c) {
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + w - ImGui::CalcTextSize(t).x, p.y), ImGui::GetColorU32(c), t);
        };
        {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            right(ImVec2(p.x, p.y - h - 6 * s), "Best time", kDim);
        }
        ImGui::Dummy(ImVec2(w, 10 * s));
        const float px = 26 * s, bar = 38 * s, gap = 5 * s;  // each row a black bar with a lighter edge, as the game's buttons
        const int n = static_cast<int>(g_rows.size());
        g_top = rematchlogic::FirstShown(g_top, g_sel, kShown, n);
        const ImVec2 list = ImGui::GetCursorScreenPos();
        for (int i = g_top; i < std::min(n, g_top + kShown); ++i) {
            const bool sel = i == g_sel;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const Area a{p.x - 12 * s, p.y, p.x + w + 12 * s, p.y + bar};
            g_rowAreas.push_back({a.l, a.t, a.r, a.b + gap});
            dl->AddRectFilled(ImVec2(a.l, a.t), ImVec2(a.r, a.b), sel ? IM_COL32(30, 30, 58, 255) : IM_COL32(22, 22, 24, 255), 3 * s);
            dl->AddRect(ImVec2(a.l, a.t), ImVec2(a.r, a.b), sel ? IM_COL32(92, 88, 232, 255) : IM_COL32(52, 52, 56, 255), 3 * s, 0, std::max(1.0f, 1.2f * s));
            const float y = p.y + (bar - px) / 2;
            const ImU32 col = sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(190, 190, 190, 255);
            GlowText(dl, ImVec2(p.x + 4 * s, y), px, g_rows[i].name.c_str(), sel, col);
            {
                const std::string t = rematchlogic::Clock(g_rows[i].best);
                const float tw = ImGui::GetFont()->CalcTextSizeA(px, FLT_MAX, 0, t.c_str()).x;
                GlowText(dl, ImVec2(p.x + w - 4 * s - tw, y), px, t.c_str(), sel, col);
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bar + gap));
        }
        if (n > kShown) {  // where the rows shown are in the list
            const float x = list.x + w + 20 * s, h2 = kShown * (bar + gap) - gap;
            dl->AddRectFilled(ImVec2(x, list.y), ImVec2(x + 5 * s, list.y + h2), IM_COL32(40, 40, 44, 255), 2 * s);
            dl->AddRectFilled(ImVec2(x, list.y + h2 * g_top / n), ImVec2(x + 5 * s, list.y + h2 * (g_top + kShown) / n), IM_COL32(120, 116, 200, 255), 2 * s);
        }
        ImGui::Dummy(ImVec2(w, 6 * s));
        size(21);
        {
            ImGui::TextColored(kDim, "Nothing of a rematch is saved. Afterwards your last save is loaded:");
            ImGui::TextColored(kDim, "what you did since then is lost, so save before you start.");
            ImGui::Dummy(ImVec2(w, 8 * s));
        }
        const bool pad = g_pad && input::PadUsedLast();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float first = Prompt(dl, p, 24 * s, pad, pad ? "A" : "Enter", IM_COL32(112, 178, 60, 255), "Fight", g_okArea);
        Prompt(dl, ImVec2(p.x + first + 44 * s, p.y), 24 * s, pad, pad ? "B" : "Esc", IM_COL32(214, 74, 56, 255), "Close", g_backArea);
        ImGui::Dummy(ImVec2(w, 24 * s * 1.35f));
    }
    ImGui::End();
    if (font) ImGui::PopFont();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
}  // namespace menu::bosslist
