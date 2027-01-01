#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <tuple>

#include "buildcheck.h"
#include "accessinputlogic.h"
#include "padbindslogic.h"
#include "appearancelist.h"
#include "config.h"
#include "diag/diag.h"
#include "hudhidelogic.h"
#include "hudpresetlogic.h"
#include "narrationlogic.h"
#include "presetlogic.h"

#include "fixes/accessinput.h"
#include "fixes/buttonart.h"
#include "fixes/padbinds.h"
#include "fixes/appearance.h"
#include "fixes/appearancemenu.h"
#include "fixes/audio.h"
#include "fixes/captions.h"
#include "fixes/narration.h"
#include "fixes/drawdistance.h"
#include "fixes/blackbars.h"
#include "fixes/camera.h"
#include "fixes/turnspeed.h"
#include "fixes/cheats.h"
#include "fixes/cutsceneskip.h"
#include "fixes/fov.h"
#include "fixes/waypoint.h"
#include "fixes/collectibles.h"
#include "fixes/gearscroll.h"
#include "fixes/gun.h"
#include "fixes/framelimiter.h"
#include "fixes/enemyinfo.h"
#include "fixes/possessedarmor.h"
#include "fixes/hud.h"
#include "fixes/introvideos.h"
#include "fixes/keycombos.h"
#include "fixes/keymove.h"
#include "fixes/levelscaling.h"
#include "fixes/menutext.h"
#include "fixes/modversion.h"
#include "fixes/lightfade.h"
#include "fixes/lookset.h"
#include "fixes/postfx.h"
#include "fixes/savebackup.h"
#include "fixes/shop.h"
#include "fixes/warhunt.h"
#include "fixes/stonetable.h"
#include "fixes/subtitles.h"
#include "fixes/randomizer.h"
#include "fixes/cutweapons.h"
#include "fixes/renderer.h"
#include "menu/bosslist.h"
#include "menu/cameditor.h"
#include "menu/menu.h"

namespace settings {
namespace {
using K = Kind;

void ApplyPreset();
void ApplyHudPreset();
bool HudPartRowsVisible();

// The hint of the rows of a feature not checked in game yet (its module's Available() is false: disabled for now).
constexpr const char* kDesigned = "Coming in a later update";

std::vector<Setting> Build() {
    std::vector<Setting> s;
    auto add = [&](Setting x) { s.push_back(std::move(x)); };

    // ---- World map
    {
        Setting x{"Interface/World map", L"Waypoint", L"Color", "Waypoint colour",
                  "Colour of the waypoint you place with a right click on the world map.", K::Choice, 0, 0, 0, nullptr,
                  L"Red", {L"Red", L"Orange", L"Yellow", L"Green", L"Cyan", L"Blue", L"Purple", L"Pink", L"White"},
                  false, fixes::waypoint::Reload};
        // The swatch on the Mod Settings page: about how each colour looks on the map (a tint on the gold marker).
        x.swatch = [](const std::wstring& c) -> unsigned {
            static const struct {
                const wchar_t* name;
                unsigned rgb;
            } kColors[] = {{L"Red", 0xE83A2E},  {L"Orange", 0xF08A24}, {L"Yellow", 0xF2D43A},
                           {L"Green", 0x4CC84A}, {L"Cyan", 0x3AD6E0},   {L"Blue", 0x3A6EF0},
                           {L"Purple", 0xA45AF0}, {L"Pink", 0xF27AC8},  {L"White", 0xF2F2F2}};
            for (auto& k : kColors)
                if (_wcsicmp(k.name, c.c_str()) == 0) return k.rgb;
            return 0x808080;
        };
        add(x);
    }
    {
        using fixes::collectibles::Reload;
        constexpr const char* kMap = "Interface/World map";
        add({kMap, L"Collectibles", L"Show", "Collectibles on map",
             "Book of the Dead pages, Lost Relics, Stonebites, gnome statues, chests and Boatman coins on the world "
             "map. On the map of the area they are in they show at their place; a dungeon's are listed when the "
             "selection is on the dungeon on the overworld map.",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, Reload});
        add({kMap, L"Collectibles", L"Collected", "Found collectibles on map",
             "Collectibles you already picked up or opened (read from your save): Hide = not shown, Dim = shown "
             "faded, Show = shown like the others.",
             K::Choice, 0, 0, 0, nullptr, L"Hide", {L"Hide", L"Dim", L"Show"}, false, Reload,
             [] { return config::GetBool(L"Collectibles", L"Show", true); }, "Turn on Collectibles on map to use this"});
        Setting hints{kMap, L"Collectibles", L"Hints", "Hints for missing collectibles",
                      "The list on the map also says where missing collectibles are. Switched on the map itself (Toggle Hints).",
                      K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload};
        hints.page = false;  // its switch is in the map's bar
        add(hints);
    }

    // ---- Camera (FOV keeps its own [FOV] ini section)
    {
        using fixes::camera::Reload;
        constexpr const char *kCam = "Camera/View", *kCamBars = "Camera/Shake and black bars";
        add({kCam, L"Camera", L"Editor", "Camera editor",
             "Tune the camera while you see the game: closes the menus and shows a small panel over the game with the "
             "field of view, distance, height, side offset and shake. Up / Down pick a value, "
             "Left / Right or the mouse wheel change it (Shift: bigger steps), right mouse drag looks at Death from "
             "other sides. Enter saves, Esc puts the values back. Needs a loaded game.",
             K::Action, 0, 0, 0, nullptr, nullptr, {}, false, menu::cameditor::Open, menu::cameditor::Available,
             "Load a game to use the camera editor"});
        add({kCam, L"FOV", L"Scale", "Field of view", "1.0 = game default. 1.2 = 20% wider view. Cutscenes keep their framing.",
             K::Float, 1.7f, 0.5f, 2.5f, "%.2f", nullptr, {}, false, fixes::fov::Reload});
        add({kCam, L"Camera", L"Distance", "Camera distance",
             "How far behind Death the camera follows. 1.0 = game default, 1.5 = half again as far. The camera still "
             "pulls in at walls. Cutscenes, dialogue and the lock-on camera are unchanged.",
             K::Float, 1, 0.6f, 2.0f, "x%.2f", nullptr, {}, false, Reload});
        add({kCam, L"Camera", L"Height", "Camera height",
             "Moves the camera up (+) or down (-). 0 = game default. Not in cutscenes or dialogue.", K::Float, 0, -40,
             80, "%+.0f", nullptr, {}, false, Reload});
        add({kCam, L"Camera", L"Side", "Camera side offset",
             "Over-the-shoulder view: moves the camera right (+, Death on the left of the screen) or left (-). "
             "0 = game default. Not in cutscenes or dialogue.",
             K::Float, 0, -60, 60, "%+.0f", nullptr, {}, false, Reload});
        add({kCam, L"Camera", L"TurnSpeed", "Camera turn speed",
             "How fast the camera turns with the controller and the mouse while you walk, ride and climb. 1.0 = game "
             "default, 2.0 = twice as fast. Aiming has the game's own Aim Sensitivity (Options > Game).",
             K::Float, 1, 0.5f, 3.0f, "x%.2f", nullptr, {}, false, fixes::turnspeed::Reload});
        add({kCamBars, L"Camera", L"Shake", "Camera shake",
             "Screen shake from hits, landings, explosions and bosses, and the blur that comes with it. 100% = game "
             "default, 0% = none. Cutscenes keep their shake; at 0% their shake blur is removed too.",
             K::Float, 100, 0, 100, "%.0f%%", nullptr, {}, false, Reload});
        add({kCamBars, L"Camera", L"NoLockOnBars", "No black bars when locked on",
             "The game slides thin black bars in at the top and bottom while you're locked on to an enemy. On = no "
             "bars; the picture under them is always drawn, so nothing else changes.",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::blackbars::Reload});
        add({kCamBars, L"Camera", L"NoCutsceneBars", "No black bars in cutscenes",
             "The game puts black bars at the top and bottom in its in-engine cutscenes and in finishers and other "
             "scripted moves. On = no bars: the full picture shows, a little more than the scenes were framed for. "
             "Pre-rendered videos keep the bars that are in the video. Ultrawide screens have no bars anyway.",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::blackbars::Reload});
    }

    // ---- Graphics: preset (first row of the tab, no section heading: the row names itself; Read shows the preset the
    // current values match, see below)
    {
        std::vector<const wchar_t*> names(std::begin(presets::kNames), std::end(presets::kNames));
        add({"Graphics", L"Graphics", L"Preset", "Graphics preset",
             "Sets draw distance, shadow resolution, the game's SSAO, DS2Fix's ambient occlusion, sharpening, "
             "god rays and heat haze at once. Original = the game's own rendering. Low / Medium / High / Ultra trade speed "
             "for quality; Ultra+ adds DS2Fix's ambient occlusion and 8192 shadow maps (8 GB of video memory or more). "
             "Changing any of those settings yourself shows Custom. Film grain, colour grading, depth of field, bloom and "
             "FOV are left as you set them. Shadow resolution changes need a restart.",
             K::Choice, 0, 0, 0, nullptr, presets::kNames[presets::kDefault], names, false, ApplyPreset});
    }
    // ---- Graphics
    add({"Graphics/Detail", L"Graphics", L"DrawDistance", "Draw distance",
         "1.0 = game default. 2.0 = objects fade out, disappear and switch to low detail twice as far away. "
         "Higher values cost performance.",
         K::Float, 1, 0.5f, 3.0f, "%.2f", nullptr, {}, false, fixes::drawdistance::Reload});

    // ---- Controls
    {
        // Set on the Controller tab ("DS2Fix gear buttons", then the "DS2Fix: next / prev gear" rows;
        // fixes::padbinds::SetGear / Assign), so not page rows:
        // DS2Fix.ini and the dev toolkit's set= only.
        const std::vector<const wchar_t*> pad = {L"None", L"DPadUp", L"DPadDown", L"DPadLeft", L"DPadRight", L"LB", L"RB", L"LeftStick", L"RightStick", L"Back", L"A", L"B", L"X", L"Y"};
        Setting next{"Controller/Gear", L"Gear", L"ControllerNext", "Controller: next gear",
                     "Button that picks the next gear during gameplay (it does nothing else then; menus are unaffected).",
                     K::Choice, 0, 0, 0, nullptr, L"None", pad, false, fixes::gearscroll::Reload};
        Setting prev{"Controller/Gear", L"Gear", L"ControllerPrev", "Controller: previous gear",
                     "Button that picks the previous gear during gameplay.", K::Choice, 0, 0, 0, nullptr, L"None",
                     pad, false, fixes::gearscroll::Reload};
        Setting hold{"Controller/Gear", L"Gear", L"ControllerHold", "Controller: gear with Wrath held",
                     "While the Wrath button (LB) is held, the potion buttons (D-pad left / right) pick the previous / next "
                     "gear; alone they stay the potions. Used while next / previous gear are None.",
                     K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::gearscroll::Reload};
        next.page = prev.page = hold.page = false;
        add(next);
        add(prev);
        add(hold);

    }

    // ---- HUD layout: preset (first row of the section; Read shows Custom once a part was moved by hand, see below)
    {
        std::vector<const wchar_t*> names(std::begin(hudpresets::kNames), std::end(hudpresets::kNames));
        add({"Interface/HUD layout", L"HUDLayout", L"Preset", "HUD layout preset",
             "Sets the place and size of every HUD part below at once, worked out for your resolution and screen "
             "shape. Original = the game's layout (the minimap in the screen's corner on ultrawide screens too). Compact = smaller and closer to the screen edges. Centered = on "
             "ultrawide screens the parts move in to the middle 16:9 area (nothing changes on 16:9 screens). "
             "Large = bigger, for a TV or readability. Moving or resizing a part yourself shows Custom.",
             K::Choice, 0, 0, 0, nullptr, hudpresets::kNames[hudpresets::kDefault], names, false, ApplyHudPreset});
        std::vector<const wchar_t*> corners(std::begin(hudpresets::kCornerNames), std::end(hudpresets::kCornerNames));
        add({"Interface/HUD layout", L"HUDLayout", L"HealthSide", "HUD corner",
             "Where the health bars go. Top left = as in the game. Top right = a mirror image of the game's layout: "
             "the health bars at the top right, growing toward the middle, the potion slots under them, the gear icon "
             "at the top left. Bottom left / Bottom right: the health bars at the bottom with the potion slots above "
             "them and the gilt counter beside them; the button prompts and the boss health bar go to the top, the "
             "gear icon to the top left. The minimap stays where it is (move it with Custom): with Bottom right the health "
             "bars sit left of it. "
             "Works with every preset and with the values below (X counts toward the middle for mirrored parts).",
             K::Choice, 0, 0, 0, nullptr, hudpresets::kCornerNames[0], corners, false, ApplyHudPreset});
    }
    // ---- HUD layout (X/Y/Scale per part)
    struct Part {
        const wchar_t* x; const wchar_t* y; const wchar_t* sc; const char* name;
    };
    for (auto p : {Part{L"HealthX", L"HealthY", L"HealthScale", "Health bars"},
                   Part{L"PotionsX", L"PotionsY", L"PotionsScale", "Potion slots"},
                   Part{L"ActiveGearX", L"ActiveGearY", L"ActiveGearScale", "Gear"},
                   Part{L"BossHealthX", L"BossHealthY", L"BossHealthScale", "Boss health"},
                   Part{L"ButtonPromptsX", L"ButtonPromptsY", L"ButtonPromptsScale", "Button prompts"},
                   Part{L"SoulsX", L"SoulsY", L"SoulsScale", "Gilt and XP pop-ups"},
                   Part{L"MinimapX", L"MinimapY", L"MinimapScale", "Minimap"}}) {
        // Shown only with the preset at Custom (HudPartRowsVisible).
        Setting rx{"Interface/HUD layout", L"HUDLayout", p.x, p.name, "Move right (+) or left (-).", K::Float, 0, -1280, 1280, "X %.0f",
                  nullptr, {}, false, fixes::hud::Reload};
        Setting ry{"Interface/HUD layout", L"HUDLayout", p.y, p.name, "Move down (+) or up (-).", K::Float, 0, -720, 720, "Y %.0f",
                  nullptr, {}, false, fixes::hud::Reload};
        Setting rs{"Interface/HUD layout", L"HUDLayout", p.sc, p.name, "Size in percent.", K::Float, 100, 10, 400, "%.0f%%", nullptr,
                   {}, false, fixes::hud::Reload};
        for (Setting* row : {&rx, &ry, &rs}) {
            row->visible = HudPartRowsVisible;
            add(*row);
        }
    }

    // ---- HUD
    add({"Interface/HUD", L"HUD", L"HideAll", "Hide the whole HUD", "Menus and important pop-ups stay visible.", K::Bool, 0, 0, 0, nullptr,
         nullptr, {}, false, fixes::hud::Reload});
    {
        Setting x{"Interface/HUD layout", L"HUD", L"ShowWhen", "Show HUD",
                  "Only in fights: the gear icon and the minimap are away while you explore and come back when an enemy "
                  "notices you or a fight starts, until 5 seconds after it. The gear icon also shows while you aim or change "
                  "gear, the health bars and potions while your health is low. Button prompts always show. A part set to "
                  "Always shown stays.", K::Choice, 0, 0, 0, nullptr, hudhide::kWhenNames[0],
                  {hudhide::kWhenNames[0], hudhide::kWhenNames[1]}, false, fixes::hud::Reload};
        x.choiceText = [](const wchar_t* v) -> const char* {
            return std::wcscmp(v, hudhide::kWhenNames[1]) == 0 ? "Only in fights" : "Always";
        };
        x.tip = "Only in fights: gear icon and minimap away while you explore. Always shown keeps a part.";
        add(x);
    }
    add({"Interface/HUD", L"HUD", L"ToggleKey", "Show/hide HUD key", "Shows or hides the whole HUD while playing.", K::Key, 0, 0, 0, nullptr,
         L"H", {}, false, fixes::hud::Reload});
    add({"Interface/HUD pop-ups", L"HUD", L"ShowVersion", "DS2Fix version", "The small DS2Fix version at the top right of the screen while you play.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::modversion::Reload});
    // One row per HUD part (hudhidelogic.h): Auto (the game's behaviour) / Always (only the parts the game fades out on
    // a timer) / Hidden. Always shown, they apply with every HUD layout preset. The older Hide* / AlwaysShow* keys are
    // read while a part's key is missing (Read) and dropped when it is written (Write).
    {
        constexpr const char* kAuto = " Auto = the game's own behaviour.";
        constexpr const char* kKeep = " Cutscenes, dialogue and menus hide it as usual; the HUD key hides it with the rest.";
        static const std::string help[hudhide::kPartCount] = {
            std::string("Health, wrath and experience bars (top left). Always shown = they stay up instead of fading out "
                        "when nothing happens; the potion slots show with them, as in the game. Hidden = never shown.") +
                kAuto + kKeep,
            std::string("The potion slots under the health bars. Always shown = they stay up instead of fading out. "
                        "Hidden = never shown.") + kAuto + kKeep,
            std::string("The gilt counter and the gilt and XP pop-ups (bottom left). Always shown = it stays up instead "
                        "of fading out a few seconds after it changes. Hidden = never shown.") + kAuto + kKeep,
            std::string("Hidden = the gear icon at the top right is not shown, and with it the gun's ammo pips, its "
                        "overheat meter and the Soul Splitter prompt. The gear still works. Always shown = also while "
                        "you explore with Show HUD set to Only in fights.") + kAuto,
            std::string("Hidden = the minimap is not shown. Always shown = also while you explore with Show HUD set to "
                        "Only in fights.") + kAuto,
            std::string("Hidden = the button prompts (e.g. to open a chest or climb) are not shown.") + kAuto,
            std::string("Hidden = the boss health bar is not shown (nor the boss name that comes with it).") + kAuto,
            std::string("Hidden = the combo counter is not shown.") + kAuto,
            std::string("Hidden = the target reticle is not shown.") + kAuto,
            std::string("Hidden = the \"Switch Forms\" prompt under the gear icon while split by Soul Splitter is not "
                        "shown.") + kAuto,
            std::string("The cross of wrath abilities the game shows in fights for the controller's quick select. On "
                        "mouse and keyboard it only shows Tab / Esc / Space labels. Hidden = not shown; the abilities "
                        "still work.") + kAuto,
        };
        // Mod Settings tooltips (at most kTipChars).
        static const char* const tip[hudhide::kPartCount] = {
            "Health, wrath and XP bars. Auto: they fade out when idle. Always shown or Hidden.",
            "Potion slots. Auto: they fade out when idle. Always shown or Hidden.",
            "Gilt, Boatman coins and pop-ups. Auto: they fade out when idle. Always shown or Hidden.",
            "Hidden: no gear icon, ammo or Soul Splitter prompt. Always shown: also outside fights.",
            "Hidden: no minimap. Always shown: also outside fights.",
            "Hidden: no button prompts.",
            "Hidden: no boss health bar (and no boss name).",
            "Hidden: no combo counter.",
            "Hidden: no target reticle.",
            "Hidden: no \"Switch Forms\" prompt while split by Soul Splitter.",
            "Hidden: no wrath quick-select cross (controller; on keyboard it shows Tab / Esc / Space).",
        };
        static const char* const label[hudhide::kPartCount] = {
            "Health bars", "Potions", "Gilt and Boatman coins", "Gear icon", "Minimap", "Button prompts", "Boss health",
            "Combo counter", "Target reticle", "Soul Splitter prompt", "Wrath quick menu"};
        for (int i = 0; i < hudhide::kPartCount; ++i) {
            const hudhide::PartDef& p = hudhide::kParts[i];
            Setting row{"Interface/HUD", L"HUD", p.key, label[i], help[i].c_str(), K::Choice, 0, 0, 0, nullptr,
                        hudhide::kModeNames[p.def],
                        p.canAlways ? std::vector<const wchar_t*>{L"Auto", L"Always", L"Hidden"}
                                    : std::vector<const wchar_t*>{L"Auto", L"Hidden"},
                        false, fixes::hud::Reload};
            row.choiceText = [](const wchar_t* v) -> const char* {
                return std::wcscmp(v, L"Always") == 0 ? "Always shown" : std::wcscmp(v, L"Hidden") == 0 ? "Hidden" : "Auto";
            };
            row.tip = tip[i];
            // Two sections that fit a column each: the parts always on screen, then the ones that come with events
            // (the boss name row next to the boss bar's).
            if (i > hudhide::kButtonPrompts) row.group = "Interface/HUD pop-ups";
            add(row);
            if (i == hudhide::kBossHealth)
                add({"Interface/HUD pop-ups", L"HUD", L"BossName", "Boss name",
                     "The game shows a boss's name nowhere. Top = the name of the boss you're fighting at the top of "
                     "the screen while its health bar is up, in the style of the lock-on reticle's names (under the bar "
                     "when your HUD layout puts the bars at the top). Game = none. Other enemies keep the game's own "
                     "name and level on the lock-on reticle.",
                     K::Choice, 0, 0, 0, nullptr, L"Top", {L"Game", L"Top"}, false, fixes::enemyinfo::Reload});
        }
    }

    // ---- Display
    add({"Graphics/Display", L"Borderless", L"Enabled", "Borderless fullscreen",
         "Borderless window instead of exclusive fullscreen: instant Alt-Tab, overlays work. Another Video Resolution "
         "than the monitor's is scaled to fit (aspect kept).", K::Bool, 1, 0, 0, nullptr, nullptr, {},
         true});
    {
        Setting r{"Graphics/Display", L"Graphics", L"Renderer", "Renderer",
                  "Vulkan (default) or the game's own DirectX9. Vulkan draws the same game through DXVK (Direct3D 9 on "
                  "Vulkan, shipped with DS2Fix in DS2Fix\\dxvk), with steadier frame times. DXVK's own settings go in "
                  "DS2Fix\\dxvk\\dxvk.conf. If the graphics card can't run Vulkan, DS2Fix sets this to DirectX9. "
                  "Takes effect after restarting the game.",
                  K::Choice, 0, 0, 0, nullptr, L"Vulkan", {L"DirectX9", L"Vulkan"}, true};
        // Vulkan is offered only while DS2Fix\dxvk\d3d9.dll is there (a value already set is still shown).
        r.choiceAvailable = [](const Setting&, const wchar_t* choice) {
            return _wcsicmp(choice, L"Vulkan") != 0 || fixes::renderer::DxvkAvailable();
        };
        r.apply = fixes::renderer::TryVulkanAgain;  // chosen again after Vulkan was turned off by a failed start
        add(std::move(r));
    }
    add({"Graphics/Display", L"FrameLimiter", L"MaxFps", "FPS cap (gameplay)",
         "0 = no cap. Loading screens and pauses are always held at 60 to prevent the freeze.", K::Float, 0, 0, 360, "%.0f", nullptr,
         {}, false, fixes::framelimiter::Reload});
    // ---- Vulkan off after a failed start (renderer.h): only then
    {
        Setting x{"Graphics/Display", L"Graphics", L"TryVulkanAgain", "Try Vulkan again",
                  "The game didn't get going on Vulkan at an earlier start, so it runs on DirectX 9. Choose the row to try "
                  "Vulkan again the next time the game starts.",
                  K::Action, 0, 0, 0, nullptr, nullptr, {}, false, fixes::renderer::TryVulkanAgain};
        x.visible = fixes::renderer::VulkanOff;
        x.tipText = fixes::renderer::VulkanOffText;
        x.pageStatus = fixes::renderer::TryAgainStatus;
        x.tip = "Vulkan failed at an earlier start, so the game runs on DirectX 9.";
        add(std::move(x));
    }
    add({"Graphics/Display", L"Graphics", L"RenderScale", "Render scale",
         "Draws the 3D picture smaller and scales it up, for more speed on weaker PCs. 100% = full size (off). The HUD "
         "and menus stay sharp at the full size. The screen goes black for a moment when you change it.",
         K::Float, 100, 50, 100, "%.0f%%", nullptr, {}, false, fixes::postfx::Reload});
    {
        Setting u{"Graphics/Display", L"Graphics", L"Upscaler", "Upscaler",
                  "How a render scale below 100% is scaled up. FSR = AMD FidelityFX Super Resolution 1 (sharper edges, uses "
                  "the Sharpen setting for its own sharpening). Bilinear = plain, softer.",
                  K::Choice, 0, 0, 0, nullptr, L"FSR", {L"FSR", L"Bilinear"}, false, fixes::postfx::Reload};
        u.page = false;  // the Graphics tab has no free row: DS2Fix.ini only (FSR is the default)
        add(std::move(u));
    }
    // ---- Graphics: picture (gameplay brightness / contrast / saturation, fixes/postfx.cpp)
    add({"Graphics/Picture", L"PostFX", L"Brightness", "Brightness",
         "Brightness of the 3D picture (not the HUD or menus). 1.0 = game default. The game's Gamma option still works "
         "as before.",
         K::Float, 1, 0.5f, 1.5f, "%.2f", nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Picture", L"PostFX", L"Contrast", "Contrast",
         "Contrast of the 3D picture (not the HUD or menus). 1.0 = game default, higher = darker darks and brighter "
         "lights.",
         K::Float, 1, 0.5f, 1.5f, "%.2f", nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Picture", L"PostFX", L"Saturation", "Saturation",
         "Colour strength of the 3D picture (not the HUD or menus). 1.0 = game default, 0.5 = washed out, 1.5 = vivid.",
         K::Float, 1, 0.5f, 1.5f, "%.2f", nullptr, {}, false, fixes::postfx::Reload});

    // ---- Graphics
    add({"Graphics/Detail", L"Lighting", L"StableLights", "Stop lights popping with the camera",
         "The game dims lights by where the camera points (their depth along the view, and their size on screen), so "
         "whole areas switch between lit and dark when you turn the camera. This keeps every light at full brightness.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::lightfade::Reload});
    add({"Graphics/Detail", L"Shadows", L"Resolution", "Shadow resolution",
         "Size of the real-time shadow maps (point lights get half). Game = the game's own "
         "choice (4096 at the highest Shadow quality on most PCs). 8192 is sharper but uses about 3 GB more video "
         "memory. Overrides the in-game Shadow quality. Takes effect after restarting the game.",
         K::Choice, 0, 0, 0, nullptr, L"Game", {L"Game", L"2048", L"4096", L"8192"}, true});
    add({"Graphics/Detail", L"Graphics", L"GameSSAO", "Game's SSAO",
         "The game's own ambient occlusion (soft shading in corners and under objects), the SSAO switch on the game's "
         "Options screen. Game = as set there. On / Off override it.",
         K::Choice, 0, 0, 0, nullptr, L"Game", {L"Game", L"On", L"Off"}, false, fixes::postfx::Reload});
    add({"Graphics/Detail", L"Graphics", L"Anisotropy", "Anisotropic filtering",
         "Keeps floors, roads and walls sharp when you look at them at a shallow angle (the game blurs them a few metres "
         "out). Game = the game's own filtering. 2 to 16 = sharper with each step; 16 costs little on current graphics "
         "cards. Shadows, the HUD and the post effects are not changed.",
         K::Choice, 0, 0, 0, nullptr, L"Game", {L"Game", L"2", L"4", L"8", L"16"}, false, fixes::postfx::Reload});
    add({"Graphics/Detail", L"PostFX", L"Antialiasing", "Antialiasing (SMAA)",
         "DS2Fix's SMAA smooths jagged edges of the 3D picture, before the HUD. Off = only the game's own anti-aliasing "
         "(its Options screen). With SMAA you may turn the game's own one down, it softens the whole picture.",
         K::Choice, 0, 0, 0, nullptr, L"Off", {L"Off", L"SMAA"}, false, fixes::postfx::Reload});
    // ---- Graphics: post effects
    add({"Graphics/Effects", L"PostFX", L"FilmGrain", "Film grain",
         "Adds animated film grain over the picture (the game has none). 0 = off.", K::Float, 0, 0, 100, "%.0f%%",
         nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"Sharpen", "Sharpen",
         "Contrast-adaptive sharpening of the 3D picture (the game has none). 0 = off.", K::Float, 0, 0, 100, "%.0f%%",
         nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"AmbientOcclusion", "Ambient occlusion (DS2Fix)",
         "DS2Fix's own screen-space ambient occlusion from the depth buffer: darkens creases, corners and contact areas, "
         "before the HUD. Stronger and more detailed than the game's SSAO (use one of the two). 0 = off. Costs some "
         "performance at high resolutions.",
         K::Float, 0, 0, 100, "%.0f%%", nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"DepthOfField", "Depth of field strength",
         "Blur of distant (or near) areas. 1.0 = game default, 0 = always sharp.", K::Float, 1, 0, 2, "%.2f", nullptr,
         {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"Bloom", "Bloom strength", "Glow around bright light. 1.0 = game default, 0 = off. Above 1 halos grow; wide bright areas such as lava "
         "level off instead of washing out.",
         K::Float, 1, 0, 3, "%.2f", nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"ColorGrading", "Colour grading",
         "The colour tint each area applies to the picture. Off shows the unfiltered colours.", K::Bool, 1, 0, 0,
         nullptr, nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"GodRays", "God rays", "Light shafts from the sun and bright lights.", K::Bool, 1, 0, 0,
         nullptr, nullptr, {}, false, fixes::postfx::Reload});
    add({"Graphics/Effects", L"PostFX", L"HeatHaze", "Heat haze / distortion",
         "Shimmer and refraction effects (heat, fire, magic).", K::Bool, 1, 0, 0, nullptr, nullptr, {}, false,
         fixes::postfx::Reload});
    // ---- Accessibility: picture ([Vision], fixes/postfx.cpp, accvisuallogic.h)
    {
        using fixes::postfx::Reload;
        constexpr const char* kVis = "Accessibility/Vision";
        auto filterOn = [] { return _wcsicmp(config::GetString(L"Vision", L"ColorBlind").c_str(), L"Off") != 0; };
        constexpr const char* kPickFilter = "Pick a colour-blind filter to use this";
        add({kVis, L"Vision", L"ColorBlind", "Colour-blind filter",
             "Shifts colours that a colour-blind viewer can't tell apart so they differ again (daltonization). "
             "Protanopia = red-blind, Deuteranopia = green-blind (the most common), Tritanopia = blue-blind. Applied "
             "to the 3D picture; with Colour filter on HUD also to the HUD and menus.",
             K::Choice, 0, 0, 0, nullptr, L"Off", {L"Off", L"Protanopia", L"Deuteranopia", L"Tritanopia"}, false,
             [] { Reload(); fixes::stonetable::Reload(); }});
        add({kVis, L"Vision", L"ColorBlindStrength", "Colour filter strength",
             "How strongly the colour-blind filter shifts colours. 100% = full correction.", K::Float, 100, 10, 100,
             "%.0f%%", nullptr, {}, false, Reload, filterOn, kPickFilter});
        add({kVis, L"Vision", L"ColorBlindHud", "Colour filter on HUD",
             "The colour-blind filter also covers the HUD, the menus and the title screen. Off = only the 3D picture.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload, filterOn, kPickFilter});
        add({kVis, L"Vision", L"StoneLetters", "Letters on stones",
             "Puts a letter on Blackroot's three kinds of Stonebites, which otherwise differ only in colour: P (Power, red), "
             "M (Mystics, blue) and R (Resistance, yellow). In his window: your stones, the traded ones and the list of "
             "combinations. The stone you are on is named, and dimmed combinations are brighter. Also on while the "
             "colour-blind filter is on.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::stonetable::Reload});
        add({kVis, L"Vision", L"FlashReduction", "Flash reduction",
             "Holds back sudden bright flashes (white flashes, lightning, explosions): parts of the 3D picture may "
             "brighten only a little at once and the rest over a fraction of a second. 0 = off. Higher values limit "
             "more and adapt slower (walking out into daylight takes up to a second at 100%). The HUD is never "
             "dimmed.",
             K::Float, 0, 0, 100, "%.0f%%", nullptr, {}, false, Reload, fixes::postfx::FlashAvailable, kDesigned});
        auto dotOn = [] { return config::GetBool(L"Vision", L"CenterDot", false); };
        constexpr const char* kDotHint = "Turn on Centre dot to use this";
        add({kVis, L"Vision", L"CenterDot", "Centre dot",
             "A small dot in the middle of the screen during gameplay, a fixed point for the eyes that helps against "
             "motion sickness. Hidden in menus, cutscenes, dialogue and photo mode.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload});
        add({kVis, L"Vision", L"CenterDotSize", "Centre dot size",
             "Radius of the centre dot in pixels at 1080p (scaled with the resolution).", K::Float, 3, 1, 10, "%.0f px",
             nullptr, {}, false, Reload, dotOn, kDotHint});
        add({kVis, L"Vision", L"CenterDotOpacity", "Centre dot opacity", "How solid the centre dot is.", K::Float, 100,
             10, 100, "%.0f%%", nullptr, {}, false, Reload, dotOn, kDotHint});
    }
    // ---- Startup
    // ---- Game version notice: only while the exe isn't the supported one or a feature is off (buildcheck.h)
    {
        Setting x{"General/Game version", L"BuildCheck", L"Notice", "Some features are off",
                  "Your game version isn't the one DS2Fix is made for, so some features are off (their rows are greyed "
                  "out). If a Steam beta branch is selected (Properties > Betas, e.g. publicbeta), switch it to None; "
                  "otherwise Verify integrity of game files. Choose the row to see the list.",
                  K::Action, 0, 0, 0, nullptr, nullptr, {}, false, buildcheck::ShowNotice};
        x.visible = buildcheck::NoticeActive;
        x.tipText = buildcheck::NoticeText;
        x.tip = "Your game version isn't the one DS2Fix is made for: some features are off.";
        add(std::move(x));
    }
    add({"General/Intros and scenes", L"IntroVideos", L"Skip", "Skip intro logo videos", "Go straight to the title screen.", K::Bool, 1, 0, 0,
         nullptr, nullptr, {}, true});
    add({"General/Intros and scenes", L"IntroVideos", L"SkipRecap", "Skip story recap on load",
         "Skips the narrated \"story so far\" painting shown when a save loads; the normal loading screen shows instead.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::introvideos::Reload});
    add({"General/Intros and scenes", L"CutsceneSkip", L"Enabled", "Skip in-game scenes",
         "The short scenes the game gives no skip for (camera pans, boss intros) can be skipped: Space or a left "
         "click skips, any other key shows the Skip prompt and Enter confirms it. Esc always pauses. Off: no Skip "
         "prompt and no skipping in any scene, the story cutscenes and videos the game itself lets you skip included.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::cutsceneskip::Reload});
    add({"General/Intros and scenes", L"CutsceneSkip", L"ShowPrompt", "Show skip prompt",
         "Shows the Skip prompt in scenes and videos when a key is pressed. Off: no prompt in any of them, but "
         "skipping still works: Space, Enter or a left click skips at once. Esc always pauses.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::cutsceneskip::Reload,
         [] { return config::GetBool(L"CutsceneSkip", L"Enabled", true); }, "Turn on Skip in-game scenes to use this"});
    add({"General/Intros and scenes", L"IntroVideos", L"SkipTitle", "Start in your last save (skip title)",
         "After the game starts, go straight into your last save, as Continue would: no press-any-key screen, save "
         "list or main menu. Hold Shift or Esc while the game starts to get the title screen instead. With no save to "
         "continue (an empty or damaged slot) the save list stays up as usual.",
         K::Bool, 0, 0, 0, nullptr, nullptr, {}, true});

    // ---- Stability
    {
        Setting x{"General/Saves and reports", L"Debug", L"ExportReport", "Export problem report",
                  "Something went wrong? Writes DS2Fix_report_<date>.zip to your Desktop: DS2Fix's logs of the last 5 "
                  "sessions (this one up to now), crash and freeze dumps, DS2Fix.ini and the game's options file, with "
                  "a summary.txt to read first. Your user name, computer name and Steam id are removed from the text "
                  "files; save games are not included. You can type one line about what happened first (optional). "
                  "Send the zip to whoever helps you with DS2Fix.",
                  K::Action, 0, 0, 0, nullptr, nullptr, {}, false, diag::ExportPrompt};
        x.status = diag::ExportStatus;
        x.pageStatus = diag::ExportPageStatus;
        add(std::move(x));
    }
    // ---- Save backups
    add({"General/Saves and reports", L"SaveBackup", L"Enabled", "Back up saves automatically",
         "Before the game overwrites a save slot, the current file is copied to Documents\\My Games\\Darksiders2\\"
         "DS2Fix backups, named with the slot, date, time and Death's level. A copy identical to the newest backup is "
         "skipped. FEATURES.md says how to restore one.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::savebackup::Reload});

    // ---- Enemy randomizer
    // ---- Boss rematch (menu/bosslist.cpp)
    add({"General/Enemies and bosses", L"Rematch", L"Open", "Fight a boss again...",
         "Lists bosses to fight again, with your best times. Nothing of a rematch is saved, no loot, no "
         "XP: afterwards, or when you die, your last save is loaded. What you did since that save is lost, so save first. "
         "To give up, use the pause menu. Needs a loaded game.",
         K::Action, 0, 0, 0, nullptr, nullptr, {}, false, menu::bosslist::Open, menu::bosslist::Available,
         "Not now: load a game, or finish the rematch"});
    // ---- Shops
    add({"General/Shops and loot", L"Shop", L"SkipFixedPopup", "Skip the popup for fixed items",
         "The \"Random Item\" popup only comes for purchases whose result is random (Vulgrim's Gilded, Jeweled and "
         "other boxes). An item that is always the same (the Legacy Artifact, ...) just goes to the inventory.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::shop::Reload});
    // ---- Loot
    add({"General/Shops and loot", L"Loot", L"CutWeapons", "Cut weapons in chests",
         "Five finished weapons the game never hands out can come out of chests: an axe and claws (from level 17) "
         "and a Noss hammer, polearm and tonfa (from level 24). Each has the same chance as the other models of its "
         "kind and level, with random stats like them. Enemy drops and shops stay as they are. Applies to chests "
         "opened from now on.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::cutweapons::Reload});
    add({"General/Shops and loot", L"Loot", L"PossessedArmor", "Possessed armor",
         "Shoulders, chest pieces, gloves and boots can drop possessed, as rarely as weapons do: sacrifice items to them and "
         "they level up. With the Demonheart talisman, every Common piece that drops is possessed, as with weapons. "
         "Legendary armor stays as it is. Possessed armor you got stays when this is off.",
         K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::possessedarmor::Reload});
    // ---- Armor appearance, the last section of the General tab (Interface fills its three columns with the HUD); per
    // slot: Default or one of appearancelist's looks that has a piece for the slot
    {
        namespace al = appearancelist;
        static std::vector<const wchar_t*> looks[al::kSlotCount];
        for (int slot = 0; slot < al::kSlotCount; ++slot) {
            looks[slot] = {al::kDefault};
            for (auto& l : al::kLooks)
                if (l.visual[slot]) looks[slot].push_back(l.label);
        }
        auto offered = [](const Setting& st, const wchar_t* choice) {
            return fixes::appearance::ChoiceAvailable(st.key, choice);
        };
        const char* (*status[al::kSlotCount])() = {fixes::appearance::StatusShoulders, fixes::appearance::StatusChest,
                                                   fixes::appearance::StatusGloves,    fixes::appearance::StatusBoots,
                                                   fixes::appearance::StatusPrimary,   fixes::appearance::StatusSecondary};
        constexpr const char* kApp = "General/Appearance";
        add({kApp, L"Appearance", L"Catalog", "Appearance...",
             "The catalog of looks: closes the menus and opens the inventory, whose Shoulders, Body Armor, Gauntlets, "
             "Boots, Primary and Secondary tabs then show every look as item icons, with Death next to them. Accept "
             "(or double-click) on a look and Death wears it at once (saved here); the equipped item keeps its stats. "
             "\"Default look\" goes back to the item's own look, Back to your items. Only looks "
             "of items you have unless \"Offer every look\" is on; weapons only of the kind you hold. Also in the "
             "inventory: Accept on an armor piece or weapon, then All looks. Needs a loaded game.",
             K::Action, 0, 0, 0, nullptr, nullptr, {}, false, fixes::appearancemenu::OpenCatalogAction,
             fixes::appearancemenu::CatalogAvailable, "Load a game to open the catalog"});
        for (int slot = 0; slot < al::kSlotCount; ++slot) {
            const char* help =
                al::IsWeaponSlot(slot)
                    ? "The look Death's weapon in this slot shows (held and stowed). Default = the weapon's own look. "
                      "Another look only changes the model: the equipped weapon, its stats and its name stay. Only "
                      "weapons of the same kind are listed (scythes; hammers, axes, glaives, ... for the secondary), "
                      "only ones you have (equipped or in the inventory) unless \"Offer every look\" is on. A look "
                      "of another kind than the weapon you hold is not used. Easier: \"Appearance...\" above (the "
                      "catalog with the item icons), or in the inventory Accept on a weapon, then Use this look."
                    : "The look Death shows for this armor slot. Default = the equipped piece's own look. Another look "
                      "only changes the mesh: the equipped piece, its stats and its name stay. Lists the armor you have "
                      "(equipped or in the inventory) unless \"Offer every look\" is on. Easier: \"Appearance...\" "
                      "above (the catalog with the item icons), or in the inventory Accept on an armor piece, then "
                      "Use this look.";
            Setting x{kApp, L"Appearance", al::kSlots[slot].key, al::kSlots[slot].label, help,
                      K::Choice, 0, 0, 0, nullptr, al::kDefault, looks[slot], false, fixes::appearance::Reload};
            x.status = status[slot];
            x.choiceAvailable = offered;
            x.page = false;  // looks are picked in the catalog (Appearance...); the lists are DS2Fix.ini lines only
            add(x);
        }
        {
            Setting x{kApp, L"LookSets", L"NextKey", "Next look set key",
                      "Changes to the next look set while you play: your items' own looks, then each set you saved (inventory, All looks, Save look in the bar below).", K::Key, 0, 0, 0, nullptr, L"",
                      {}, false, fixes::lookset::Reload};
            x.shortLabel = "Look sets";
            x.tip = "Next look set while you play. Save them in the inventory: All looks, Save look.";
            add(x);
        }
        add({kApp, L"Appearance", L"AnyLook", "Offer every look",
             "Off = the catalog offers only looks of items you have (equipped or in the inventory). On = every armor set and weapon in the game, including ones you haven't found (weapons "
             "still only of the kind you hold).",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::appearance::Reload});
        add({kApp, L"Appearance", L"HideHeadPiece", "Hide head piece",
             "Hides the part some shoulder armor puts on Death's head (the horns of the Abyssal shoulders); the rest "
             "of the shoulder piece stays. Works with the armor's own look and with a look picked in Appearance..., "
             "in the game, the inventory and the catalog.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::appearance::Reload});
    }
    {
        using fixes::randomizer::Available;
        using fixes::randomizer::Enabled;
        using fixes::randomizer::Reload;
        constexpr const char* kRnd = "General/Enemies and bosses";
        add({kRnd, L"Randomizer", L"Enabled", "Random enemies",
             "Every regular enemy spawns as any other one of its size from the whole game, for example a legion soldier in the "
             "Forge Lands, and now and then as a boss. Drawn anew every time. They have the level of the enemy they replace; XP "
             "and loot are their own. The story's bosses and characters never change. Needs about 1.5 GB more memory until the "
             "game closes. Applies to enemies that spawn from now on (re-enter an area to see it).",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload, Available, "Coming in a later update"});
        add({kRnd, L"Randomizer", L"Amount", "Enemy amount",
             "More regular enemies at every spot: 1.5x, 2x or 3x as many (of the big ones at most twice as many). The extra "
             "ones give half the XP. A fight is over when its own enemies are dead, whatever is left of the extra ones. Never "
             "bosses. Costs frame rate. Applies to enemies that spawn from now on.",
             K::Choice, 0, 0, 0, nullptr, L"Off", {L"Off", L"1.5x", L"2x", L"3x"}, false, Reload, Available,
             "Coming in a later update"});
        add({"General/Enemies and bosses", L"WarHunt", L"Enabled", "War hunts you",
             "War, the rider from the fight at the Crowfather's, comes after you while you roam the open world. He comes every 10 to 20 minutes outdoors, "
             "follows your trail and loses it when you get far away or enter a dungeon, a town or a Tree of Life. Beating him gives gilt and XP.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::warhunt::Reload});
    }

    // ---- Enemy level scaling
    {
        using namespace fixes::levelscaling;
        constexpr const char* kGroup = "General/Enemy level scaling";
        constexpr const char* kOff =
            kAvailable ? "Turn on Enemy level scaling to use these" : "Coming in a later update";
        add({kGroup, L"LevelScaling", L"Enabled", "Enemy level scaling",
             "Enemies below your level are raised to it when they spawn, so earlier areas stay a fight. Their health, "
             "damage, defense and the XP they give follow the game's own tables for the new level; loot is unchanged "
             "(the game drops it at your level anyway). Never lowers an enemy. Applies to enemies that spawn from now "
             "on (re-enter an area to see it).",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload, Available, "Coming in a later update"});
        add({kGroup, L"LevelScaling", L"BelowYou", "Levels below yours",
             "How many levels under yours enemies are raised to: 0 = your level, 2 = a level 20 Death meets level 18 enemies "
             "or higher.",
             K::Int, 0, 0, 10, "%.0f", nullptr, {}, false, Reload, Enabled, kOff});
        add({kGroup, L"LevelScaling", L"Bosses", "Scale bosses too",
             "Off: bosses (the ones with a boss health bar) keep the game's level. On: they are raised like other "
             "enemies.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload, Enabled, kOff});
    }

    // ---- Accessibility: subtitles and menu text (acc-ui block; the other Accessibility sections are added elsewhere)
    {
        constexpr const char* kText = "Accessibility/Text";
        add({kText, L"MenuText", L"Size", "Menu text size",
             "Bigger text where DS2Fix can enlarge it without breaking the layout: the item description (More Info), "
             "DS2Fix's ability text in the item panel, the Mod Settings tooltips and the pause menu (the whole list "
             "dialog is shown larger). The game's other menus keep their size.",
             K::Float, 100, 100, 150, "%.0f%%", nullptr, {}, false, fixes::menutext::Reload});
        add({kText, L"ItemPanel", L"RarityName", "Show item rarity",
             "Writes the rarity after the name of weapons, armor and talismans (Common, Uncommon, Rare, Epic, "
             "Legendary, Possessed), so it doesn't depend on the name's colour.",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::menutext::Reload});
        add({kText, L"ItemPanel", L"LevelMarker", "Mark too-high levels",
             "Items whose required level is above Death's get \"level too high\" after their name, not only a red "
             "level number.",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::menutext::Reload});
        constexpr const char* kSubs = "Accessibility/Subtitles";
        add({kSubs, L"Subtitles", L"Size", "Subtitle size",
             "Size of the subtitles (dialogue and cutscenes) in percent of the game's. Longer lines wrap into more "
             "lines; the text always stays on screen (it gets smaller again only if it wouldn't fit).",
             K::Float, 100, 100, 200, "%.0f%%", nullptr, {}, false, fixes::subtitles::Reload});
        add({kSubs, L"Subtitles", L"Background", "Subtitle background",
             "A dark box behind every subtitle, so it can be read over bright scenes.", K::Bool, 1, 0, 0, nullptr,
             nullptr, {}, false, fixes::subtitles::Reload});
        add({kSubs, L"Subtitles", L"BackgroundOpacity", "Background opacity",
             "How dark the subtitle background box is (100% = solid black).", K::Float, 60, 10, 100, "%.0f%%", nullptr,
             {}, false, fixes::subtitles::Reload, fixes::subtitles::BackgroundOn, "Turn on Subtitle background to use this"});
        add({kSubs, L"Subtitles", L"SpeakerNames", "Speaker names",
             "Puts the name of who is talking in front of a subtitle (\"Death: ...\") when DS2Fix knows the speaker "
             "from the line's voice recording (main characters only; other lines stay as they are).",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::subtitles::Reload});
        add({kSubs, L"Subtitles", L"HideShade", "Hide dialogue shade",
             "Hides the dark gradient the game puts over the bottom of the screen while a subtitle is up (any spoken "
             "line: conversations, Death's remarks, Dust, scenes). The subtitle text stays; Accessibility > Subtitles > "
             "Subtitle background keeps it readable over bright scenes.",
             K::Bool, 1, 0, 0, nullptr, nullptr, {}, false, fixes::subtitles::Reload});
    }

    // ---- Cheats (none with [Cheats] ShowTab = 0: a tab without settings isn't shown)
    if (CheatsShown()) {
        using namespace fixes::cheats;
        constexpr const char* kOff = "Turn on Enable cheats to use these";
        add({"Cheats", L"Cheats", L"Enabled", "Enable cheats",
             "Master switch. While off, every cheat below does nothing (their settings are kept).", K::Bool, 0, 0, 0,
             nullptr, nullptr, {}, false, Reload});
        auto cheat = [&](const wchar_t* key, const char* label, const char* help) {
            // No section heading: the toggles go on under Enable cheats (review in game 2026-12-03).
            add({"Cheats", L"Cheats", key, label, help, K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload, Enabled,
                 kOff});
        };
        cheat(L"GodMode", "God mode", "Death takes no damage.");
        cheat(L"InfiniteWrath", "Infinite wrath", "Wrath stays full.");
        cheat(L"InfiniteReaper", "Infinite Reaper energy", "The Reaper energy stays full: Reaper Form is always ready and doesn't run out.");
        cheat(L"InfinitePotions", "Infinite potions", "Using a potion (or any consumable) doesn't use it up.");
        cheat(L"OneHitKills", "One-hit kills: enemies", "Your hits kill regular enemies at once (not bosses).");
        cheat(L"OneHitKillsBosses", "One-hit kills: bosses",
              "Each hit takes a boss to the end of its current phase; the last one starts its death scene. Works on "
              "its own.");
        cheat(L"UnlimitedHorseStamina", "Unlimited horse stamina",
              "Despair's dash meter never runs out: dashing on the horse doesn't use up the pips.");
        cheat(L"UnlimitedAmmo", "Unlimited ammo", "Redemption (and the guns you pick up) never run out of ammo.");
        cheat(L"NoOverheat", "No gun overheat",
              "The guns you pick up (like Salvation on Earth) never overheat, so you never wait for them to cool "
              "down. Their fire rate stays the same.");
        // Sections Give, Collect and Multipliers (in that order: each whole in a column of the Mod Settings page).
        const char* section = "Cheats/Give";
        auto action = [&](const wchar_t* key, const char* label, void (*fn)(), const char* help = "Changes your save.",
                          const char* (*status)() = nullptr) {
            add({section, L"Cheats", key, label, help, K::Action, 0, 0, 0, nullptr, nullptr, {}, false, fn, Enabled,
                 kOff, nullptr, status});
        };
        action(L"AddGilt100k", "Add 100,000 gilt", AddGilt100k);
        action(L"AddSkillPoint", "Add 1 skill point", AddSkillPoint);
        action(L"LevelUp", "Level up (+1)", LevelUp);
        action(L"MaxLevel", "Max level", MaxLevel);
        action(L"AddBoatmanCoins20", "Add 20 Boatman Coins", AddBoatmanCoins20);
        section = "Cheats/Collect";
        action(L"CollectBookOfTheDead", "Collect all Book of the Dead chapters", CollectBookOfTheDead,
               "Finishes every chapter still missing like its 10th page would: completes its quest step, takes the loose "
               "pages and gives the chapter for Vulgrim (chapters held or already turned in are skipped). Changes your "
               "save.");
        action(L"CollectLostRelics", "Collect all Lost Relics", CollectLostRelics,
               "Gives the Lost Relics you never found (of 15 minor, 10 medium, 5 major) to trade to Ostegoth. Relics "
               "already turned in to him or still held are not given again (read from the quest; the state is shown "
               "next to the button). Changes your save.",
               LostRelicsStatus);
        action(L"CollectStonebites", "Collect all Stonebite stones", CollectStonebites,
               "Gives the blue / red / gold stones you never found (of 35 / 25 / 10) for Blackroot. Stones already "
               "turned in to him or still held are not given again (read from the quest; the state is shown next to "
               "the button). Changes your save.",
               StonebitesStatus);
        action(L"CollectGnomes", "Collect all gnome statues", CollectGnomes,
               "Gives the missing gnome statues (4) for Gnomad's mailbox. Changes your save.");
        action(L"CollectArbiterScrolls", "Collect all Soul Arbiter's Maze scrolls", CollectArbiterScrolls,
               "Gives the 20 maze scrolls you don't have. Changes your save.");
        add({"Cheats/Multipliers", L"Cheats", L"XpMultiplier", "XP multiplier", "1.0 = normal.", K::Float, 1, 0.1f, 10, "x%.1f",
             nullptr, {}, false, Reload, Enabled, kOff});
        add({"Cheats/Multipliers", L"Cheats", L"GiltMultiplier", "Gilt multiplier",
             "Gilt from pickups, loot and rewards (not from selling). 1.0 = normal.", K::Float, 1, 0.1f, 10, "x%.1f",
             nullptr, {}, false, Reload, Enabled, kOff});
    }

    // ---- Accessibility: sound (mono audio)
    add({"Accessibility/Sound", L"Audio", L"Mono", "Mono audio",
         "Both ears (or every speaker) hear the whole game sound: left and right are mixed together. For hearing on "
         "one side or a single earbud. Applies at once.",
         K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::audio::Reload, fixes::audio::MonoAvailable, kDesigned});
    // ---- Accessibility: sound captions
    add({"Accessibility/Sound", L"Captions", L"Enabled", "Sound captions",
         "Short captions where the subtitles are, [in brackets]: enemy attacks, heavy attacks, roars, summons, enemies appearing "
         "or noticing Death (enemies only), puzzle sounds, pickups, low health and quest updates, with an arrow (or "
         "\"behind\") when the source is to the side or behind. They have the subtitles' size and background box.",
         K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::captions::Reload, fixes::captions::Available,
         "Coming in a later update"});
    // ---- Accessibility: input (fixes/accessinput.cpp; [Controls], [Controller])
    {
        using fixes::accessinput::Reload;
        constexpr const char* kAcc = "Accessibility/Controls";
        {
            Setting x{kAcc, L"Controls", L"LockOnToggle", "Lock-on toggle (pad)",
                      "On a controller, a press of the lock-on button (LT) locks on and the next press lets go, "
                      "instead of holding it. The keyboard has the game's own Focus Toggle key for this (Key "
                      "Bindings). Not while riding Despair.",
                      K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, Reload,
                      fixes::accessinput::LockOnToggleAvailable, kDesigned};
            x.tip = "Controller: press LT to lock on, press it again to let go (no holding).";
            add(x);
        }
        {
            Setting x{kAcc, L"Controls", L"ButtonMashing", "Button mashing",
                      "When the game asks you to mash a button (grabs, struggles, weapon clashes): Press = mash it "
                      "yourself, Hold = holding it counts as 10 presses a second, Automatic = you don't have to press "
                      "anything.",
                      K::Choice, 0, 0, 0, nullptr, L"Press", {L"Press", L"Hold", L"Automatic"}, false, Reload,
                      fixes::accessinput::HoldToMashAvailable, kDesigned};
            x.tip = "Hold: holding the button counts as mashing it. Automatic: no button needed.";
            add(x);
        }
        {
            Setting x{kAcc, L"Controls", L"AimAssist", "Aim assist",
                      "While aiming Redemption, Deathgrip, Voidwalker or a gun you picked up, the view is pulled toward "
                      "the enemy the reticle is on or next to, more the higher the value. 0% = off.",
                      K::Float, 0, 0, 100, "%.0f%%", nullptr, {}, false, Reload,
                      fixes::accessinput::AimAssistAvailable, kDesigned};
            x.tip = "Pulls the aim toward the enemy the reticle is on or next to. 0% = off.";
            add(x);
        }
        {
            Setting x{kAcc, L"Controls", L"AutoRunKey", "Auto-run key",
                      "Starts and stops running forward on its own: steer with left / right, Back stops it. Menus and "
                      "cutscenes end it.",
                      K::Key, 0, 0, 0, nullptr, L"", {}, false, Reload, fixes::accessinput::AutoRunAvailable, kDesigned};
            x.shortLabel = "Auto-run";
            x.tip = "Starts and stops running forward on its own (steer left / right, Back stops it).";
            add(x);
        }
        {
            Setting x{kAcc, L"Controls", L"CameraLeftKey", "Camera turn left key",
                      "Turns the camera left while held, like moving the mouse, for playing without the mouse.", K::Key,
                      0, 0, 0, nullptr, L"", {}, false, Reload, fixes::accessinput::CameraKeysAvailable, kDesigned};
            x.shortLabel = "Cam left";
            add(x);
        }
        {
            Setting x{kAcc, L"Controls", L"CameraRightKey", "Camera turn right key",
                      "Turns the camera right while held, like moving the mouse, for playing without the mouse.",
                      K::Key, 0, 0, 0, nullptr, L"", {}, false, Reload,
                      fixes::accessinput::CameraKeysAvailable, kDesigned};
            x.shortLabel = "Cam right";
            add(x);
        }
        add({kAcc, L"Controls", L"CameraKeySpeed", "Camera key speed",
             "How fast the camera keys turn the camera. The game's mouse sensitivity applies too.", K::Float, 1, 0.2f,
             3.0f, "x%.1f", nullptr, {}, false, Reload, fixes::accessinput::CameraKeysAvailable, kDesigned});
    }

    // ---- Accessibility: menu narration
    {
        constexpr const char* kNar = "Accessibility/Narration";
        add({kNar, L"Narration", L"Enabled", "Menu narration",
             "Reads out menus with Windows text-to-speech: the focused row of Mod Settings, the pause menu, the game's "
             "other lists and the title menu, and the item highlighted in the inventory. A new focus cuts off what is "
             "being said.",
             K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, fixes::narration::Reload, fixes::narration::Available,
             kDesigned});
        // The voices installed in Windows (their short names), read once when the settings are built.
        static const std::vector<std::wstring> voices = narrationlogic::InstalledVoices();
        Setting v{kNar, L"Narration", L"Voice", "Narration voice",
                  "Default = the voice set in Windows. Lists the voices installed in Windows (more can be added in "
                  "Windows Settings > Time & language > Speech; restart the game to see them). Changing it speaks a "
                  "sample.",
                  K::Choice, 0, 0, 0, nullptr, L"Default", {L"Default"}, false, fixes::narration::Reload,
                  fixes::narration::Available, kDesigned};
        for (auto& n : voices) v.choices.push_back(n.c_str());
        add(std::move(v));
        add({kNar, L"Narration", L"Rate", "Speech rate", "-10 = slowest, 0 = normal, 10 = fastest. Changing it speaks a sample.",
             K::Int, 0, -10, 10, "%.0f", nullptr, {}, false, fixes::narration::Reload, fixes::narration::Available,
             kDesigned});
        add({kNar, L"Narration", L"Volume", "Speech volume", "Loudness of the narration voice. Changing it speaks a sample.",
             K::Int, 100, 0, 100, "%.0f%%", nullptr, {}, false, fixes::narration::Reload, fixes::narration::Available,
             kDesigned});
    }

    // ---- Controller tab: controller remapping (fixes/padbinds.cpp, fixes/accessinput.cpp; [Controller]). The master
    // switch (off by default), one row per game action (Setting::padAction: choose it, press a controller button; the
    // page asks before a swap), Reset and Swap sticks.
    {
        namespace pb = ::padbinds;
        namespace pr = accessinput::padremap;
        auto reload = [] { fixes::accessinput::Reload(); };  // reloads the controller bindings too
        {
            Setting x{"Controller", L"Controller", L"Remap", "Controller remapping",
                      "Turns on your own controller buttons, set in the rows below: choose an action, press the "
                      "button you want; picking a button another action has swaps the two. Off = the game's "
                      "buttons (the DS2Fix gear rows work either way). Menus always keep the standard buttons; Start and Back never "
                      "move.",
                      K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, reload, fixes::accessinput::RemapAvailable,
                      kDesigned};
            x.tip = "Your own controller buttons: choose an action below, then press a button.";
            add(x);
        }
        constexpr const char* kOff = "Turn on Controller remapping first";
        {
            Setting x{"Controller", L"Controller", L"SwapSticks", "Swap sticks",
                      "Swaps the controller's two sticks in gameplay: move with the right stick, the camera with the "
                      "left.",
                      K::Bool, 0, 0, 0, nullptr, nullptr, {}, false, reload};
            x.enabled = fixes::accessinput::RemapOn;
            x.disabledHint = kOff;
            add(x);
        }
        {
            Setting x{"Controller", L"Controller", L"ResetButtons", "Reset controller buttons",
                      "Puts every action back on the game's own controller button, and DS2Fix's gear buttons back on "
                      "LB + D-pad.", K::Action, 0, 0, 0, nullptr, nullptr, {}, false, fixes::padbinds::Reset};
            x.shortLabel = "Reset buttons";
            x.tip = "Every action back on the game's button, gear on LB + D-pad.";
            x.pageStatus = [] { return "Buttons reset"; };
            add(x);
        }
        {
            Setting x{"Controller", L"Controller", L"ButtonPrompts", "Button prompts",
                      "The button pictures in the game's menus, prompts and tutorials with a controller. Auto = PlayStation while a "
                      "PlayStation controller is plugged in, else Xbox.",
                      K::Choice, 0, 0, 0, nullptr, L"Auto", {L"Auto", L"Xbox", L"PlayStation"}, false, fixes::buttonart::Reload};
            x.shortLabel = "Button icons";
            x.tip = "Auto = PlayStation while a PlayStation controller is plugged in.";
            add(x);
        }
        {
            Setting x{"Controller/Switching gear", L"Gear", L"ControllerButtons", "DS2Fix gear buttons",
                      "Step through your gear with the controller. LB + D-pad = hold LB (the Wrath button) and press D-pad "
                      "left / right for the previous / next gear; D-pad left / right alone stay the potions. D-pad = D-pad "
                      "left / right step through gear instead of using potions; change them in the rows Previous gear / "
                      "Next gear. Off = the potions only, as in the game.",
                      K::Choice, 0, 0, 0, nullptr, L"Hold", {L"Off", L"Hold", L"Buttons"}};
            // In order of what it costs: nothing, nothing (the held button), the potions' buttons.
            static constexpr pb::GearMode kOrder[3] = {pb::GearMode::Off, pb::GearMode::Hold, pb::GearMode::Buttons};
            x.shortLabel = "Gear buttons";
            x.padGear = true;
            x.tipText = [] {
                const auto m = fixes::padbinds::GearModeNow();
                return std::string(m == pb::GearMode::Hold ? "Wrath button held + a potion button: switch gear. The potion buttons alone: potions."
                                   : m == pb::GearMode::Buttons ? "Two buttons step through gear; the potions are only in the radial menu. Change them below."
                                                                : "Off: D-pad left / right are the potions. LB + D-pad adds gear, D-pad replaces them.");
            };
            x.choiceText = [](const wchar_t* c) {
                const int i = _wcsicmp(c, L"Hold") == 0 ? 1 : _wcsicmp(c, L"Buttons") == 0 ? 2 : 0;
                return pb::ModeText(kOrder[i], fixes::padbinds::Current(), fixes::padbinds::GearButtons());
            };
            x.get = [] {
                const auto m = fixes::padbinds::GearModeNow();
                return m == pb::GearMode::Hold ? 1 : m == pb::GearMode::Buttons ? 2 : 0;
            };
            x.put = [](int i) { fixes::padbinds::SetGear(kOrder[std::clamp(i, 0, 2)]); };
            add(x);
        }
        {
            Setting x{"Controller/Switching gear", L"LookSets", L"Controller", "Next look set (controller)",
                      "Changes to the next look set while you play: hold the Wrath button (LB) and press D-pad up or down. The game doesn't get that "
                      "press.",
                      K::Choice, 0, 0, 0, nullptr, L"None", {L"None", L"WrathUp", L"WrathDown"}, false, fixes::lookset::Reload};
            x.shortLabel = "Look sets";
            x.choiceText = fixes::lookset::PadText;
            x.tip = "Hold the Wrath button (LB) and press D-pad up or down for the next look set.";
            add(x);
        }
        // One row per action: the button it is on (its ini key). Greyed out while remapping is off, except the rows
        // whose button DS2Fix's gear stepping takes (while it is on; the page names them "DS2Fix: next
        // gear"): they set [Gear] ControllerNext / ControllerPrev and can be changed with remapping off too.
        std::vector<const wchar_t*> buttons;
        for (int b = 0; b < pr::kCount; ++b)
            if (pb::Assignable(b)) buttons.push_back(pr::kNames[b]);
        static bool (*const kEnabled[pb::kActions])() = {
            [] { return fixes::padbinds::Changeable(0); },  [] { return fixes::padbinds::Changeable(1); },
            [] { return fixes::padbinds::Changeable(2); },  [] { return fixes::padbinds::Changeable(3); },
            [] { return fixes::padbinds::Changeable(4); },  [] { return fixes::padbinds::Changeable(5); },
            [] { return fixes::padbinds::Changeable(6); },  [] { return fixes::padbinds::Changeable(7); },
            [] { return fixes::padbinds::Changeable(8); },  [] { return fixes::padbinds::Changeable(9); },
            [] { return fixes::padbinds::Changeable(10); }, [] { return fixes::padbinds::Changeable(11); },
            [] { return fixes::padbinds::Changeable(12); }, [] { return fixes::padbinds::Changeable(13); }};
        static_assert(pb::kActions == 14);
        for (int a = 0; a < pb::kActions; ++a) {
            auto& i = pb::kInfo[a];
            // Two sections that fit a column each: face buttons, shoulders and triggers; D-pad and sticks.
            const char* group = a < pb::GearUp ? "Controller/Buttons" : "Controller/D-pad and sticks";
            Setting x{group, L"Controller", i.key, i.label,
                      "The controller button of this action: choose the row, then press the button. If another "
                      "action has it, press it again to swap the two. Back or Esc cancels.",
                      K::Choice, 0, 0, 0, nullptr, pr::kNames[i.def], buttons, false, reload};
            x.tip = "Choose, then press a controller button (Back cancels).";
            x.padAction = a;
            static constexpr auto holdTip = [](int action) {
                return fixes::padbinds::GearModeNow() == pb::GearMode::Hold ? pb::HoldTip(fixes::padbinds::Current(), action)
                                                                            : std::string();
            };
            if (a == pb::GearLeft) x.tipText = [] { return holdTip(pb::GearLeft); };
            if (a == pb::GearRight) x.tipText = [] { return holdTip(pb::GearRight); };
            if (a == pb::Wrath) x.tipText = [] { return holdTip(pb::Wrath); };
            x.enabled = kEnabled[a];
            x.disabledHint = kOff;
            add(x);
        }
    }

    // ---- Menu
    {
        Setting x{"General/DS2Fix menu", L"Menu", L"Key", "Open menu key", "Opens and closes this menu.", K::Key, 0,
                  0, 0, nullptr, L"F2", {}, false, menu::Reload};
        x.page = false;  // the F2 menu's own key: in DS2Fix.ini only
        add(x);
    }

    // Short labels for the native Mod Settings page (fixed-width rows; settings::PageText, unit-tested to fit).
    static const struct {
        const wchar_t* section;
        const wchar_t* key;
        const char* label;
    } kShort[] = {
        {L"Collectibles", L"Collected", "Found collectibles"},
        {L"Camera", L"NoLockOnBars", "No lock-on black bars"},
        {L"Camera", L"NoCutsceneBars", "No cutscene black bars"},
        {L"HUD", L"ToggleKey", "HUD key"},
        {L"HUD", L"SplitterPrompt", "Splitter prompt"},
        {L"HUD", L"Gilt", "Gilt, coins"},  // fits with ": Always shown"
        {L"HUDLayout", L"Preset", "HUD preset"},
        {L"HUDLayout", L"ButtonPromptsX", "Prompts"},
        {L"HUDLayout", L"ButtonPromptsY", "Prompts"},
        {L"HUDLayout", L"ButtonPromptsScale", "Prompts"},
        {L"HUDLayout", L"SoulsX", "Gilt/XP"},
        {L"HUDLayout", L"SoulsY", "Gilt/XP"},
        {L"HUDLayout", L"SoulsScale", "Gilt/XP"},
        {L"Lighting", L"StableLights", "Stop light popping"},
        {L"PostFX", L"DepthOfField", "Depth of field"},
        {L"IntroVideos", L"Skip", "Skip intro videos"},
        {L"IntroVideos", L"SkipRecap", "Skip story recap"},
        {L"IntroVideos", L"SkipTitle", "Skip title screen"},
        {L"Cheats", L"CollectBookOfTheDead", "Book of the Dead (all)"},
        {L"Cheats", L"CollectStonebites", "Collect all Stonebites"},
        {L"Cheats", L"CollectGnomes", "Collect all gnomes"},
        {L"Cheats", L"CollectArbiterScrolls", "Collect maze scrolls"},
        {L"Menu", L"Key", "Menu key"},
        {L"PostFX", L"AmbientOcclusion", "Ambient occlusion"},
        {L"Graphics", L"Anisotropy", "Anisotropic filter"},
        {L"PostFX", L"Antialiasing", "SMAA"},
        {L"Appearance", L"Shoulders", "Shoulder"},
        {L"Appearance", L"Primary", "Primary"},
        {L"Appearance", L"Secondary", "Secondary"},
        {L"Shop", L"SkipFixedPopup", "No popup, fixed items"},
        {L"Loot", L"CutWeapons", "Cut weapons"},
        {L"SaveBackup", L"Enabled", "Back up saves"},
        {L"Vision", L"ColorBlind", "Colourblind"},
        {L"Vision", L"ColorBlindStrength", "Filter strength"},
        {L"Narration", L"Voice", "Voice"},
        {L"Subtitles", L"HideShade", "Hide dialogue shade"},
    };
    for (auto& x : s)
        for (auto& k : kShort)
            if (std::wcscmp(x.section, k.section) == 0 && std::wcscmp(x.key, k.key) == 0) x.shortLabel = k.label;
    // Mod Settings tooltips (settings::Tip) where the help's first sentence is too long (at most kTipChars).
    static const struct {
        const wchar_t* section;
        const wchar_t* key;
        const char* tip;
    } kTips[] = {
        {L"Collectibles", L"Show", "Collectibles (pages, relics, stones, gnomes, chests, coins) on the world map."},
        {L"Collectibles", L"Collected", "Ones you already found: Hide, Dim (faded) or Show."},
        {L"Camera", L"Editor", "Tune the camera while you watch the game (FOV, distance, height, side, shake)."},
        {L"Camera", L"NoCutsceneBars", "No black bars at the top and bottom in cutscenes and finishers."},
        {L"Graphics", L"Preset", "Sets the detail and effect settings at once."},
        {L"Graphics", L"Anisotropy", "Sharper floors and walls at a shallow angle. Game = the game's own."},
        {L"PostFX", L"Antialiasing", "DS2Fix's SMAA: smooths jagged edges of the 3D picture."},
        {L"Appearance", L"Catalog", "Opens the inventory with every look of your armor and weapons to pick from."},
        {L"Appearance", L"AnyLook", "Off: only looks of items you have. On: every armor set and weapon."},
        {L"Appearance", L"HideHeadPiece", "Hides what some shoulder armor puts on Death's head (the Abyssal horns)."},
        {L"HUDLayout", L"Preset", "Sets the place and size of every HUD part at once, for your screen."},
        {L"Subtitles", L"SpeakerNames", "\"Death: ...\" in front of a subtitle when the speaker is known."},
        {L"MenuText", L"Size", "Bigger item descriptions, item panel text, these tooltips and pause menu."},
        {L"ItemPanel", L"RarityName", "The rarity after the name of weapons and armor (Common ... Possessed)."},
        {L"ItemPanel", L"LevelMarker", "\"level too high\" after the name of items above Death's level."},
        {L"Lighting", L"StableLights", "Lights no longer switch on and off as you turn the camera."},
        {L"Graphics", L"GameSSAO", "The game's own soft shading in corners and under objects."},
        {L"PostFX", L"AmbientOcclusion", "DS2Fix's own ambient occlusion: darkens creases, corners and contact areas."},
        {L"IntroVideos", L"SkipRecap", "Skips the narrated \"story so far\" shown when a save loads."},
        {L"CutsceneSkip", L"Enabled", "Space or a click skips the short scenes the game gives no skip for; Esc pauses."},
        {L"CutsceneSkip", L"ShowPrompt", "The Skip prompt in in-game scenes. Off: none, Space/Enter/click still skip."},
        {L"IntroVideos", L"SkipTitle", "Starts straight in your last save, as Continue would."},
        {L"Randomizer", L"Enabled", "Any regular enemy can stand anywhere, now and then a boss."},
        {L"SaveBackup", L"Enabled", "Keeps a copy of a save slot before the game overwrites it (DS2Fix backups folder)."},
        {L"Shop", L"SkipFixedPopup", "The \"Random Item\" popup only for purchases whose result is random."},
        {L"Loot", L"PossessedArmor", "Armor can drop possessed and level up, as rarely as weapons do."},
        {L"Loot", L"CutWeapons", "Five unused weapons (axe, claws, three Noss models) can come out of chests."},
        {L"Captions", L"Enabled", "Captions for enemy attacks and important sounds, with the side they come from."},
        {L"Narration", L"Enabled", "Reads out menus and the highlighted item with Windows text-to-speech."},
        {L"Narration", L"Voice", "The Windows voice that reads out the menus. Changing it speaks a sample."},
        {L"LevelScaling", L"BelowYou", "How many levels under yours enemies are raised to (0 = your level)."},
        {L"Randomizer", L"Amount", "More regular enemies everywhere; the extra ones give half the XP."},
        {L"Cheats", L"NoOverheat", "The guns you pick up never overheat."},
        {L"Cheats", L"CollectBookOfTheDead", "Finishes every Book of the Dead chapter still missing. Changes your save."},
        {L"Vision", L"ColorBlind", "Shifts colours a colour-blind viewer confuses so they differ again."},
        {L"Vision", L"ColorBlindHud", "The colour-blind filter also covers the HUD, the menus and the title screen."},
        {L"Vision", L"FlashReduction", "Holds back sudden bright flashes (white flashes, lightning, explosions)."},
        {L"Subtitles", L"HideShade", "No dark gradient over the bottom of the screen while a subtitle is up."},
        {L"Vision", L"StoneLetters", "P, M or R on Blackroot's stones, and their names: not told apart by colour only."},
        {L"Vision", L"CenterDot", "A small dot in the middle of the screen in gameplay, against motion sickness."},
        {L"Graphics", L"RenderScale", "Draws the 3D picture smaller and scales it up: faster. HUD stays sharp. 100% = off."},
    };
    for (auto& x : s)
        for (auto& k : kTips)
            if (std::wcscmp(x.section, k.section) == 0 && std::wcscmp(x.key, k.key) == 0) x.tip = k.tip;
    return s;
}
}  // namespace

bool CheatsShown() {
    static const bool shown = config::GetBool(L"Cheats", L"ShowTab", true);
    return shown;
}

const std::vector<Setting>& All() {
    static const std::vector<Setting> s = Build();
    return s;
}

// ---- graphics presets (presetlogic.h)
namespace {
bool g_applyingPreset = false;  // ApplyPreset is writing the members: no Custom check per member
bool g_presetRestart = false;   // a member written by the last ApplyPreset needs a restart
unsigned g_generation = 0;

bool IsPreset(const Setting& s) { return _wcsicmp(s.section, L"Graphics") == 0 && _wcsicmp(s.key, L"Preset") == 0; }

const Setting* FindSetting(const wchar_t* section, const wchar_t* key) {
    for (auto& s : All())
        if (_wcsicmp(s.section, section) == 0 && _wcsicmp(s.key, key) == 0) return &s;
    return nullptr;
}

// A value as ini text in the form presetlogic.h's tables use (Bool 0/1, numbers, choice text).
std::wstring ValueText(const Setting& s, const Value& v) {
    switch (s.kind) {
        case Kind::Bool: return v.f != 0 ? L"1" : L"0";
        case Kind::Float:
        case Kind::Int: {
            wchar_t b[32];
            std::swprintf(b, 32, L"%g", static_cast<double>(v.f));
            return b;
        }
        default: return v.text;
    }
}

Value FromText(const Setting& s, const wchar_t* text) {
    Value v;
    if (s.kind == Kind::Bool || s.kind == Kind::Float || s.kind == Kind::Int) v.f = static_cast<float>(std::wcstod(text, nullptr));
    else v.text = text;
    return v;
}

int CurrentPreset() {
    return presets::Match([](const wchar_t* section, const wchar_t* key) -> std::wstring {
        const Setting* m = FindSetting(section, key);
        return m ? ValueText(*m, Read(*m)) : std::wstring();
    });
}

// apply of [Graphics] Preset: writes every member of the chosen level (Custom: nothing) through Write, so each
// module applies it exactly as if the player had changed it.
void ApplyPreset() {
    int level = presets::Index(config::GetString(L"Graphics", L"Preset").c_str());
    if (level < 0 || level >= presets::kCount) return;
    g_applyingPreset = true;
    for (auto& m : presets::kMembers) {
        const Setting* s = FindSetting(m.section, m.key);
        if (!s || presets::SameValue(ValueText(*s, Read(*s)), m.values[level])) continue;
        if (Write(*s, FromText(*s, m.values[level]))) g_presetRestart = true;
    }
    g_applyingPreset = false;
    ++g_generation;
}

// After the player changed a member: the ini's Preset line follows the values (a preset, or Custom).
void SyncPreset() {
    const wchar_t* name = presets::kNames[CurrentPreset()];
    if (_wcsicmp(config::GetString(L"Graphics", L"Preset").c_str(), name) == 0) return;
    config::SetString(L"Graphics", L"Preset", name);
    ++g_generation;
}

// ---- HUD layout presets (hudpresetlogic.h)
int CurrentHudPreset();
// The per-part X / Y / Scale rows are shown only while the preset is Custom (a preset sets them all itself).
bool HudPartRowsVisible() { return CurrentHudPreset() == hudpresets::kCustom; }

// Unlike the graphics presets, a HUD preset's values depend on the screen (fixes/hud.cpp measures where the game puts
// each part), so the preset can't be recognised from the values: the ini line says which preset is in use, and a
// part moved or resized by hand turns it into Custom (Original if every part is back at the game's place).
bool g_applyingHudPreset = false;  // ApplyHudPreset is writing the members: no Custom per member

bool IsHudPreset(const Setting& s) { return _wcsicmp(s.section, L"HUDLayout") == 0 && _wcsicmp(s.key, L"Preset") == 0; }
bool IsHudCorner(const Setting& s) { return _wcsicmp(s.section, L"HUDLayout") == 0 && _wcsicmp(s.key, L"HealthSide") == 0; }
// A [HUD] part row (hudhidelogic.h): its index, else -1.
int HudPart(const Setting& s) { return _wcsicmp(s.section, L"HUD") == 0 ? hudhide::PartIndex(s.key) : -1; }

bool HudLayoutDefault() {
    for (auto& s : All())
        if (hudpresets::IsMember(s.section, s.key) && std::fabs(Read(s).f - s.def) > 0.001f) return false;
    return true;
}

int CurrentHudPreset() {
    return hudpresets::LineLevel(config::GetString(L"HUDLayout", L"Preset").c_str(), HudLayoutDefault());
}

// apply of [HUDLayout] Preset (and fixes::hud when the screen changed): writes every part's X / Y / Scale of the
// chosen preset through Write, as if the player had set them. Custom: nothing. No measurements yet (not in the world
// since the game started): the line is kept and fixes::hud applies it once the parts have been drawn.
void ApplyHudPreset() {
    std::wstring line = config::GetString(L"HUDLayout", L"Preset");
    int level = hudpresets::Index(line.c_str());
    if (line.empty()) {  // no line (an ini without it): the default preset while no part was moved, written down
        level = CurrentHudPreset();
        config::SetString(L"HUDLayout", L"Preset", hudpresets::kNames[level]);
    }
    if (level < 0 || level == hudpresets::kCustom) {
        fixes::hud::Reload();
        return;
    }
    float values[hudpresets::kParts][3];
    bool ok = true;
    if (level == hudpresets::kOriginal) {
        for (auto& v : values) v[0] = 0, v[1] = 0, v[2] = 100;
    } else {
        ok = fixes::hud::PresetLayout(level, values);
    }
    if (ok) {
        g_applyingHudPreset = true;
        static const wchar_t* kSuffix[3] = {L"X", L"Y", L"Scale"};
        for (int p = 0; p < hudpresets::kParts; ++p)
            for (int c = 0; c < 3; ++c) {
                std::wstring key = std::wstring(hudpresets::kPartKeys[p]) + kSuffix[c];
                const Setting* s = FindSetting(L"HUDLayout", key.c_str());
                if (!s || std::fabs(Read(*s).f - values[p][c]) < 0.001f) continue;
                Value v;
                v.f = values[p][c];
                Write(*s, v);
            }
        // The minimap's values are for Custom (the presets place it without them: minimapmove::InCorner).
        for (const wchar_t* key : {L"MinimapX", L"MinimapY", L"MinimapScale"}) {
            const Setting* s = FindSetting(L"HUDLayout", key);
            if (!s || std::fabs(Read(*s).f - s->def) < 0.001f) continue;
            Value v;
            v.f = s->def;
            Write(*s, v);
        }
        g_applyingHudPreset = false;
    }
    fixes::hud::Reload();  // the line itself (fixes::hud re-applies the preset when the screen changes)
    ++g_generation;
}

// After the player moved or resized a part: the line says Custom. It stays Custom when every part is back to the
// default (the part rows show only in Custom: going to Original would hide them while they are being edited).
void SyncHudPreset() {
    const wchar_t* name = hudpresets::kNames[hudpresets::kCustom];
    if (_wcsicmp(config::GetString(L"HUDLayout", L"Preset").c_str(), name) != 0) {
        config::SetString(L"HUDLayout", L"Preset", name);
        fixes::hud::Reload();
        ++g_generation;
    }
    // The other parts keep the preset's values; the minimap's corner on a wide screen has none yet.
    const float x = fixes::hud::TakeMinimapCorner();
    const Setting* s = FindSetting(L"HUDLayout", L"MinimapX");
    if (x == 0 || !s || std::fabs(Read(*s).f - s->def) > 0.001f) return;
    Value v;
    v.f = x;
    g_applyingHudPreset = true;
    Write(*s, v);
    g_applyingHudPreset = false;
}
}  // namespace

void ApplyHudLayoutPreset() { ApplyHudPreset(); }

unsigned Generation() { return g_generation; }

std::string_view TabOf(const char* group) {
    std::string_view g = group;
    return g.substr(0, g.find('/'));
}

std::string_view SectionOf(const char* group) {
    std::string_view g = group;
    size_t slash = g.find('/');
    return slash == g.npos ? std::string_view{} : g.substr(slash + 1);
}

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

std::string PageLabel(const Setting& s) {
    std::string label = s.shortLabel ? s.shortLabel : s.label;
    // HUD layout: three sliders per part; the X / Y values say "X 120" / "Y 0" themselves, the size gets a word.
    if (SectionOf(s.group) == "HUD layout" && std::wstring_view(s.key).ends_with(L"Scale")) label += " size";
    if (s.restart) label += " *";
    return label;
}

static std::string TipXbox(const Setting& s) {
    if (s.tipText)
        if (std::string t = s.tipText(); !t.empty()) return t;
    std::string t = s.tip ? s.tip : s.help ? s.help : "";
    if (!s.tip) {  // the help's first sentence
        for (size_t i = 0; i + 1 < t.size(); ++i)
            if ((t[i] == '.' || t[i] == '!' || t[i] == '?') && t[i + 1] == ' ') {
                t.resize(i + 1);
                break;
            }
    }
    if (t.size() > kTipChars) {  // a safety net: the unit test wants every tip to fit
        size_t cut = t.rfind(' ', kTipChars - 3);
        t = t.substr(0, cut == std::string::npos ? kTipChars - 3 : cut) + "...";
    }
    if (s.restart) t += t.empty() ? "Applies after a restart." : "\nApplies after a restart.";
    return t;
}
std::string Tip(const Setting& s) { return accessinput::padremap::Shown(TipXbox(s)); }

std::string PadActionWaitText(const Setting&) { return "Press a button"; }

std::string PageText(const Setting& s, const Value& v, bool capturing) {
    if (s.padAction >= 0) return capturing ? PadActionWaitText(s) : PageLabel(s);  // the button: its icon
    if (s.padButton >= 0) return kPadIndent + PageLabel(s) + (s.kind == Kind::Choice ? ": " + Format(s, v) : "");
    switch (s.kind) {
        case Kind::Float:
        case Kind::Int:
        case Kind::Choice: return PageLabel(s) + ": " + accessinput::padremap::Shown(Format(s, v));
        case Kind::Key: return PageLabel(s) + ": " + (capturing ? std::string("press a key") : Format(s, v));
        default: return PageLabel(s);
    }
}

size_t PageTextMax(const Setting& s) {
    size_t n = PageText(s, Default(s), true).size();
    Value v;
    auto take = [&] { n = std::max(n, PageText(s, v).size()); };
    switch (s.kind) {
        case Kind::Float:
        case Kind::Int:
            for (int i = 0; i <= Steps(s); ++i) {
                v.f = StepValue(s, i);
                take();
            }
            break;
        case Kind::Choice:
            for (auto* c : s.choices) {
                v.text = c;
                take();
            }
            break;
        case Kind::Key:
            v.text = L"PageDown";  // shown as "Page Down"; a long key name (the longest bindable: "Middle mouse")
            take();
            v.text = L"MouseMiddle";
            take();
            break;
        default: break;
    }
    return n;
}

int ChoiceIndex(const Setting& s, const std::wstring& text) {
    for (size_t i = 0; i < s.choices.size(); ++i)
        if (_wcsicmp(s.choices[i], text.c_str()) == 0) return static_cast<int>(i);
    return -1;
}

bool ChoiceOffered(const Setting& s, size_t k, const std::wstring& current) {
    if (k >= s.choices.size()) return false;
    if (!s.choiceAvailable || _wcsicmp(s.choices[k], current.c_str()) == 0) return true;
    return s.choiceAvailable(s, s.choices[k]);
}

Value Default(const Setting& s) {
    Value v;
    if (s.kind == Kind::Key || s.kind == Kind::Choice) v.text = s.defText ? s.defText : L"";
    else v.f = s.def;
    if (s.kind == Kind::Key) {
        auto parsed = config::ParseKey(v.text);
        v.text = config::KeyName(parsed ? *parsed : 0);
    }
    return v;
}

Value Read(const Setting& s) {
    Value v;
    switch (s.kind) {
        case Kind::Bool: v.f = config::GetBool(s.section, s.key, s.def != 0) ? 1.f : 0.f; break;
        case Kind::Float: v.f = config::GetFloat(s.section, s.key, s.def); break;
        case Kind::Int: v.f = static_cast<float>(config::GetInt(s.section, s.key, static_cast<int>(s.def))); break;
        case Kind::Key: {
            auto parsed = config::ParseKey(s.defText);
            v.text = config::KeyName(config::GetKey(s.section, s.key, parsed ? *parsed : 0));
            break;
        }
        case Kind::Choice:
            if (s.get) {
                v.text = s.choices[s.get()];
                break;
            }
            if (IsPreset(s)) {  // always the preset the values match (Custom if none), whatever the ini line says
                v.text = presets::kNames[CurrentPreset()];
                break;
            }
            if (IsHudPreset(s)) {  // the ini line, or Custom / Original when it doesn't fit the values
                v.text = hudpresets::kNames[CurrentHudPreset()];
                break;
            }
            v.text = config::GetString(s.section, s.key);
            if (int part = HudPart(s); part >= 0) {  // a part row: its older Hide* / AlwaysShow* keys while it's missing
                const hudhide::PartDef& p = hudhide::kParts[part];
                auto old = [&](const wchar_t* k) { return k ? config::GetString(s.section, k) : std::wstring(); };
                v.text = hudhide::kModeNames[hudhide::ResolveMode(p, v.text, old(p.oldHide), old(p.oldAlways))];
            }
            if (IsHudCorner(s))  // the older values Left / Right are the top corners
                if (int c = hudpresets::CornerIndex(v.text.c_str()); c >= 0) v.text = hudpresets::kCornerNames[c];
            if (ChoiceIndex(s, v.text) < 0) v.text = s.defText;
            break;
        case Kind::Action: break;
    }
    return v;
}

bool Write(const Setting& s, const Value& v) {
    switch (s.kind) {
        case Kind::Bool: config::SetBool(s.section, s.key, v.f != 0); break;
        case Kind::Float: config::SetFloat(s.section, s.key, v.f); break;
        case Kind::Int: config::SetInt(s.section, s.key, static_cast<int>(std::lround(v.f))); break;
        case Kind::Key:
        case Kind::Choice:
            if (s.put) s.put(std::max(0, ChoiceIndex(s, v.text)));
            else config::SetString(s.section, s.key, v.text);
            break;
        case Kind::Action: break;
    }
    if (int part = HudPart(s); part >= 0)  // the part's own key now holds it: its older keys go
        for (const wchar_t* k : {hudhide::kParts[part].oldHide, hudhide::kParts[part].oldAlways})
            if (k) config::RemoveKey(s.section, k);
    if (IsPreset(s)) g_presetRestart = false;
    if (s.apply) s.apply();
    if (IsPreset(s)) {
        bool restart = g_presetRestart;
        g_presetRestart = false;
        SyncPreset();  // e.g. Custom chosen: the line shows what the values are
        return restart;
    }
    if (!g_applyingPreset && presets::IsMember(s.section, s.key)) SyncPreset();
    if (IsHudPreset(s)) {
        if (_wcsicmp(v.text.c_str(), hudpresets::kNames[hudpresets::kCustom]) == 0) SyncHudPreset();  // values stay
        return false;
    }
    if (!g_applyingHudPreset && hudpresets::IsMember(s.section, s.key)) SyncHudPreset();
    return s.restart;
}

const Setting* Find(const wchar_t* section, const wchar_t* key) { return FindSetting(section, key); }

bool Parse(const Setting& s, const std::wstring& text, Value& out, std::string& err, bool* clamped) {
    if (clamped) *clamped = false;
    out = Value{};
    auto is = [&](const wchar_t* w) { return _wcsicmp(text.c_str(), w) == 0; };
    switch (s.kind) {
        case Kind::Bool:
            if (is(L"1") || is(L"on") || is(L"true") || is(L"yes")) out.f = 1;
            else if (is(L"0") || is(L"off") || is(L"false") || is(L"no")) out.f = 0;
            else return err = "needs 1 or 0 (on/off)", false;
            return true;
        case Kind::Float:
        case Kind::Int: {
            wchar_t* end = nullptr;
            double d = text.empty() ? 0 : std::wcstod(text.c_str(), &end);
            if (text.empty() || !end || *end != 0 || !std::isfinite(d)) return err = "needs a number", false;
            float v = static_cast<float>(d);
            if (s.kind == Kind::Int) v = static_cast<float>(std::lround(v));
            if (s.max > s.min) {
                float c = std::clamp(v, s.min, s.max);
                if (clamped) *clamped = c != v;
                v = c;
            }
            out.f = v;
            return true;
        }
        case Kind::Choice: {
            int i = ChoiceIndex(s, text);
            if (i < 0) {
                err = "needs one of:";
                for (auto* c : s.choices) err += " " + Narrow(c);
                return false;
            }
            out.text = s.choices[static_cast<size_t>(i)];
            return true;
        }
        case Kind::Key: {
            if (is(L"none")) return true;  // no key ("0" is the 0 key)
            auto vk = config::ParseKey(text);
            if (!vk) return err = "needs a key name (F5, PageDown, A) or a 0x code", false;
            if (!config::KeyBindable(*vk)) return err = "can't be a Windows, Alt, Shift or Ctrl key", false;
            out.text = config::KeyName(*vk);
            return true;
        }
        case Kind::Action: return err = "is a button, not a value", false;
    }
    return false;
}

bool WriteMemory(const Setting& s, const Value& v) {
    config::MemoryWrites memory;
    return Write(s, v);
}

std::string Format(const Setting& s, const Value& v) {
    switch (s.kind) {
        case Kind::Bool: return v.f != 0 ? "On" : "Off";
        case Kind::Float:
        case Kind::Int: {
            char buf[64];
            // The value is passed as a double: an integer conversion (%d, %i) prints it rounded ("%d" -> "%.0f").
            std::string fmt = s.format ? s.format : (s.kind == Kind::Int ? "%.0f" : "%.2f");
            for (size_t p = fmt.find('%'); p != std::string::npos; p = fmt.find('%', p + 2)) {
                size_t c = p + 1;
                while (c < fmt.size() && std::strchr("+- #0123456789", fmt[c])) ++c;
                if (c < fmt.size() && (fmt[c] == 'd' || fmt[c] == 'i')) fmt.replace(c, 1, ".0f");
            }
            std::snprintf(buf, sizeof buf, fmt.c_str(), static_cast<double>(v.f));
            return buf;
        }
        case Kind::Key: {  // the key's name as people know it: "Page Down", "F2", "None"
            auto vk = v.text.empty() ? std::nullopt : config::ParseKey(v.text);
            return vk ? Narrow(config::KeyLabel(*vk)) : v.text.empty() ? std::string("None") : Narrow(v.text);
        }
        case Kind::Choice: return s.choiceText ? std::string(s.choiceText(v.text.c_str())) : Narrow(v.text);
        case Kind::Action: return "";
    }
    return "";
}

float Step(const Setting& s) {
    // Decimals shown by the format ("%.2f" -> 2; Int and formats without a precision -> 0).
    int decimals = s.kind == Kind::Int ? 0 : 2;
    if (s.format) {
        const char* dot = std::strstr(s.format, "%.");
        decimals = dot && dot[2] >= '0' && dot[2] <= '9' ? dot[2] - '0' : (s.kind == Kind::Int ? 0 : 2);
    }
    double base = std::pow(10.0, -decimals);
    double range = static_cast<double>(s.max) - s.min;
    static const double kMul[] = {1, 2, 5};
    for (int i = 0; i < 30; ++i) {
        double step = base * kMul[i % 3] * std::pow(10.0, i / 3);
        if (range <= 0 || range / step <= 100.0 + 1e-6) return static_cast<float>(step);
    }
    return static_cast<float>(range / 100.0);
}

namespace {
// The slider's values: the grid def + j * step for j = lo..hi inside min..max, plus min and max themselves when they
// aren't on it (so the default is always one of the values, and so are both ends).
struct Grid {
    double step = 0;
    long lo = 0, hi = 0;
    bool addMin = false, addMax = false;
};

Grid GridOf(const Setting& s) {
    Grid g;
    g.step = Step(s);
    if (g.step <= 0 || s.max <= s.min) return g;
    double eps = g.step * 1e-3;
    g.lo = static_cast<long>(std::ceil((s.min - s.def - eps) / g.step));
    g.hi = static_cast<long>(std::floor((s.max - s.def + eps) / g.step));
    g.addMin = s.def + g.lo * g.step > s.min + eps;
    g.addMax = s.def + g.hi * g.step < s.max - eps;
    return g;
}
}  // namespace

int Steps(const Setting& s) {
    Grid g = GridOf(s);
    if (g.step <= 0 || s.max <= s.min) return 0;
    return static_cast<int>(g.hi - g.lo) + (g.addMin ? 1 : 0) + (g.addMax ? 1 : 0);
}

float StepValue(const Setting& s, int index) {
    Grid g = GridOf(s);
    int n = Steps(s);
    if (index <= 0 || n == 0) return s.min;
    if (index >= n) return s.max;
    double v = s.def + (g.lo + index - (g.addMin ? 1 : 0)) * g.step;
    v = std::round(v * 10000.0) / 10000.0;  // no float noise (0.1 + 3 * 0.1 = 0.40000001) in the ini
    return static_cast<float>(v < s.min ? s.min : v > s.max ? s.max : v);
}

int StepIndex(const Setting& s, float value) {
    int n = Steps(s);
    int best = 0;
    double bestDist = 1e300;
    for (int i = 0; i <= n; ++i) {  // at most 103 values
        double d = std::fabs(StepValue(s, i) - static_cast<double>(value));
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

std::vector<const char*> Groups() {
    // Tabs in this order; any other tab follows in the order its settings were added.
    static const std::vector<std::string> tabs = [] {
        std::vector<std::string> t = {"Graphics", "Camera", "Controller", "Interface", "General", "Accessibility", "Cheats"};
        for (auto& s : All()) {
            std::string tab(TabOf(s.group));
            bool seen = false;
            for (auto& x : t) seen |= x == tab;
            if (!seen) t.push_back(tab);
        }
        return t;
    }();
    std::vector<const char*> g;
    for (auto& t : tabs)
        for (auto& s : All())
            if (TabOf(s.group) == t) {
                g.push_back(t.c_str());
                break;
            }
    return g;
}
}  // namespace settings
