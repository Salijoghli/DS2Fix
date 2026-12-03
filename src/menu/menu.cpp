// In-game settings menu: a Dear ImGui overlay drawn at IDirect3DDevice9::Present, generated from the settings
// registry (settings.cpp). Opened with [Menu] Key (default F2), or by the pause menu's "Mod Settings" entry when that
// menu has no Options row to open the native page with (menu/native.cpp). Closed with the key again, Esc, B on a
// controller or the window's X. While open it draws its own cursor and the game's input is blocked (input.cpp).
// The Windows cursor: the game's window class has no cursor and the game answers WM_SETCURSOR without setting one, so
// the shape it set at startup (the arrow) stays until someone sets another on its window thread. ImGui's Win32 backend
// hides the Windows cursor with SetCursor(NULL) while it draws its own (in NewFrame and on WM_SETCURSOR) and never
// sets it back, so after the menu had been open once the game's menus had no cursor shape: the pointer was invisible
// although the game showed it. The backend is told to leave the cursor alone (NoMouseCursorChange) and the menu does
// it: no shape while open, the arrow again when it closes and on every WM_SETCURSOR while it is closed (what the
// game's startup arrow is meant to give; whether it shows stays the game's ShowCursor count).
// Changes are written to DS2Fix.ini immediately and applied live where possible.

#include "menu/menu.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <imgui.h>
#include <backends/imgui_impl_dx9.h>
#include <backends/imgui_impl_win32.h>

#include "config.h"
#include "d3d9hook.h"
#include "hudpresetlogic.h"
#include "input.h"
#include "log.h"
#include "menu/cameditor.h"
#include "menu/devmenu.h"
#include "menu/photomode.h"
#include "settings.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace menu {
namespace {
HWND g_window = nullptr;
WNDPROC g_origWndProc = nullptr;
bool g_initialized = false;
std::atomic<bool> g_open{false};
int g_menuKey = VK_F2;
bool g_keyWasDown = false;
std::atomic<bool> g_openRequest{false};  // Open() was called
bool g_escWasDown = false;
bool g_padBWasDown = false;
// Closed with Esc or pad B: the game's input stays blocked until that key / button is up, and the Esc release is
// hidden from the game. Otherwise the game would get a lone release (or, for the pad, a fresh press of B) and treat it
// as Back on whatever is under the menu, e.g. close the pause menu the user wanted to return to.
bool g_holdBlock = false;
std::atomic<bool> g_eatEscRelease{false};
ULONGLONG g_closedAt = 0;
UINT g_cursorMsg = 0;  // registered message: the window thread sets the Windows cursor (wParam 1 = menu open: none)

// Cached values for the open menu, one per setting (read and written through the registry, as the native Mod
// Settings page does).
using Value = settings::Value;
std::vector<Value> g_values;
int g_binding = -1;            // index of the Key setting waiting for a key press
bool g_restartPending = false;
ULONGLONG g_lastPreview = 0;

using settings::Narrow;

void LoadValues() {
    auto& all = settings::All();
    g_values.assign(all.size(), {});
    for (size_t i = 0; i < all.size(); ++i) g_values[i] = settings::Read(all[i]);
}

// A colour choice (waypoint colour, ...) gets a swatch: the colour a choice name stands for, or false if it isn't one.
bool ColorOf(const wchar_t* name, ImVec4& out) {
    static const struct { const wchar_t* name; ImVec4 c; } kColors[] = {
        {L"Red", {0.92f, 0.22f, 0.20f, 1}},   {L"Orange", {1.00f, 0.55f, 0.12f, 1}}, {L"Yellow", {1.00f, 0.90f, 0.22f, 1}},
        {L"Green", {0.28f, 0.85f, 0.36f, 1}}, {L"Cyan", {0.22f, 0.85f, 0.95f, 1}},   {L"Blue", {0.28f, 0.48f, 1.00f, 1}},
        {L"Purple", {0.62f, 0.32f, 0.95f, 1}}, {L"Pink", {1.00f, 0.45f, 0.75f, 1}},  {L"White", {1.00f, 1.00f, 1.00f, 1}},
    };
    for (auto& k : kColors)
        if (_wcsicmp(k.name, name) == 0) {
            out = k.c;
            return true;
        }
    return false;
}

void Swatch(const ImVec4& c) {
    float h = ImGui::GetTextLineHeight();
    ImGui::ColorButton("##sw", c, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(h, h));
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
}

void Commit(size_t i) {
    auto& s = settings::All()[i];
    if (s.kind == settings::Kind::Action) return;  // buttons have no value
    unsigned gen = settings::Generation();
    if (settings::Write(s, g_values[i])) g_restartPending = true;
    if (settings::Generation() != gen) LoadValues();  // a preset changed other rows too
}

void ResetToDefault(size_t i) {
    auto& s = settings::All()[i];
    if (s.kind == settings::Kind::Action) return;
    g_values[i] = settings::Default(s);
    Commit(i);
}

// A setting's help as a tooltip, wrapped to at most 40% of the screen (about 60 characters at the least) so a long
// text never runs off the screen; ImGui keeps a tooltip that fits on screen.
void HelpTooltip(const char* text) {
    float width = std::max(ImGui::GetIO().DisplaySize.x * 0.4f, ImGui::GetFontSize() * 30.0f);
    width = std::min(width, ImGui::GetIO().DisplaySize.x - ImGui::GetStyle().WindowPadding.x * 4);
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(width);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void PollKeyBinding() {
    if (g_binding < 0) return;
    if (input::KeyDown(VK_ESCAPE)) {  // cancel (keys typed in another app don't count)
        g_binding = -1;
        return;
    }
    // Not the Windows / Alt / modifier keys, nothing while Alt is held (Alt+Tab), not the mouse buttons that click.
    if (int vk = input::PressedBindableKey()) {
        g_values[g_binding].text = config::KeyName(vk);
        Commit(g_binding);
        g_binding = -1;
    }
}

void DrawSetting(size_t i) {
    auto& s = settings::All()[i];
    auto& v = g_values[i];
    ImGui::PushID(static_cast<int>(i));
    bool changed = false;
    const char* label = s.label;
    switch (s.kind) {
        case settings::Kind::Bool: {
            bool b = v.f != 0;
            if (ImGui::Checkbox(label, &b)) {
                v.f = b ? 1.f : 0.f;
                changed = true;
            }
            break;
        }
        case settings::Kind::Float:
        case settings::Kind::Int: {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
            const char* fmt = s.format ? s.format : (s.kind == settings::Kind::Int ? "%.0f" : "%.2f");
            ImGui::SliderFloat("##v", &v.f, s.min, s.max, fmt);
            if (s.kind == settings::Kind::Int) v.f = std::round(v.f);
            changed = ImGui::IsItemDeactivatedAfterEdit();  // write when the slider is released
            if (ImGui::IsItemActive() && s.apply && !s.restart && GetTickCount64() - g_lastPreview > 100) {
                Commit(i);  // live preview while dragging, at most ~10 writes per second
                g_lastPreview = GetTickCount64();
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(label);
            break;
        }
        case settings::Kind::Key: {
            std::string text = g_binding == static_cast<int>(i) ? "press a key... (Esc cancels)" : settings::Format(s, v);
            if (ImGui::Button(text.c_str(), ImVec2(ImGui::GetContentRegionAvail().x * 0.55f, 0))) g_binding = static_cast<int>(i);
            ImGui::SameLine();
            ImGui::TextUnformatted(label);
            break;
        }
        case settings::Kind::Choice: {
            ImVec4 col;
            bool colors = !s.choices.empty() && ColorOf(s.choices[0], col);  // a colour list: show swatches
            float width = ImGui::GetContentRegionAvail().x * 0.55f;
            if (colors && ColorOf(v.text.c_str(), col)) {
                Swatch(col);
                width -= ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
            }
            ImGui::SetNextItemWidth(width);
            std::string cur = Narrow(v.text);
            if (ImGui::BeginCombo("##c", cur.c_str())) {
                for (size_t k = 0; k < s.choices.size(); ++k) {
                    auto* c = s.choices[k];
                    if (!settings::ChoiceOffered(s, k, v.text)) continue;  // e.g. armor looks the player doesn't have
                    ImGui::PushID(static_cast<int>(k));
                    if (colors && ColorOf(c, col)) Swatch(col);
                    bool sel = _wcsicmp(c, v.text.c_str()) == 0;
                    if (ImGui::Selectable(Narrow(c).c_str(), sel)) {
                        v.text = c;
                        changed = true;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(label);
            break;
        }
        case settings::Kind::Action:
            if (ImGui::Button(label, ImVec2(ImGui::GetContentRegionAvail().x * 0.55f, 0)) && s.apply) s.apply();
            break;
    }
    if (s.restart) {
        ImGui::SameLine();
        ImGui::TextDisabled("(restart)");
    }
    if (s.help && ImGui::IsItemHovered()) HelpTooltip(s.help);
    if (s.status) {
        const char* st = s.status();
        if (st && *st) {
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0.0f);  // wraps at the panel edge (later lines line up under the first)
            ImGui::TextDisabled("%s", st);
            ImGui::PopTextWrapPos();
        }
    }
    if (changed) Commit(i);
    ImGui::PopID();
}

void DrawMenu() {
    auto& io = ImGui::GetIO();
    // Dev menu: wide enough for long labels next to the controls (capped to the screen).
    ImGui::SetNextWindowSize(ImVec2((std::min)(io.DisplaySize.y * 1.15f, io.DisplaySize.x * 0.9f), io.DisplaySize.y * 0.7f),
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (!ImGui::Begin("DS2Fix settings", &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    if (g_restartPending)
        ImGui::TextColored(ImVec4(1.f, 0.8f, 0.3f, 1.f), "Some changes apply after restarting the game.");
    auto& all = settings::All();
    if (ImGui::BeginTabBar("groups")) {
        // Only what the Mod Settings page doesn't have (Setting::page false: the menu key, the per-slot appearance
        // lists); every other setting is on the page. Tabs with nothing left are not shown.
        for (auto* group : settings::Groups()) {
            bool any = false;
            for (auto& s : all) any |= !s.page && settings::TabOf(s.group) == group;
            if (!any || !ImGui::BeginTabItem(group)) continue;
            ImGui::BeginChild("scroll", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.4f));
            const char* lastPart = nullptr;
            const char* lastGroup = nullptr;
            const char* lastHint = nullptr;  // hint shown above the current run of disabled rows
            for (size_t i = 0; i < all.size(); ++i) {
                if (settings::TabOf(all[i].group) != group || all[i].page) continue;
                auto section = settings::SectionOf(all[i].group);
                if (!lastGroup || std::strcmp(lastGroup, all[i].group) != 0) {  // section heading
                    if (lastGroup) ImGui::Spacing();
                    if (!section.empty()) ImGui::SeparatorText(std::string(section).c_str());
                    lastGroup = all[i].group;
                    lastPart = nullptr;
                }
                if (!settings::Visible(all[i])) continue;  // HUD layout part rows outside Custom
                bool disabled = all[i].enabled && !all[i].enabled();
                if (disabled && all[i].disabledHint && all[i].disabledHint != lastHint)
                    ImGui::TextDisabled("%s", all[i].disabledHint);
                lastHint = disabled ? all[i].disabledHint : nullptr;
                if (disabled) ImGui::BeginDisabled();
                // X / Y / size per HUD part, under the part's name (the preset row above them has none)
                bool layout = section == "HUD layout" && hudpresets::IsMember(all[i].section, all[i].key);
                if (layout && (!lastPart || std::strcmp(lastPart, all[i].label) != 0)) {
                    ImGui::TextDisabled("%s", all[i].label);
                    lastPart = all[i].label;
                }
                DrawSetting(i);
                if (disabled) ImGui::EndDisabled();
            }
            ImGui::EndChild();
            if (ImGui::Button("Reset this tab to defaults"))
                for (size_t i = 0; i < all.size(); ++i)
                    if (settings::TabOf(all[i].group) == group && !all[i].page) ResetToDefault(i);
            ImGui::SameLine();
            ImGui::TextDisabled("Saved to DS2Fix.ini automatically. Everything else: Mod Settings (pause menu).");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Dev")) {  // dev toolkit (development / testing only)
            devmenu::Draw();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    if (!open) g_open = false;
}

void SetWindowsCursor(bool menuOpen) { SetCursor(menuOpen ? nullptr : LoadCursorW(nullptr, IDC_ARROW)); }

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // Broadcast to top-level windows when a device (e.g. a controller) is added or removed.
    if (msg == WM_DEVICECHANGE) input::DevicesChanged();
    if (g_cursorMsg && msg == g_cursorMsg) {
        SetWindowsCursor(wp != 0 && g_open);
        return 0;
    }
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        SetWindowsCursor(g_initialized && g_open);
        return TRUE;  // as the game does (it sets no shape)
    }
    if (g_initialized && (g_open || cameditor::Active() || photomode::Active())) {
        // Mouse comes from raw input (see FeedMouse); only keyboard/char/focus messages go to ImGui (the camera
        // editor's panel reads its keys itself; the pointer stays as in gameplay).
        bool mouseMsg = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
        if (!mouseMsg && g_open) ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        // Swallow input so the game doesn't also react to clicks and keys meant for the menu.
        // WM_INPUT is not swallowed: the game must still call GetRawInputData, where input.cpp takes the mouse
        // for the menu and blanks the event.
        if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST)) return 0;
        if (msg == WM_SETCURSOR && g_open) return TRUE;  // resize borders etc.: no shape change while open
    }
    return CallWindowProcW(g_origWndProc, hwnd, msg, wp, lp);
}

float g_mouseX = 0, g_mouseY = 0;
bool g_mouseBtn[3] = {};
bool g_centerMouse = true;  // put the cursor in the middle once the display size is known

// The game reads the mouse through Raw Input without legacy messages, so build our cursor from its deltas.
void FeedMouse() {
    auto& io = ImGui::GetIO();
    auto m = input::TakeMouse();
    if (g_centerMouse && io.DisplaySize.x > 0) {
        g_mouseX = io.DisplaySize.x * 0.5f;
        g_mouseY = io.DisplaySize.y * 0.5f;
        g_centerMouse = false;
    }
    if (io.DisplaySize.x <= 0) return;
    float speed = std::max(1.0f, io.DisplaySize.y / 1080.0f);
    g_mouseX = std::clamp(g_mouseX + m.dx * speed, 0.0f, io.DisplaySize.x - 1);
    g_mouseY = std::clamp(g_mouseY + m.dy * speed, 0.0f, io.DisplaySize.y - 1);
    io.AddMousePosEvent(g_mouseX, g_mouseY);
    for (int i = 0; i < 3; ++i)
        if (m.buttons[i] != g_mouseBtn[i]) {
            io.AddMouseButtonEvent(i, m.buttons[i]);
            g_mouseBtn[i] = m.buttons[i];
        }
    if (m.wheel) io.AddMouseWheelEvent(0, m.wheel / 120.0f);
}

bool PadBDown() {
    XINPUT_STATE st{};
    return input::ReadPad(0, &st) == ERROR_SUCCESS && (st.Gamepad.wButtons & XINPUT_GAMEPAD_B);
}

// Raw keyboard filter (game window thread): hides Esc releases while the menu is open (their press was hidden too)
// and the release of the Esc press that closed it.
void EscReleaseFilter(RAWKEYBOARD& k) {
    if (k.VKey == VK_ESCAPE && (k.Flags & RI_KEY_BREAK) && (g_eatEscRelease.exchange(false) || g_open)) {
        k.VKey = 0xFF;
        k.MakeCode = 0;
    }
}

void SetOpen(bool open) {
    g_open = open;
    input::SetBlocked(open || g_holdBlock);
    if (open) {
        LoadValues();
        input::TakeMouse();  // discard movement from before the menu opened
        g_centerMouse = true;
    }
    g_binding = -1;
    // The window thread sets the Windows cursor now (this is the render thread), not only at the next mouse move.
    if (g_window && g_cursorMsg) PostMessageW(g_window, g_cursorMsg, open ? 1 : 0, 0);
    logger::Write(open ? "Menu: opened" : "Menu: closed");
}

void OnDeviceCreated(IDirect3DDevice9* device, HWND__* window) {
    if (g_initialized || !window) return;
    g_window = window;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // don't write imgui.ini into the game folder
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;  // the Windows cursor is ours to set (see the top)
    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(g_window);
    ImGui_ImplDX9_Init(device);
    g_cursorMsg = RegisterWindowMessageW(L"DS2Fix.MenuCursor");
    g_origWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WndProc)));
    g_initialized = true;
    logger::Info("Menu: ready, key {}", Narrow(config::KeyName(g_menuKey)));
}

void OnBeforeReset() {
    if (g_initialized) ImGui_ImplDX9_InvalidateDeviceObjects();
}

void OnAfterReset(IDirect3DDevice9*) {
    if (g_initialized) ImGui_ImplDX9_CreateDeviceObjects();
}

float g_appliedScale = 0;
void (*g_afterDraw)(IDirect3DDevice9*) = nullptr;

void PresentImpl(IDirect3DDevice9* device);

// A short message over the game (menu open or not), see Notify.
std::mutex g_toastMutex;
std::string g_toastText;
ULONGLONG g_toastUntil = 0;

bool ToastActive() {
    std::lock_guard lock(g_toastMutex);
    return g_toastUntil && GetTickCount64() < g_toastUntil;
}

void DrawToast() {
    std::string text;
    {
        std::lock_guard lock(g_toastMutex);
        text = g_toastText;
    }
    auto& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.04f), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::Begin("##ds2fix_toast", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted(text.c_str());
    ImGui::End();
}

void OnPresent(IDirect3DDevice9* device) {
    PresentImpl(device);
    if (g_afterDraw) g_afterDraw(device);
}

void PresentImpl(IDirect3DDevice9* device) {
    if (!g_initialized) return;
    bool down = g_menuKey && input::KeyDown(g_menuKey);
    bool editorBusy = cameditor::Busy() || photomode::Busy();  // camera editor / photo mode: no menu meanwhile
    // A press while Alt / a Windows key is held or on the way back to the game (input::HotkeysAllowed) never counts.
    if (down && !g_keyWasDown && g_binding < 0 && !editorBusy && input::HotkeysAllowed()) SetOpen(!g_open);
    g_keyWasDown = down;
    if (g_openRequest.exchange(false) && !g_open && !editorBusy) SetOpen(true);

    // Esc (unless it cancels a key capture) and pad B close the menu, like Back in the game's own menus.
    bool esc = input::KeyDown(VK_ESCAPE);
    bool padB = (g_open || g_holdBlock) && PadBDown();  // XInput is slow on empty slots: only poll when needed
    if (g_open && g_binding < 0 && ((esc && !g_escWasDown) || (padB && !g_padBWasDown))) {
        g_holdBlock = true;
        if (esc) g_eatEscRelease = true;
        g_closedAt = GetTickCount64();
        SetOpen(false);
    }
    g_escWasDown = esc;
    g_padBWasDown = padB;
    if (g_holdBlock && !g_open && !esc && !padB && (!g_eatEscRelease || GetTickCount64() - g_closedAt > 1000)) {
        g_holdBlock = false;
        g_eatEscRelease = false;  // the release never came (focus lost): don't eat a later one
        input::SetBlocked(false);
    }
    const bool editor = cameditor::Update();  // after the block release above: the editor re-blocks in the same frame
    const bool photo = photomode::Update(device);  // a screenshot is taken here, before the overlay draws
    const bool toast = ToastActive();
    if (!g_open && !editor && !photo && !toast) return;
    const bool wasOpen = g_open;

    if (g_open) PollKeyBinding();
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    auto& io = ImGui::GetIO();
    // The backend takes the window's client size; the menu draws into the back buffer, which is smaller or larger
    // when the game runs at another resolution than the monitor's (borderless shows it scaled).
    unsigned bbW = 0, bbH = 0;
    if (d3d9hook::BackBufferSize(bbW, bbH)) io.DisplaySize = ImVec2(static_cast<float>(bbW), static_cast<float>(bbH));
    float scale = std::max(1.0f, io.DisplaySize.y / 1080.0f) * 1.25f;  // readable on 1440p/4K
    if (scale != g_appliedScale) {
        io.FontGlobalScale = scale;
        ImGui::GetStyle() = ImGuiStyle();
        ImGui::StyleColorsDark();
        ImGui::GetStyle().ScaleAllSizes(scale);
        g_appliedScale = scale;
    }
    io.MouseDrawCursor = g_open;
    if (g_open) FeedMouse();  // the camera editor takes the mouse itself (wheel, right drag)
    ImGui::NewFrame();
    if (g_open) DrawMenu();
    if (editor) cameditor::Draw();
    if (photo) photomode::Draw();
    if (toast) DrawToast();
    ImGui::EndFrame();
    if (SUCCEEDED(device->BeginScene())) {
        ImGui::Render();
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        device->EndScene();
    }
    if (wasOpen && !g_open && !editor && !photo) SetOpen(false);  // closed with the window's X button
}
}  // namespace

void Notify(const std::string& text, double seconds) {
    std::lock_guard lock(g_toastMutex);
    g_toastText = text;
    g_toastUntil = GetTickCount64() + static_cast<ULONGLONG>(seconds * 1000);
}

void InstallEarly() {
    Reload();
    input::AddKeyFilter(&EscReleaseFilter);
    cameditor::InstallEarly();
    photomode::InstallEarly();
    d3d9hook::Callbacks cb;
    cb.onDeviceCreated = &OnDeviceCreated;
    cb.onBeforeReset = &OnBeforeReset;
    cb.onAfterReset = &OnAfterReset;
    cb.onPresent = &OnPresent;
    d3d9hook::SetCallbacks(cb);
}

void Reload() { g_menuKey = config::GetKey(L"Menu", L"Key", VK_F2); }

bool IsOpen() { return g_open; }

void Open() { g_openRequest = true; }

void Close() {
    if (g_open) SetOpen(false);
}

void SetAfterDrawListener(void (*fn)(IDirect3DDevice9* device)) { g_afterDraw = fn; }
}  // namespace menu
