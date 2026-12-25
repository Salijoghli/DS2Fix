// In-game developer menu: a Dear ImGui overlay drawn at IDirect3DDevice9::Present with the Dev tab (devmenu.cpp: test
// tools, diagnostics). Settings are not in it: they are all on the native Mod Settings page and in DS2Fix.ini (user
// review 2026-12-03: its Appearance lists and its menu key row went too). Opened with [Menu] Key (default F2, set in
// DS2Fix.ini), or by the pause menu's "Mod Settings" entry when that menu has no Options row to open the native page
// with (menu/native.cpp, test modes). Closed with the key again, Esc, B on a
// controller or the window's X. While open it draws its own cursor and the game's input is blocked (input.cpp).
// The Windows cursor: the game's window class has no cursor and the game answers WM_SETCURSOR without setting one, so
// the shape it set at startup (the arrow) stays until someone sets another on its window thread. ImGui's Win32 backend
// hides the Windows cursor with SetCursor(NULL) while it draws its own (in NewFrame and on WM_SETCURSOR) and never
// sets it back, so after the menu had been open once the game's menus had no cursor shape: the pointer was invisible
// although the game showed it. The backend is told to leave the cursor alone (NoMouseCursorChange) and the menu does
// it: no shape while open, the arrow again when it closes and on every WM_SETCURSOR while it is closed (what the
// game's startup arrow is meant to give; whether it shows stays the game's ShowCursor count).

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

#include "buildcheck.h"
#include "config.h"
#include "d3d9hook.h"
#include "diag/diag.h"
#include "fixes/captions.h"
#include "fixes/renderer.h"
#include "input.h"
#include "testinput.h"
#include "log.h"
#include "menu/bosslist.h"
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
// as Back on whatever is under the menu, e.g. close the pause menu the player wanted to return to.
bool g_holdBlock = false;
std::atomic<bool> g_eatEscRelease{false};
ULONGLONG g_closedAt = 0;
UINT g_cursorMsg = 0;  // registered message: the window thread sets the Windows cursor (wParam 1 = menu open: none)
bool (*g_textListener)(unsigned, uintptr_t, intptr_t) = nullptr;  // SetTextListener

// AskLine: the prompt's state (window thread types, Present thread draws and closes, any thread opens).
std::mutex g_askMx;
std::atomic<bool> g_asking{false};
std::string g_askTitle, g_askHint;
std::wstring g_askText;
void (*g_askDone)(bool, const std::string&) = nullptr;
bool g_askHeld[256] = {};        // keys down when it opened: ignored until their release (window thread after open)
bool g_askEatChar = false;       // the WM_CHAR of an ignored key press
std::atomic<int> g_askResult{0};  // 1 accept, 2 cancel (window thread / pad) -> closed at the next Present
bool g_askPadArmed = false;      // pad A and B were seen up since it opened (Present thread)
bool g_askHold = false;          // closed: input stays blocked until Enter / Esc / pad A / B are up (Present thread)
constexpr size_t kAskMaxChars = 160;

using settings::Narrow;

void DrawMenu() {
    auto& io = ImGui::GetIO();
    // Dev menu: wide enough for long labels next to the controls (capped to the screen).
    ImGui::SetNextWindowSize(ImVec2((std::min)(io.DisplaySize.y * 1.15f, io.DisplaySize.x * 0.9f), io.DisplaySize.y * 0.7f),
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    bool open = true;
    // The title shows the DS2Fix version; the ID after ### stays the same, so ImGui keeps the window's place and size.
    static const std::string title = "DS2Fix " + diag::DisplayVersion() + "###DS2Fix settings";
    static bool logged = false;
    if (!logged) {
        logged = true;
        logger::Info("Menu: window title '{}'", title.substr(0, title.find("###")));
    }
    if (!ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    // Only the developer tools: every setting is on the Mod Settings page (pause / title menu) and in DS2Fix.ini;
    // the per-slot appearance lists and the menu key are only in DS2Fix.ini (looks are picked in the inventory's
    // catalog, General > Appearance...).
    if (buildcheck::NoticeActive()) {  // the game version notice (buildcheck.h), above the tabs
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
        ImGui::TextWrapped("%s", buildcheck::NoticeText().c_str());
        ImGui::PopStyleColor();
        ImGui::Separator();
    }
    if (fixes::renderer::VulkanOff()) {
        ImGui::TextWrapped("%s", fixes::renderer::VulkanOffText().c_str());
        ImGui::Separator();
    }
    if (ImGui::BeginTabBar("groups")) {
        if (ImGui::BeginTabItem("Dev")) {  // dev toolkit (development / testing only)
            devmenu::Draw();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    if (!open) g_open = false;
}

// The prompt's keys (window thread).
void AskMessage(UINT msg, WPARAM wp, LPARAM lp) {
    std::lock_guard lock(g_askMx);
    if (msg == WM_KEYUP || msg == WM_SYSKEYUP) {
        if (wp < 256) g_askHeld[wp] = false;
        return;
    }
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
        g_askEatChar = wp < 256 && g_askHeld[wp];
        if (g_askEatChar) return;
        bool repeat = (lp >> 30) & 1;
        if (wp == VK_BACK && !g_askText.empty()) {
            g_askText.pop_back();
            if (!g_askText.empty() && g_askText.back() >= 0xD800 && g_askText.back() < 0xDC00) g_askText.pop_back();
        } else if (wp == VK_RETURN && !repeat) {
            g_askResult = 1;
        } else if (wp == VK_ESCAPE && !repeat) {
            g_askResult = 2;
        }
        return;
    }
    if (msg == WM_CHAR && !g_askEatChar && wp >= 0x20 && wp != 0x7F && wp <= 0xFFFF && g_askText.size() < kAskMaxChars)
        g_askText += static_cast<wchar_t>(wp);
}

void SetWindowsCursor(bool menuOpen) { SetCursor(menuOpen ? nullptr : LoadCursorW(nullptr, IDC_ARROW)); }

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // Broadcast to top-level windows when a device (e.g. a controller) is added or removed.
    if (msg == WM_DEVICECHANGE) input::DevicesChanged();
    if (msg == WM_CLOSE || (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_CLOSE) || msg == WM_DESTROY ||
        msg == WM_QUERYENDSESSION || msg == WM_ENDSESSION)
        fixes::renderer::NoteClosing();
    if (testinput::OnMessage(hwnd, msg, wp, lp)) return 0;  // the session tools' input / screenshot (test session)
    if (g_cursorMsg && msg == g_cursorMsg) {
        SetWindowsCursor(wp != 0 && g_open);
        return 0;
    }
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        SetWindowsCursor(g_initialized && g_open);
        return TRUE;  // as the game does (it sets no shape)
    }
    if (g_asking && !g_open && (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR || msg == WM_SYSKEYDOWN ||
                                msg == WM_SYSKEYUP || msg == WM_SYSCHAR)) {
        AskMessage(msg, wp, lp);
        return 0;
    }
    if (g_textListener && !g_open && (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR) &&
        g_textListener(msg, static_cast<uintptr_t>(wp), static_cast<intptr_t>(lp)))
        return 0;
    if (g_initialized && (g_open || cameditor::Active() || photomode::Active() || bosslist::Active())) {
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
        input::TakeMouse();  // discard movement from before the menu opened
        g_centerMouse = true;
    }
    // The window thread sets the Windows cursor now (this is the render thread), not only at the next mouse move.
    if (g_window && g_cursorMsg) PostMessageW(g_window, g_cursorMsg, open ? 1 : 0, 0);
    logger::Write(open ? "Menu: opened" : "Menu: closed");
}

ImFont* g_serif = nullptr;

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
    io.Fonts->AddFontDefault();
    wchar_t win[MAX_PATH] = {};
    GetWindowsDirectoryW(win, MAX_PATH);
    for (const wchar_t* f : {L"\\Fonts\\times.ttf", L"\\Fonts\\georgia.ttf"}) {
        const std::wstring path = std::wstring(win) + f;
        if (g_serif || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        g_serif = io.Fonts->AddFontFromFileTTF(Narrow(path).c_str(), kSerifPx);
    }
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
void (*g_afterDraw[4])(IDirect3DDevice9*) = {};  // AddAfterDrawListener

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

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

bool PadDownBits(WORD bits) {
    XINPUT_STATE st{};
    return input::ReadPad(0, &st) == ERROR_SUCCESS && (st.Gamepad.wButtons & bits);
}

// AskLine's per-frame work (Present thread): the pad, closing, and the input hold after it closed.
void AskTick() {
    if (g_asking) {
        bool a = PadDownBits(XINPUT_GAMEPAD_A), b = PadDownBits(XINPUT_GAMEPAD_B);
        if (!g_askPadArmed) g_askPadArmed = !a && !b;
        else if (a || b) g_askResult = a ? 1 : 2;
        int r = g_askResult.exchange(0);
        if (!r) return;
        void (*done)(bool, const std::string&) = nullptr;
        std::string text;
        {
            std::lock_guard lock(g_askMx);
            done = g_askDone;
            text = WideToUtf8(g_askText);
            g_askDone = nullptr;
            g_asking = false;
        }
        input::SetTextEntry(false);
        g_askHold = true;
        logger::Info("Menu: prompt {} ({} characters)", r == 1 ? "answered" : "cancelled", text.size());
        if (done) done(r == 1, r == 1 ? text : std::string());
        return;
    }
    if (!g_askHold) return;
    // A little after the release too: the release's raw input event may still be on its way to the game.
    static ULONGLONG upSince = 0;
    if (input::PhysicalKeyDown(VK_RETURN) || input::PhysicalKeyDown(VK_ESCAPE) ||
        PadDownBits(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B)) {
        upSince = 0;
        return;
    }
    if (!upSince) upSince = GetTickCount64();
    if (GetTickCount64() - upSince < 200) return;
    upSince = 0;
    g_askHold = false;
    input::SetBlocked(g_open || g_holdBlock);
}

void DrawAsk() {
    std::string title, hint, text;
    {
        std::lock_guard lock(g_askMx);
        title = g_askTitle, hint = g_askHint, text = WideToUtf8(g_askText);
    }
    auto& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.3f), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(io.DisplaySize.x * 0.4f, 0), ImVec2(io.DisplaySize.x * 0.9f, io.DisplaySize.y));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::Begin("##ds2fix_ask", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted(title.c_str());
    ImGui::TextDisabled("%s", hint.c_str());
    ImGui::Separator();
    bool caret = (GetTickCount64() / 500) % 2 == 0;
    ImGui::Text("> %s%s", text.c_str(), caret ? "_" : " ");
    ImGui::Separator();
    ImGui::TextDisabled("%s", input::PadUsedLast() ? "A: OK      B: cancel" : "Enter: OK      Esc: cancel");
    ImGui::End();
}

void OnPresent(IDirect3DDevice9* device) {
    PresentImpl(device);
    for (auto fn : g_afterDraw)
        if (fn) fn(device);
}

void PresentImpl(IDirect3DDevice9* device) {
    if (!g_initialized) return;
    bool down = g_menuKey && input::KeyDown(g_menuKey);
    bool editorBusy = cameditor::Busy() || photomode::Busy() || bosslist::Busy();  // camera editor / photo mode: no menu meanwhile
    // A press while Alt / a Windows key is held or on the way back to the game (input::HotkeysAllowed) never counts.
    if (down && !g_keyWasDown && !editorBusy && input::HotkeysAllowed()) SetOpen(!g_open);
    g_keyWasDown = down;
    if (g_openRequest.exchange(false) && !g_open && !editorBusy) SetOpen(true);

    // Esc and pad B close the menu, like Back in the game's own menus.
    bool esc = input::KeyDown(VK_ESCAPE);
    bool padB = (g_open || g_holdBlock) && PadBDown();  // XInput is slow on empty slots: only poll when needed
    if (g_open && ((esc && !g_escWasDown) || (padB && !g_padBWasDown))) {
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
    AskTick();
    const bool asking = g_asking && !g_open;
    const bool editor = cameditor::Update();  // after the block release above: the editor re-blocks in the same frame
    const bool photo = photomode::Update(device);  // a screenshot is taken here, before the overlay draws
    const bool bosses = bosslist::Update();
    const bool toast = ToastActive();
    const bool captions = fixes::captions::Active();  // sound captions (fixes/captions.cpp)
    if (!g_open && !editor && !photo && !bosses && !toast && !captions && !asking) return;
    const bool wasOpen = g_open;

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
    float listX = 0, listY = 0;
    const bool listPointer = bosses && !g_open && bosslist::Pointer(listX, listY);
    io.MouseDrawCursor = g_open || listPointer;
    if (listPointer) io.AddMousePosEvent(listX, listY);
    ImGui::GetStyle().MouseCursorScale = listPointer ? std::max(1.0f, io.DisplaySize.y / 720.0f) : scale;
    if (g_open) FeedMouse();  // the camera editor takes the mouse itself (wheel, right drag)
    ImGui::NewFrame();
    if (g_open) DrawMenu();
    if (editor) cameditor::Draw();
    if (photo) photomode::Draw();
    if (bosses) bosslist::Draw();
    if (toast) DrawToast();
    if (asking) DrawAsk();
    if (captions) fixes::captions::Draw();
    ImGui::EndFrame();
    if (SUCCEEDED(device->BeginScene())) {
        ImGui::Render();
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        device->EndScene();
    }
    if (wasOpen && !g_open && !editor && !photo && !bosses) SetOpen(false);  // closed with the window's X button
}
}  // namespace

ImFont* SerifFont() { return g_serif; }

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
    bosslist::InstallEarly();
    d3d9hook::Callbacks cb;
    cb.onDeviceCreated = &OnDeviceCreated;
    cb.onBeforeReset = &OnBeforeReset;
    cb.onAfterReset = &OnAfterReset;
    cb.onPresent = &OnPresent;
    d3d9hook::SetCallbacks(cb);
}

void SetTextListener(bool (*fn)(unsigned, uintptr_t, intptr_t)) { g_textListener = fn; }

bool AskLine(const std::string& title, const std::string& hint, void (*done)(bool ok, const std::string& text)) {
    {
        std::lock_guard lock(g_askMx);
        if (g_asking) return false;
        g_askTitle = title;
        g_askHint = hint;
        g_askText.clear();
        g_askDone = done;
        for (int vk = 1; vk < 256; ++vk) g_askHeld[vk] = input::PhysicalKeyDown(vk);
        g_askEatChar = false;
        g_askResult = 0;
        g_askPadArmed = false;
        g_asking = true;
    }
    input::SetTextEntry(true);
    input::SetBlocked(true);
    logger::Info("Menu: prompt opened ({})", title);
    return true;
}

bool AskingLine() { return g_asking; }

void Reload() { g_menuKey = config::GetKey(L"Menu", L"Key", VK_F2); }

bool IsOpen() { return g_open; }

void Open() { g_openRequest = true; }

void Close() {
    if (g_open) SetOpen(false);
}

void AddAfterDrawListener(void (*fn)(IDirect3DDevice9* device)) {
    for (auto& slot : g_afterDraw)
        if (!slot || slot == fn) {
            slot = fn;
            return;
        }
}
}  // namespace menu
