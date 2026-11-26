// HUD: hide all of it (always or with a toggle key) or hide individual elements.
//
// Whole HUD: the UIManager (static singleton, pointer resolved from its getter at 0x140124C24) has a hideUI
// byte at +0x08 and a refcount at +0x1D8; the game sets the flag for cutscenes (script setHideUI). Every UI
// control without IgnoreHideUI then stops drawing, and Flash clips get _visible = false. Menus, the quest
// popup and the death menu ignore it. We write the flag each frame as (game wants it hidden || we do), right
// before Hud::Update reads it, and give it back when we stop hiding.
//
// Elements: the Hud object stores each widget's ID (minimap +0x210, prompts +0x20C, ...). Widgets are found
// with UIElement::FindByID (vtable 0x238) and hidden with SetVisible(false) (vtable 0x68), the same path as
// the script setControlVisible. Done after Hud::Update each frame so the game can't re-show them in between.

#include "fixes/hud.h"

#include <windows.h>
#include <atomic>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::hud {
namespace {
constexpr const wchar_t* kSection = L"HUD";

struct Element {
    const wchar_t* key;  // ini key
    const char* name;
    int idOffset;        // offset of the widget ID in the Hud object
    bool hide = false;
};
Element g_elements[] = {
    {L"HideMinimap", "minimap", 0x210},
    {L"HideButtonPrompts", "button prompts", 0x20C},
    {L"HideBossHealth", "boss health", 0x1EC},
    {L"HideComboCounter", "combo counter", 0x1DC},
    {L"HideSouls", "souls counter", 0x1D0},
    {L"HideReticle", "target reticle", 0x21C},
};

SafetyHookInline g_hook;
void** g_uiManagerPtr = nullptr;  // global holding UIManager*
bool g_hideAll = false;           // current state (ini HideAll, flipped by the toggle key)
bool g_weHid = false;             // we forced the flag on last frame
int g_toggleKey = 'H';
bool g_keyWasDown = false;
bool g_anyElement = false;

using FindById_t = void*(__fastcall*)(void*, int);
using IsVisible_t = bool(__fastcall*)(void*);
using SetVisible_t = void(__fastcall*)(void*, bool);

void** Vtbl(void* obj) { return *reinterpret_cast<void***>(obj); }

bool GameHasFocus() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void PollToggle() {
    if (!g_toggleKey) return;
    bool down = (GetAsyncKeyState(g_toggleKey) & 0x8000) && GameHasFocus();
    if (down && !g_keyWasDown) {
        g_hideAll = !g_hideAll;
        logger::Write(g_hideAll ? "HUD: hidden (toggle key)" : "HUD: shown (toggle key)");
    }
    g_keyWasDown = down;
}

void ApplyHideAll() {
    if (!g_uiManagerPtr) return;
    auto ui = reinterpret_cast<uint8_t*>(*g_uiManagerPtr);
    if (!ui) return;
    bool gameWants = *reinterpret_cast<int32_t*>(ui + 0x1D8) > 0;  // refcount from script setHideUI
    if (g_hideAll) {
        ui[0x08] = 1;
        g_weHid = true;
    } else if (g_weHid) {
        ui[0x08] = gameWants ? 1 : 0;  // hand the flag back to the game
        g_weHid = false;
    }
}

void ApplyElements(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    for (auto& e : g_elements) {
        if (!e.hide) continue;
        int id = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + e.idOffset);
        void* w = findById(hud, id);
        if (!w) continue;
        if (reinterpret_cast<IsVisible_t>(Vtbl(w)[0x70 / 8])(w))
            reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, false);
    }
}

void __fastcall HudUpdateDetour(void* hud, float dt) {
    PollToggle();
    ApplyHideAll();
    g_hook.call<void>(hud, dt);
    if (g_anyElement) ApplyElements(hud);
}

void** RipGlobal(uintptr_t insn) {  // mov rax, [rip+disp32]
    int32_t disp = *reinterpret_cast<const int32_t*>(insn + 3);
    return reinterpret_cast<void**>(insn + 7 + disp);
}
}  // namespace

void Install() {
    g_hideAll = config::GetBool(kSection, L"HideAll", false);
    g_toggleKey = config::GetKey(kSection, L"ToggleKey", 'H');
    std::string hidden;
    for (auto& e : g_elements) {
        e.hide = config::GetBool(kSection, e.key, false);
        if (e.hide) {
            g_anyElement = true;
            hidden += hidden.empty() ? e.name : std::string(", ") + e.name;
        }
    }

    uintptr_t at = memory::Resolve(patches::kHudUpdate);
    uintptr_t ref = memory::Resolve(patches::kUiManagerRef);
    if (!at || !ref) {
        logger::Write("HUD: NOT applied");
        return;
    }
    g_uiManagerPtr = RipGlobal(ref);
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&HudUpdateDetour));
    if (!g_hook) {
        logger::Info("HUD: failed to hook {:#x}", at);
        return;
    }
    logger::Info("HUD: hooked at {:#x}, {}, toggle key {:#x}, hidden elements: {}", at,
                 std::string(g_hideAll ? "whole HUD hidden" : "HUD shown"), g_toggleKey,
                 hidden.empty() ? std::string("none") : hidden);
}
}  // namespace fixes::hud
