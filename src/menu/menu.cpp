// In-game settings menu: a Dear ImGui overlay drawn at IDirect3DDevice9::Present, generated from the settings
// registry (settings.cpp). Opened with [Menu] Key (default F2). While open it draws its own cursor and the game's
// input is blocked (input.cpp). Changes are written to DS2Fix.ini immediately and applied live where possible.

#include "menu/menu.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <imgui.h>
#include <backends/imgui_impl_dx9.h>
#include <backends/imgui_impl_win32.h>

#include "config.h"
#include "d3d9hook.h"
#include "input.h"
#include "log.h"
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

// Cached values for the open menu, one per setting.
struct Value {
    float f = 0;
    std::wstring text;
};
std::vector<Value> g_values;
int g_binding = -1;            // index of the Key setting waiting for a key press
bool g_restartPending = false;
ULONGLONG g_lastPreview = 0;

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

void LoadValues() {
    auto& all = settings::All();
    g_values.assign(all.size(), {});
    for (size_t i = 0; i < all.size(); ++i) {
        auto& s = all[i];
        auto& v = g_values[i];
        switch (s.kind) {
            case settings::Kind::Bool: v.f = config::GetBool(s.section, s.key, s.def != 0) ? 1.f : 0.f; break;
            case settings::Kind::Float: v.f = config::GetFloat(s.section, s.key, s.def); break;
            case settings::Kind::Int: v.f = static_cast<float>(config::GetInt(s.section, s.key, static_cast<int>(s.def))); break;
            case settings::Kind::Key: {
                auto parsed = config::ParseKey(s.defText);
                v.text = config::KeyName(config::GetKey(s.section, s.key, parsed ? *parsed : 0));
                break;
            }
            case settings::Kind::Choice: {
                v.text = config::GetString(s.section, s.key);
                bool valid = false;
                for (auto* c : s.choices) valid |= _wcsicmp(c, v.text.c_str()) == 0;
                if (!valid) v.text = s.defText;
                break;
            }
            case settings::Kind::Action: break;
        }
    }
}

void Commit(size_t i) {
    auto& s = settings::All()[i];
    auto& v = g_values[i];
    switch (s.kind) {
        case settings::Kind::Bool: config::SetBool(s.section, s.key, v.f != 0); break;
        case settings::Kind::Float: config::SetFloat(s.section, s.key, v.f); break;
        case settings::Kind::Int: config::SetInt(s.section, s.key, static_cast<int>(v.f)); break;
        case settings::Kind::Key:
        case settings::Kind::Choice: config::SetString(s.section, s.key, v.text); break;
        case settings::Kind::Action: return;  // buttons have no value
    }
    if (s.restart) g_restartPending = true;
    if (s.apply) s.apply();
}

void ResetToDefault(size_t i) {
    auto& s = settings::All()[i];
    auto& v = g_values[i];
    if (s.kind == settings::Kind::Action) return;
    if (s.kind == settings::Kind::Key || s.kind == settings::Kind::Choice)
        v.text = s.defText;
    else
        v.f = s.def;
    Commit(i);
}

void PollKeyBinding() {
    if (g_binding < 0) return;
    if (input::KeyDown(VK_ESCAPE)) {  // cancel (keys typed in another app don't count)
        g_binding = -1;
        return;
    }
    for (int vk = 3; vk < 255; ++vk) {  // skip left/right mouse buttons (used to click the button itself)
        if (vk == VK_ESCAPE || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        if (input::KeyDown(vk)) {
            g_values[g_binding].text = config::KeyName(vk);
            Commit(g_binding);
            g_binding = -1;
            return;
        }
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
            std::string text = g_binding == static_cast<int>(i) ? "press a key... (Esc cancels)" : Narrow(v.text);
            if (ImGui::Button(text.c_str(), ImVec2(ImGui::GetContentRegionAvail().x * 0.55f, 0))) g_binding = static_cast<int>(i);
            ImGui::SameLine();
            ImGui::TextUnformatted(label);
            break;
        }
        case settings::Kind::Choice: {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
            std::string cur = Narrow(v.text);
            if (ImGui::BeginCombo("##c", cur.c_str())) {
                for (auto* c : s.choices) {
                    bool sel = _wcsicmp(c, v.text.c_str()) == 0;
                    if (ImGui::Selectable(Narrow(c).c_str(), sel)) {
                        v.text = c;
                        changed = true;
                    }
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
    if (s.help && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.help);
    if (changed) Commit(i);
    ImGui::PopID();
}

void DrawMenu() {
    auto& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.y * 0.75f, io.DisplaySize.y * 0.7f), ImGuiCond_FirstUseEver);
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
        for (auto* group : settings::Groups()) {
            if (!ImGui::BeginTabItem(group)) continue;
            ImGui::BeginChild("scroll", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.4f));
            const char* lastPart = nullptr;
            const char* lastGroup = nullptr;
            for (size_t i = 0; i < all.size(); ++i) {
                if (settings::TabOf(all[i].group) != group) continue;
                auto section = settings::SectionOf(all[i].group);
                if (!lastGroup || std::strcmp(lastGroup, all[i].group) != 0) {  // section heading
                    if (lastGroup) ImGui::Spacing();
                    if (!section.empty()) ImGui::SeparatorText(std::string(section).c_str());
                    lastGroup = all[i].group;
                    lastPart = nullptr;
                }
                bool layout = section == "HUD layout";  // X / Y / size per HUD part, under the part's name
                if (layout && (!lastPart || std::strcmp(lastPart, all[i].label) != 0)) {
                    ImGui::TextDisabled("%s", all[i].label);
                    lastPart = all[i].label;
                }
                DrawSetting(i);
            }
            ImGui::EndChild();
            if (ImGui::Button("Reset this tab to defaults"))
                for (size_t i = 0; i < all.size(); ++i)
                    if (settings::TabOf(all[i].group) == group) ResetToDefault(i);
            ImGui::SameLine();
            ImGui::TextDisabled("Saved to DS2Fix.ini automatically.");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    if (!open) g_open = false;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_initialized && g_open) {
        // Mouse comes from raw input (see FeedMouse); only keyboard/char/focus messages go to ImGui.
        bool mouseMsg = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
        if (!mouseMsg) ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        // Swallow input so the game doesn't also react to clicks and keys meant for the menu.
        // WM_INPUT is not swallowed: the game must still call GetRawInputData, where input.cpp takes the mouse
        // for the menu and blanks the event.
        if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST)) return 0;
        if (msg == WM_SETCURSOR) return TRUE;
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

void SetOpen(bool open) {
    g_open = open;
    input::SetBlocked(open);
    if (open) {
        LoadValues();
        input::TakeMouse();  // discard movement from before the menu opened
        g_centerMouse = true;
    }
    g_binding = -1;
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
    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(g_window);
    ImGui_ImplDX9_Init(device);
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

void OnPresent(IDirect3DDevice9* device) {
    if (!g_initialized) return;
    bool down = g_menuKey && input::KeyDown(g_menuKey);
    if (down && !g_keyWasDown && g_binding < 0) SetOpen(!g_open);
    g_keyWasDown = down;
    if (!g_open) return;

    PollKeyBinding();
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    auto& io = ImGui::GetIO();
    float scale = std::max(1.0f, io.DisplaySize.y / 1080.0f) * 1.25f;  // readable on 1440p/4K
    if (scale != g_appliedScale) {
        io.FontGlobalScale = scale;
        ImGui::GetStyle() = ImGuiStyle();
        ImGui::StyleColorsDark();
        ImGui::GetStyle().ScaleAllSizes(scale);
        g_appliedScale = scale;
    }
    io.MouseDrawCursor = true;
    FeedMouse();
    ImGui::NewFrame();
    DrawMenu();
    ImGui::EndFrame();
    if (SUCCEEDED(device->BeginScene())) {
        ImGui::Render();
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        device->EndScene();
    }
    if (!g_open) SetOpen(false);  // closed with the window's X button
}
}  // namespace

void InstallEarly() {
    Reload();
    d3d9hook::Callbacks cb;
    cb.onDeviceCreated = &OnDeviceCreated;
    cb.onBeforeReset = &OnBeforeReset;
    cb.onAfterReset = &OnAfterReset;
    cb.onPresent = &OnPresent;
    d3d9hook::SetCallbacks(cb);
}

void Reload() { g_menuKey = config::GetKey(L"Menu", L"Key", VK_F2); }

bool IsOpen() { return g_open; }
}  // namespace menu
