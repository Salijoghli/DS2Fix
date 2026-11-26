#include "settings.h"

#include <cstring>

#include "fixes/fov.h"
#include "fixes/gearscroll.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/worldmap.h"
#include "menu/menu.h"

namespace settings {
namespace {
using K = Kind;

std::vector<Setting> Build() {
    std::vector<Setting> s;
    auto add = [&](Setting x) { s.push_back(std::move(x)); };

    // ---- World map
    add({"World Map", L"WorldMap", L"Enabled", "Enable map zoom", "Adds zoom to the full-screen world map.", K::Bool, 1, 0, 0,
         nullptr, nullptr, {}, true});
    add({"World Map", L"WorldMap", L"Scale", "Zoom", "How much of the world the map shows. 1.0 = game default, higher = zoomed out.",
         K::Float, 1, 0.25f, 6, "%.2f", nullptr, {}, false, fixes::worldmap::Reload});
    add({"World Map", L"WorldMap", L"DefaultScale", "Reset zoom to", "The zoom the reset key returns to.", K::Float, 1, 0.25f, 6,
         "%.2f", nullptr, {}, false, fixes::worldmap::Reload});
    add({"World Map", L"WorldMap", L"RememberScale", "Remember zoom", "Save the zoom you set on the map for next time.", K::Bool, 1,
         0, 0, nullptr, nullptr, {}, false, fixes::worldmap::Reload});
    add({"World Map", L"WorldMap", L"ZoomOutKey", "Zoom out key", "Hold on the map to zoom out.", K::Key, 0, 0, 0, nullptr,
         L"PageDown", {}, false, fixes::worldmap::Reload});
    add({"World Map", L"WorldMap", L"ZoomInKey", "Zoom in key", "Hold on the map to zoom in.", K::Key, 0, 0, 0, nullptr, L"PageUp",
         {}, false, fixes::worldmap::Reload});
    add({"World Map", L"WorldMap", L"ResetKey", "Reset zoom key", "Press on the map to reset the zoom.", K::Key, 0, 0, 0, nullptr,
         L"Home", {}, false, fixes::worldmap::Reload});

    // ---- FOV
    add({"Field of View", L"FOV", L"Scale", "Field of view", "1.0 = game default. 1.2 = 20% wider view.", K::Float, 1, 0.5f, 2.5f,
         "%.2f", nullptr, {}, false, fixes::fov::Reload});
    add({"Field of View", L"FOV", L"SkipCutscenes", "Keep cutscene framing", "Leave cutscene cameras at their original FOV.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::fov::Reload});

    // ---- Controls
    add({"Controls", L"Gear", L"ScrollWheel", "Mouse wheel switches gear",
         "Scroll during gameplay to step through your gear (the item middle click uses), in a loop.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::gearscroll::Reload});
    {
        const std::vector<const wchar_t*> pad = {L"None", L"DPadUp", L"DPadDown", L"DPadLeft", L"DPadRight", L"LB", L"RB", L"LeftStick", L"RightStick", L"Back", L"A", L"B", L"X", L"Y"};
        add({"Controls", L"Gear", L"ControllerNext", "Controller: next gear",
             "Button that picks the next gear during gameplay (it does nothing else then; menus are unaffected).",
             K::Choice, 0, 0, 0, nullptr, L"DPadRight", pad, false, fixes::gearscroll::Reload});
        add({"Controls", L"Gear", L"ControllerPrev", "Controller: previous gear",
             "Button that picks the previous gear during gameplay.", K::Choice, 0, 0, 0, nullptr, L"DPadLeft", pad,
             false, fixes::gearscroll::Reload});
    }

    // ---- HUD
    add({"HUD", L"HUD", L"HideAll", "Hide the whole HUD", "Menus and important pop-ups stay visible.", K::Bool, 0, 0, 0, nullptr,
         nullptr, {}, false, fixes::hud::Reload});
    add({"HUD", L"HUD", L"ToggleKey", "Show/hide HUD key", "Shows or hides the whole HUD while playing.", K::Key, 0, 0, 0, nullptr,
         L"H", {}, false, fixes::hud::Reload});
    for (auto [key, label] : {std::pair{L"HideMinimap", "Hide minimap"}, {L"HideButtonPrompts", "Hide button prompts"},
                              {L"HideBossHealth", "Hide boss health"}, {L"HideComboCounter", "Hide combo counter"},
                              {L"HideSouls", "Hide souls counter"}, {L"HideReticle", "Hide target reticle"}})
        add({"HUD", L"HUD", key, label, nullptr, K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::hud::Reload});

    // ---- HUD layout (X/Y/Scale per part)
    struct Part {
        const wchar_t* x; const wchar_t* y; const wchar_t* sc; const char* name;
    };
    for (auto p : {Part{L"HealthX", L"HealthY", L"HealthScale", "Health bars"},
                   Part{L"PotionsX", L"PotionsY", L"PotionsScale", "Potion slots"},
                   Part{L"ActiveGearX", L"ActiveGearY", L"ActiveGearScale", "Top-right icon"},
                   Part{L"BossHealthX", L"BossHealthY", L"BossHealthScale", "Boss health"},
                   Part{L"ButtonPromptsX", L"ButtonPromptsY", L"ButtonPromptsScale", "Button prompts"},
                   Part{L"SoulsX", L"SoulsY", L"SoulsScale", "Souls counter"}}) {
        add({"HUD Layout", L"HUDLayout", p.x, p.name, "Move right (+) or left (-).", K::Float, 0, -1280, 1280, "X %.0f", nullptr, {},
             false, fixes::hud::Reload});
        add({"HUD Layout", L"HUDLayout", p.y, p.name, "Move down (+) or up (-).", K::Float, 0, -720, 720, "Y %.0f", nullptr, {}, false,
             fixes::hud::Reload});
        add({"HUD Layout", L"HUDLayout", p.sc, p.name, "Size in percent.", K::Float, 100, 10, 400, "%.0f%%", nullptr, {}, false,
             fixes::hud::Reload});
    }

    // ---- Display
    add({"Display", L"Borderless", L"Enabled", "Borderless fullscreen",
         "Borderless window instead of exclusive fullscreen: instant Alt-Tab, overlays work.", K::Bool, 1, 0, 0, nullptr, nullptr, {},
         true});
    add({"Display", L"FrameLimiter", L"MaxFps", "FPS cap (gameplay)",
         "0 = no cap. Loading screens and pauses are always held at 60 to prevent the freeze.", K::Float, 0, 0, 360, "%.0f", nullptr,
         {}, false, fixes::framelimiter::Reload});

    // ---- Startup
    add({"Startup", L"IntroVideos", L"Skip", "Skip intro logo videos", "Go straight to the title screen.", K::Bool, 1, 0, 0,
         nullptr, nullptr, {}, true});

    // ---- Stability
    add({"Stability", L"CrashLog", L"Enabled", "Crash log", "Writes the crash location and a dump if the game crashes.", K::Bool,
         1, 0, 0, nullptr, nullptr, {}, true});

    // ---- Menu
    add({"Menu", L"Menu", L"Key", "Open menu key", "Opens and closes this menu.", K::Key, 0, 0, 0, nullptr, L"F2", {}, false,
         menu::Reload});
    return s;
}
}  // namespace

const std::vector<Setting>& All() {
    static const std::vector<Setting> s = Build();
    return s;
}

std::vector<const char*> Groups() {
    std::vector<const char*> g;
    for (auto& s : All()) {
        bool seen = false;
        for (auto* x : g) seen |= std::strcmp(x, s.group) == 0;
        if (!seen) g.push_back(s.group);
    }
    return g;
}
}  // namespace settings
